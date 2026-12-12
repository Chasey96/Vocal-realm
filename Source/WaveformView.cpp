#include "WaveformView.h"
#include "SectionEditor.h"
#include "PluginProcessor.h"

using namespace lw;

namespace
{
    constexpr float tagH = 18.0f;
    constexpr float laneGap = 4.0f;
    constexpr float rulerH = 22.0f;
    constexpr float edgeGrab = 5.0f;

    const char* letter (FxType t)
    {
        switch (t)
        {
            case FxType::throwFx: return "D";
            case FxType::stutter: return "S";
            case FxType::reverb:  return "R";
        }
        return "";
    }

    void drawGear (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        const auto ctr = r.getCentre();
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        juce::Path p;
        for (int i = 0; i < 8; ++i)
        {
            p.addRectangle (-rad * 0.16f, -rad, rad * 0.32f, rad * 0.5f);
            p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi / 8.0f));
        }
        p.addEllipse (-rad * 0.68f, -rad * 0.68f, rad * 1.36f, rad * 1.36f);
        p.applyTransform (juce::AffineTransform::translation (ctr.x, ctr.y));
        g.setColour (c);
        g.fillPath (p);
        g.setColour (colours::bg);
        g.fillEllipse (ctr.x - rad * 0.28f, ctr.y - rad * 0.28f, rad * 0.56f, rad * 0.56f);
    }
}

//==============================================================================
/** The floating bar over a highlighted section. */
struct WaveformView::ActionBar final : public juce::Component
{
    explicit ActionBar (WaveformView& o) : owner (o)
    {
        for (int k = 0; k < numFxTypes; ++k)
        {
            auto& b = buttons[k];
            b.setColour (juce::TextButton::buttonOnColourId, fxColour ((FxType) k));
            b.setColour (juce::TextButton::buttonColourId, colours::panelHi);
            b.onClick = [this, k] { owner.applyToSelection ((FxType) k); };
            addAndMakeVisible (b);
        }
        close.setButtonText ("X");
        close.setTooltip ("Clear the highlight (Esc)");
        close.onClick = [this] { owner.clearSelection(); };
        addAndMakeVisible (close);
    }

    void update()
    {
        static const char* names[] = { "DELAY", "STUTTER", "REVERB" };
        for (int k = 0; k < numFxTypes; ++k)
        {
            const bool has = owner.selectionHas ((FxType) k);
            buttons[k].setToggleState (has, juce::dontSendNotification);
            buttons[k].setButtonText ((has ? "- " : "+ ") + juce::String (names[k]));
            buttons[k].setTooltip ((has ? "Remove this effect from the highlighted section" : "Add this effect to the highlighted section")
                                   + juce::String (" (key ") + juce::String::charToString ((juce::juce_wchar) names[k][0]) + ")");
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::bg.withAlpha (0.92f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        g.setColour (colours::outline);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        close.setBounds (r.removeFromRight (26));
        r.removeFromRight (4);
        const int w = (r.getWidth() - 8) / 3;
        for (auto& b : buttons)
        {
            b.setBounds (r.removeFromLeft (w));
            r.removeFromLeft (4);
        }
    }

    WaveformView& owner;
    juce::TextButton buttons[numFxTypes], close;
};

//==============================================================================
WaveformView::WaveformView (VocalRealmProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    actionBar = std::make_unique<ActionBar> (*this);
    addChildComponent (*actionBar);
    refresh();
}

WaveformView::~WaveformView() = default;

void WaveformView::refresh()
{
    spots = proc.getSpots();
    const auto v = proc.getVocal();
    const auto newTotal = v != nullptr ? (juce::int64) v->getNumSamples() : 0;
    if (newTotal != totalLength)
    {
        totalLength = newTotal;
        viewStart = 0.0;
        viewLength = (double) juce::jmax ((juce::int64) 1, totalLength);
        hasSelection = false;
    }
    updateActionBar();
    repaint();
}

void WaveformView::resized()
{
    updateActionBar();
}

double WaveformView::xToSample (float x) const
{
    return viewStart + (double) x / juce::jmax (1.0, (double) getWidth()) * viewLength;
}

float WaveformView::sampleToX (double s) const
{
    return (float) ((s - viewStart) / viewLength * (double) getWidth());
}

juce::Rectangle<float> WaveformView::wordLane() const
{
    return { 0.0f, rulerH + 4.0f + 3.0f * (tagH + laneGap) + 2.0f, (float) getWidth(), 7.0f };
}

juce::Rectangle<float> WaveformView::waveArea() const
{
    const float top = wordLane().getBottom() + 4.0f;
    return { 0.0f, top, (float) getWidth(), juce::jmax (10.0f, (float) getHeight() - top - 6.0f) };
}

void WaveformView::clampView()
{
    const double total = (double) juce::jmax ((juce::int64) 1, totalLength);
    const double minLen = juce::jmax (1.0, proc.getVocalSampleRate() * 0.5);
    viewLength = juce::jlimit (juce::jmin (minLen, total), total, viewLength);
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, total - viewLength), viewStart);
}

void WaveformView::zoomAround (float x, double factor)
{
    const double anchor = xToSample (x);
    viewLength *= factor;
    clampView();
    viewStart = anchor - (double) x / juce::jmax (1.0, (double) getWidth()) * viewLength;
    clampView();
    updateActionBar();
    repaint();
}

juce::Rectangle<float> WaveformView::tagBounds (const Spot& s) const
{
    const float x0 = sampleToX ((double) s.wordStart);
    const float x1 = sampleToX ((double) s.wordEnd);
    const float w = juce::jmax (16.0f, x1 - x0);
    return { x0, rulerH + 4.0f + (float) (int) s.type * (tagH + laneGap), w, tagH };
}

juce::Rectangle<float> WaveformView::gearBounds (const Spot& s) const
{
    const auto tb = tagBounds (s);
    if (tb.getWidth() >= 44.0f)
        return { tb.getRight() - 18.0f, tb.getY() + 3.0f, 14.0f, 14.0f };
    return { tb.getRight() + 2.0f, tb.getY() + 3.0f, 14.0f, 14.0f };
}

int WaveformView::spotAt (juce::Point<float> p) const
{
    if (hoverId >= 0)
        for (auto& s : spots)
            if (s.id == hoverId && gearBounds (s).expanded (2.0f).contains (p))
                return s.id;

    for (auto& s : spots)
        if (tagBounds (s).contains (p))
            return s.id;
    return -1;
}

const Word* WaveformView::wordAt (double sample) const
{
    for (auto& w : proc.getWords())
        if (sample >= (double) w.start && sample < (double) w.end)
            return &w;
    return nullptr;
}

juce::int64 WaveformView::snap (double sample, bool isStart, bool freeDrag) const
{
    const auto raw = (juce::int64) juce::jlimit (0.0, (double) totalLength, sample);
    if (freeDrag)
        return raw;

    // snap to the nearest word edge within ~25 px
    const double maxDist = 25.0 / juce::jmax (1.0, (double) getWidth()) * viewLength;
    double best = maxDist;
    juce::int64 result = raw;
    for (auto& w : proc.getWords())
    {
        const auto edge = isStart ? w.start : w.end;
        const double d = std::abs ((double) edge - sample);
        if (d < best) { best = d; result = edge; }
    }
    return result;
}

//==============================================================================
void WaveformView::setSelection (juce::int64 a, juce::int64 b)
{
    if (b < a) std::swap (a, b);
    if (b - a < 64) { clearSelection(); return; }
    hasSelection = true;
    selStart = a;
    selEnd = b;
    updateActionBar();
    repaint();
    if (onSelectionChanged) onSelectionChanged();
}

void WaveformView::clearSelection()
{
    if (! hasSelection) return;
    hasSelection = false;
    updateActionBar();
    repaint();
    if (onSelectionChanged) onSelectionChanged();
}

bool WaveformView::selectionHas (FxType t) const
{
    if (! hasSelection) return false;
    for (auto& s : spots)
        if (s.type == t && s.enabled)
        {
            const auto overlap = juce::jmin (s.wordEnd, selEnd) - juce::jmax (s.wordStart, selStart);
            if (overlap > (selEnd - selStart) * 6 / 10)
                return true;
        }
    return false;
}

void WaveformView::applyToSelection (FxType t)
{
    if (! hasSelection) return;

    if (selectionHas (t))
    {
        proc.undoManager.beginNewTransaction ("Remove " + fxName (t));
        for (auto& s : spots)
        {
            const auto overlap = juce::jmin (s.wordEnd, selEnd) - juce::jmax (s.wordStart, selStart);
            if (s.type == t && s.enabled && overlap > (selEnd - selStart) * 6 / 10)
                proc.removeSpot (s.id);
        }
        return;
    }

    // turn on a matching section that's switched off, otherwise add a new one
    const auto tol = (juce::int64) (proc.getVocalSampleRate() * 0.03);
    for (auto& s : spots)
    {
        if (s.type == t && ! s.enabled && std::abs ((double) (s.wordStart - selStart)) < (double) tol
            && std::abs ((double) (s.wordEnd - selEnd)) < (double) tol)
        {
            proc.undoManager.beginNewTransaction ("Turn on");
            proc.setSpotEnabled (s.id, true);
            return;
        }
    }
    proc.addSpot (selStart, selEnd, t);
}

void WaveformView::updateActionBar()
{
    if (actionBar == nullptr)
        return;
    if (! hasSelection || proc.getVocal() == nullptr)
    {
        actionBar->setVisible (false);
        return;
    }
    actionBar->update();
    const float x0 = sampleToX ((double) selStart), x1 = sampleToX ((double) selEnd);
    const int w = 320, h = 34;
    const int cx = (int) juce::jlimit (0.0f, (float) getWidth(), (x0 + x1) * 0.5f);
    const auto wa = waveArea();
    auto b = juce::Rectangle<int> (w, h).withCentre ({ cx, (int) wa.getY() + 6 + h / 2 });
    b = b.constrainedWithin (getLocalBounds().reduced (4));
    actionBar->setBounds (b);
    actionBar->setVisible (true);
    actionBar->toFront (false);
}

//==============================================================================
void WaveformView::drawOverview (juce::Graphics& g, const std::vector<float>& ov, juce::Rectangle<float> area, juce::Colour colour) const
{
    if (ov.empty())
        return;

    const auto hop = (double) RenderedFx::overviewHop;
    const float mid = area.getCentreY();
    const float half = area.getHeight() * 0.5f;
    const int w = (int) area.getWidth();

    // per-pixel peaks, lightly smoothed, drawn as one mirrored shape with a soft vertical gradient
    std::vector<float> h ((size_t) juce::jmax (1, w), 0.0f);
    for (int px = 0; px < w; ++px)
    {
        const double s0 = xToSample ((float) px), s1 = xToSample ((float) px + 1.0f);
        auto b0 = (int) (s0 / hop), b1 = juce::jmax (b0 + 1, (int) (s1 / hop));
        b0 = juce::jlimit (0, (int) ov.size(), b0);
        b1 = juce::jlimit (0, (int) ov.size(), b1);
        float peak = 0.0f;
        for (int b = b0; b < b1; ++b)
            peak = juce::jmax (peak, ov[(size_t) b]);
        h[(size_t) px] = juce::jmin (half * 0.96f, std::pow (peak * 1.6f, 0.7f) * half);
    }
    std::vector<float> sm (h);
    for (int px = 1; px + 1 < w; ++px)
        sm[(size_t) px] = juce::jmax (h[(size_t) px], 0.25f * h[(size_t) px - 1] + 0.5f * h[(size_t) px] + 0.25f * h[(size_t) px + 1]);

    juce::Path p;
    p.startNewSubPath (area.getX(), mid);
    for (int px = 0; px < w; ++px)
        p.lineTo (area.getX() + (float) px, mid - sm[(size_t) px]);
    for (int px = w; --px >= 0;)
        p.lineTo (area.getX() + (float) px, mid + sm[(size_t) px]);
    p.closeSubPath();

    juce::ColourGradient grad (colour.withMultipliedAlpha (0.35f), 0.0f, area.getY(),
                               colour.withMultipliedAlpha (0.35f), 0.0f, area.getBottom(), false);
    grad.addColour (0.5, colour);
    g.setGradientFill (grad);
    g.fillPath (p);
}

void WaveformView::drawGrid (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const double sr = proc.getVocalSampleRate(), bpm = proc.getBpm();
    if (totalLength <= 0 || bpm <= 0)
        return;

    const double samplesPerBeat = 60.0 / bpm * sr;
    const double pxPerBar = 4.0 * samplesPerBeat / viewLength * area.getWidth();
    int barStep = 1;
    while (pxPerBar * barStep < 48.0) barStep *= 2;

    // beat position of vocal[0] in the song (from the DAW when it was captured)
    const double offsetBeats = proc.getVocalPpqAtStart();
    const double firstBeat = (viewStart / samplesPerBeat) + offsetBeats;
    const double lastBeat = ((viewStart + viewLength) / samplesPerBeat) + offsetBeats;

    g.setFont (uiFont (10.5f, true));
    for (int bar = (int) std::floor (firstBeat / 4.0); bar <= (int) std::ceil (lastBeat / 4.0); ++bar)
    {
        if (bar % barStep != 0) continue;
        const float x = sampleToX ((bar * 4.0 - offsetBeats) * samplesPerBeat);
        if (x < area.getX() || x > area.getRight()) continue;
        g.setColour (colours::outline.withAlpha (0.55f));
        g.drawVerticalLine ((int) x, rulerH, area.getBottom());
        g.setColour (colours::textDim);
        g.drawText (juce::String (bar + 1), (int) x + 3, 2, 40, (int) rulerH - 4, juce::Justification::centredLeft);
    }

    if (pxPerBar > 160.0) // beat lines when zoomed in
    {
        g.setColour (colours::outline.withAlpha (0.3f));
        for (int beat = (int) std::floor (firstBeat); beat <= (int) std::ceil (lastBeat); ++beat)
        {
            if (beat % 4 == 0) continue;
            const float x = sampleToX ((beat - offsetBeats) * samplesPerBeat);
            g.drawVerticalLine ((int) x, waveArea().getY(), area.getBottom());
        }
    }
}

void WaveformView::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();

    g.setColour (inset);
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.0f);

    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (1));

    const auto vocal = proc.getVocal();
    const auto status = proc.getStatus();

    if (vocal == nullptr || status == VocalRealmProcessor::Status::armed || status == VocalRealmProcessor::Status::capturing)
    {
        const bool listening = status == VocalRealmProcessor::Status::capturing;
        g.setColour (listening ? throwCol : textDim);
        g.setFont (uiFont (22.0f, true));
        g.drawText (listening ? "LISTENING" : "PLAY YOUR SONG ONCE", r.withTrimmedBottom (r.getHeight() * 0.25f),
                    juce::Justification::centred);
        g.setColour (textDim);
        g.setFont (uiFont (14.0f));
        g.drawText (listening ? "Let it run through, then press stop. Vocal Realm finds every word when the song stops."
                              : "Press play in your DAW, or drag a vocal file (WAV, AIFF, FLAC, MP3) right here.",
                    r.withTrimmedTop (r.getHeight() * 0.35f).reduced (20.0f, 0.0f), juce::Justification::centredTop);
        if (listening)
        {
            const float pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.006f);
            g.setColour (throwCol.withAlpha (0.25f + 0.5f * pulse));
            g.fillEllipse (r.getCentreX() - 6.0f, r.getHeight() * 0.22f, 12.0f, 12.0f);
        }
        g.restoreState();
        return;
    }

    const auto wa = waveArea();
    g.setColour (surface.withAlpha (0.6f));
    g.fillRect (r.withHeight (rulerH));
    g.setColour (line);
    g.fillRect (0.0f, rulerH, r.getWidth(), 1.0f);
    drawGrid (g, r);

    for (int k = 0; k < numFxTypes; ++k) // lane backgrounds
    {
        g.setColour (fxColour ((FxType) k).withAlpha (0.045f));
        g.fillRoundedRectangle (4.0f, rulerH + 4.0f + (float) k * (tagH + laneGap), r.getWidth() - 8.0f, tagH, tagH * 0.5f);
    }

    if (hasSelection) // highlighted section
    {
        const float x0 = sampleToX ((double) selStart), x1 = sampleToX ((double) selEnd);
        g.setColour (text.withAlpha (0.07f));
        g.fillRect (juce::Rectangle<float> (x0, rulerH, juce::jmax (1.0f, x1 - x0), r.getHeight() - rulerH));
        g.setColour (text.withAlpha (0.55f));
        g.fillRect (x0 - 0.75f, rulerH, 1.5f, r.getHeight() - rulerH);
        g.fillRect (x1 - 0.75f, rulerH, 1.5f, r.getHeight() - rulerH);
    }

    for (auto& s : spots) // section regions on the waveform
    {
        const float x0 = sampleToX ((double) s.wordStart), x1 = sampleToX ((double) s.wordEnd);
        if (x1 < 0 || x0 > r.getRight()) continue;
        const auto c = fxColour (s.type);
        g.setColour (c.withAlpha (s.enabled ? (s.id == hoverId ? 0.22f : 0.12f) : (s.id == hoverId ? 0.08f : 0.0f)));
        g.fillRect (juce::Rectangle<float> (x0, wa.getY(), juce::jmax (1.0f, x1 - x0), wa.getHeight()));
    }

    { // words lane
        const auto wl = wordLane();
        for (auto& w : proc.getWords())
        {
            const float x0 = sampleToX ((double) w.start), x1 = sampleToX ((double) w.end);
            if (x1 < 0 || x0 > r.getRight()) continue;
            const bool inSel = hasSelection && w.start < selEnd && w.end > selStart;
            g.setColour (inSel ? text.withAlpha (0.8f) : textDim.withAlpha (0.35f));
            g.fillRoundedRectangle (juce::Rectangle<float> (x0 + 1.0f, wl.getY(), juce::jmax (2.0f, x1 - x0 - 2.0f), wl.getHeight()), 2.5f);
        }
    }

    // effect audio underneath, then the vocal
    if (auto fx = proc.getFxForUi())
        for (int k = numFxTypes; --k >= 0;)
            drawOverview (g, fx->overview[k], wa, fxColour ((FxType) k).withAlpha (0.55f));
    drawOverview (g, proc.getVocalOverview(), wa, colours::vocal.withAlpha (0.85f));

    // section tags
    g.setFont (labelFont (10.5f));
    for (auto& s : spots)
    {
        auto tb = tagBounds (s);
        if (tb.getRight() < 0 || tb.getX() > r.getRight()) continue;
        const auto c = fxColour (s.type);
        const bool hover = s.id == hoverId;
        const bool custom = s.choice >= 0 || s.amount >= 0.0f || std::abs (s.levelDb) > 0.05f;
        const float rad = tagH * 0.5f;
        if (s.enabled)
        {
            g.setColour (c.withAlpha (0.25f));
            g.fillRoundedRectangle (tb.expanded (1.5f), rad + 1.5f);
            g.setColour (hover ? c.brighter (0.2f) : c);
            g.fillRoundedRectangle (tb, rad);
            g.setColour (bg);
        }
        else
        {
            g.setColour (c.withAlpha (hover ? 0.6f : 0.3f));
            g.drawRoundedRectangle (tb.reduced (0.5f), rad, 1.2f);
            g.setColour (c.withAlpha (hover ? 0.9f : 0.5f));
        }

        auto textArea = tb.toNearestInt();
        if (hover && tb.getWidth() >= 44.0f) textArea.removeFromRight (18);
        if (tb.getWidth() > 14.0f)
            g.drawText (tb.getWidth() > 70.0f ? fxName (s.type).toUpperCase() : juce::String (letter (s.type)),
                        textArea, juce::Justification::centred);

        if (custom) // small dot: this section has its own settings
        {
            g.setColour (s.enabled ? bg : c);
            g.fillEllipse (tb.getX() + 4.0f, tb.getY() + 4.0f, 4.0f, 4.0f);
        }
        if (hover)
            drawGear (g, gearBounds (s), s.enabled && tb.getWidth() >= 44.0f ? bg : c);
    }

    const auto pos = proc.getPlayPositionInVocal(); // playhead (DAW, preview, or where preview will start)
    if (pos >= 0)
    {
        const float x = sampleToX ((double) pos);
        if (x >= 0 && x <= r.getRight())
        {
            const bool moving = proc.isHostPlaying() || proc.isPreviewing();
            if (moving)
            {
                g.setColour (text.withAlpha (0.12f));
                g.fillRect (x - 3.0f, rulerH, 6.0f, r.getHeight() - rulerH);
            }
            g.setColour (text.withAlpha (moving ? 0.95f : 0.55f));
            g.fillRect (x - 0.75f, rulerH, 1.5f, r.getHeight() - rulerH);
            juce::Path tri; // marker in the ruler
            tri.addTriangle (x - 5.0f, 4.0f, x + 5.0f, 4.0f, x, 11.0f);
            g.fillPath (tri);
        }
    }

    if (proc.isRendering())
    {
        g.setColour (reverbCol.withAlpha (0.8f));
        const float phase = (float) (juce::Time::getMillisecondCounter() % 1200) / 1200.0f;
        g.fillRect (r.getWidth() * phase - 40.0f, r.getBottom() - 3.0f, 80.0f, 2.0f);
    }

    g.restoreState();
}

void WaveformView::updatePlayhead()
{
    const auto pos = proc.getPlayPositionInVocal();
    const float x = pos >= 0 ? sampleToX ((double) pos) : -1.0f;

    if (proc.isHostPlaying() && pos >= 0 && viewLength < (double) totalLength - 1.0
        && (x > (float) getWidth() * 0.92f || x < 0.0f) && dragMode == DragMode::none)
    {
        viewStart = (double) pos - viewLength * 0.08;
        clampView();
        updateActionBar();
        repaint();
        return;
    }

    if (std::abs (x - lastPlayX) >= 1.0f || proc.isRendering())
    {
        if (proc.isRendering())
            repaint();
        else
        {
            const int lo = (int) juce::jmin (x, lastPlayX) - 2, hi = (int) juce::jmax (x, lastPlayX) + 2;
            repaint (lo, 0, hi - lo, getHeight());
        }
        lastPlayX = x;
    }
}

//==============================================================================
void WaveformView::hintFor (juce::Point<float> p)
{
    if (! onHint) return;
    if (proc.getVocal() == nullptr) { onHint ({}); return; }

    if (hoverId >= 0)
    {
        for (auto& s : spots)
            if (s.id == hoverId)
            {
                if (gearBounds (s).expanded (2.0f).contains (p))
                    onHint ("Open this section's own settings: level, timing, length...");
                else
                    onHint (fxName (s.type) + (s.enabled ? " is ON. Click to turn it off." : " is OFF. Click to turn it on.")
                            + " Drag its edges to resize. Gear or right-click for its own settings.");
            }
        return;
    }
    if (p.y <= rulerH)
        onHint ("Click or drag in the ruler to choose where playback starts. Space plays and stops.");
    else
        onHint ("Drag across the vocal to highlight a section, or click a word. Then add a Delay, Stutter or Reverb (D / S / R). Scroll to zoom.");
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const int id = spotAt (e.position);
    if (id != hoverId)
    {
        hoverId = id;
        repaint();
    }

    auto cursor = juce::MouseCursor::NormalCursor;
    for (auto& s : spots)
    {
        const auto tb = tagBounds (s);
        if (tb.getWidth() >= 14.0f && e.position.y >= tb.getY() && e.position.y <= tb.getBottom()
            && (std::abs (e.position.x - tb.getX()) < edgeGrab || std::abs (e.position.x - tb.getRight()) < edgeGrab))
            cursor = juce::MouseCursor::LeftRightResizeCursor;
    }
    if (e.position.y <= rulerH && proc.getVocal() != nullptr)
        cursor = juce::MouseCursor::PointingHandCursor;
    else if (cursor == juce::MouseCursor::NormalCursor && e.position.y > wordLane().getY() - 2.0f && proc.getVocal() != nullptr)
        cursor = juce::MouseCursor::IBeamCursor;
    setMouseCursor (cursor);

    hintFor (e.position);
}

void WaveformView::mouseExit (const juce::MouseEvent&)
{
    if (hoverId != -1)
    {
        hoverId = -1;
        repaint();
    }
    if (onHint) onHint ({});
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    if (proc.getVocal() == nullptr)
        return;
    grabKeyboardFocus();

    dragMode = DragMode::none;
    dragSpotId = -1;

    if (! e.mods.isPopupMenu()) // edges of a section tag: resize
    {
        for (auto& s : spots)
        {
            const auto tb = tagBounds (s);
            if (tb.getWidth() < 14.0f || e.position.y < tb.getY() || e.position.y > tb.getBottom())
                continue;
            if (std::abs (e.position.x - tb.getX()) < edgeGrab || std::abs (e.position.x - tb.getRight()) < edgeGrab)
            {
                dragMode = std::abs (e.position.x - tb.getX()) < edgeGrab ? DragMode::resizeStart : DragMode::resizeEnd;
                dragSpotId = s.id;
                proc.undoManager.beginNewTransaction ("Resize section");
                return;
            }
        }
    }

    const int id = spotAt (e.position);
    if (id >= 0)
    {
        for (auto& s : spots)
        {
            if (s.id != id) continue;
            if (e.mods.isPopupMenu() || (hoverId == id && gearBounds (s).expanded (2.0f).contains (e.position)))
            {
                openSettings (id);
                return;
            }
        }
        dragMode = DragMode::tagClick;
        dragSpotId = id;
        return;
    }

    if (e.mods.isPopupMenu())
    {
        showEmptyMenu (e.position);
        return;
    }

    if (e.position.y <= rulerH) // the ruler: choose where playback starts
    {
        proc.setPreviewPosition ((juce::int64) juce::jlimit (0.0, (double) totalLength, xToSample (e.position.x)));
        dragMode = DragMode::scrub;
        repaint();
        return;
    }

    if (e.position.y > rulerH) // anywhere else: start highlighting
    {
        dragMode = DragMode::highlight;
        dragAnchor = xToSample (e.position.x);
    }
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    const bool freeDrag = e.mods.isAltDown();
    const double cur = xToSample (e.position.x);

    if (dragMode == DragMode::scrub)
    {
        proc.setPreviewPosition ((juce::int64) juce::jlimit (0.0, (double) totalLength, cur));
        repaint();
        return;
    }

    if (dragMode == DragMode::highlight && e.getDistanceFromDragStart() > 3)
    {
        const double a = juce::jmin (dragAnchor, cur), b = juce::jmax (dragAnchor, cur);
        setSelection (snap (a, true, freeDrag), snap (b, false, freeDrag));
    }
    else if ((dragMode == DragMode::resizeStart || dragMode == DragMode::resizeEnd) && dragSpotId >= 0)
    {
        for (auto& s : spots)
        {
            if (s.id != dragSpotId) continue;
            const auto minLen = (juce::int64) (proc.getVocalSampleRate() * 0.04);
            if (dragMode == DragMode::resizeStart)
                proc.setSpotRange (s.id, juce::jmin (snap (cur, true, freeDrag), s.wordEnd - minLen), s.wordEnd);
            else
                proc.setSpotRange (s.id, s.wordStart, juce::jmax (snap (cur, false, freeDrag), s.wordStart + minLen));
            break;
        }
        spots = proc.getSpots();
        repaint();
    }
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    const auto mode = dragMode;
    dragMode = DragMode::none;

    if (mode == DragMode::tagClick && e.getDistanceFromDragStart() < 4)
    {
        for (auto& s : spots)
        {
            if (s.id != dragSpotId) continue;
            if (e.mods.isAltDown() || e.mods.isCommandDown())
                proc.setSpotType (s.id, (FxType) (((int) s.type + 1) % numFxTypes)); // quick cycle: Delay > Stutter > Reverb
            else
                proc.toggleSpot (s.id);
            break;
        }
    }
    else if (mode == DragMode::highlight && e.getDistanceFromDragStart() <= 3)
    {
        if (auto* w = wordAt (xToSample (e.position.x))) // a click selects the word under the mouse
            setSelection (w->start, w->end);
        else
            clearSelection();
    }
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (spotAt (e.position) >= 0 || e.position.y > rulerH)
        return;
    viewStart = 0.0;
    viewLength = (double) juce::jmax ((juce::int64) 1, totalLength);
    updateActionBar();
    repaint();
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (totalLength <= 0)
        return;

    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        viewStart -= (double) d * viewLength * 0.5;
        clampView();
        updateActionBar();
        repaint();
    }
    else
        zoomAround (e.position.x, std::pow (0.5, (double) w.deltaY * 2.0));
}

void WaveformView::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomAround (e.position.x, 1.0 / juce::jmax (0.1, (double) scale));
}

bool WaveformView::keyPressed (const juce::KeyPress& k)
{
    const auto c = juce::CharacterFunctions::toUpperCase (k.getTextCharacter());
    if (hasSelection && ! k.getModifiers().isCommandDown())
    {
        if (c == 'D') { applyToSelection (FxType::throwFx); return true; }
        if (c == 'S') { applyToSelection (FxType::stutter); return true; }
        if (c == 'R') { applyToSelection (FxType::reverb);  return true; }
    }
    if (k == juce::KeyPress::spaceKey && onTogglePlay) { onTogglePlay(); return true; }
    if (k == juce::KeyPress::escapeKey) { clearSelection(); return true; }
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && hoverId >= 0)
    {
        proc.removeSpot (hoverId);
        hoverId = -1;
        return true;
    }
    return false;
}

void WaveformView::openSettings (int spotId)
{
    auto* parent = findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (parent == nullptr) return;

    for (auto& s : spots)
    {
        if (s.id != spotId) continue;
        auto area = parent->getLocalArea (this, tagBounds (s).toNearestInt());
        juce::CallOutBox::launchAsynchronously (std::make_unique<SectionEditor> (proc, spotId), area, parent);
        return;
    }
}

void WaveformView::showEmptyMenu (juce::Point<float> p)
{
    // right-click on the vocal: highlight the word there and offer the effects
    if (auto* w = wordAt (xToSample (p.x)))
        setSelection (w->start, w->end);

    juce::PopupMenu m;
    if (hasSelection)
    {
        m.addSectionHeader ("Highlighted section");
        for (int k = 0; k < numFxTypes; ++k)
            m.addItem (k + 1, (selectionHas ((FxType) k) ? "Remove " : "Add ") + fxName ((FxType) k));
        m.addSeparator();
    }
    m.addItem (10, "Zoom out");

    juce::Component::SafePointer<WaveformView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe] (int result)
    {
        if (safe == nullptr || result == 0) return;
        if (result >= 1 && result <= 3) safe->applyToSelection ((FxType) (result - 1));
        if (result == 10)
        {
            safe->viewStart = 0.0;
            safe->viewLength = (double) juce::jmax ((juce::int64) 1, safe->totalLength);
            safe->updateActionBar();
            safe->repaint();
        }
    });
}
