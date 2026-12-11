#pragma once

#include "Common.h"

namespace lw
{
    inline juce::Font uiFont (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    class VRLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        VRLookAndFeel()
        {
            using namespace colours;
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::Label::textColourId, text);
            setColour (juce::Slider::textBoxTextColourId, textDim);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxHighlightColourId, outline);
            setColour (juce::ComboBox::backgroundColourId, panelHi);
            setColour (juce::ComboBox::outlineColourId, outline);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::PopupMenu::backgroundColourId, panelHi);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, outline);
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, textDim);
            setColour (juce::TextButton::buttonColourId, panelHi);
            setColour (juce::TextButton::buttonOnColourId, throwCol);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, bg);
            setColour (juce::TooltipWindow::backgroundColourId, panelHi);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, outline);
            setColour (juce::TextEditor::backgroundColourId, panelHi);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, outline);
            setColour (juce::TextEditor::outlineColourId, outline);
            setColour (juce::TextEditor::focusedOutlineColourId, throwCol);
            setColour (juce::CaretComponent::caretColourId, text);
            setColour (juce::ListBox::backgroundColourId, panel);
            setColour (juce::ListBox::textColourId, text);
            setColour (juce::ScrollBar::thumbColourId, outline);
            setColour (juce::AlertWindow::backgroundColourId, panel);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, outline);
            setColour (juce::TableHeaderComponent::backgroundColourId, panelHi);
            setColour (juce::TableHeaderComponent::textColourId, text);
            setColour (juce::TableHeaderComponent::outlineColourId, outline);
            setColour (juce::DocumentWindow::textColourId, text);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, throwCol);
            setColour (juce::ToggleButton::tickDisabledColourId, textDim);
        }

        juce::Font getLabelFont (juce::Label& l) override              { return uiFont (l.getFont().getHeight()); }
        juce::Font getComboBoxFont (juce::ComboBox&) override           { return uiFont (13.0f); }
        juce::Font getPopupMenuFont() override                          { return uiFont (14.0f); }
        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (juce::jmin (14.0f, (float) h * 0.48f), true); }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            using namespace colours;
            const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
            const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
            const auto c = bounds.getCentre();
            const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
            const bool enabled = s.isEnabled();
            const float trackW = juce::jmax (2.5f, r * 0.14f);

            // body
            g.setColour (panelHi);
            g.fillEllipse (c.x - r * 0.72f, c.y - r * 0.72f, r * 1.44f, r * 1.44f);
            g.setColour (outline);
            g.drawEllipse (c.x - r * 0.72f, c.y - r * 0.72f, r * 1.44f, r * 1.44f, 1.0f);

            // track
            juce::Path track;
            track.addCentredArc (c.x, c.y, r - trackW, r - trackW, 0.0f, startAngle, endAngle, true);
            g.setColour (outline);
            g.strokePath (track, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // value arc (bipolar knobs fill from the middle)
            const bool bipolar = (bool) s.getProperties()["bipolar"];
            const float angle = startAngle + pos * (endAngle - startAngle);
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            if (std::abs (angle - from) > 0.01f)
            {
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, r - trackW, r - trackW, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
                g.setColour (enabled ? accent : textDim.withAlpha (0.5f));
                g.strokePath (arc, juce::PathStrokeType (trackW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // pointer
            const auto tip = c.getPointOnCircumference (r * 0.55f, angle);
            const auto base = c.getPointOnCircumference (r * 0.15f, angle);
            g.setColour (enabled ? text : textDim);
            g.drawLine ({ base, tip }, 2.2f);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::textColourId, colours::textDim);
            l->setColour (juce::Label::outlineWhenEditingColourId, colours::outline);
            l->setColour (juce::TextEditor::backgroundColourId, colours::panelHi);
            l->setColour (juce::TextEditor::textColourId, colours::text);
            l->setColour (juce::TextEditor::highlightColourId, colours::outline);
            l->setFont (uiFont (12.0f, true));
            return l;
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            using namespace colours;
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();
            auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : b.findColour (juce::TextButton::buttonColourId);
            if (over) fill = fill.brighter (0.08f);
            if (down) fill = fill.darker (0.1f);
            if (! b.isEnabled()) fill = fill.withAlpha (0.4f);
            g.setColour (fill);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (on ? fill.brighter (0.2f) : outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            using namespace colours;
            auto r = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
            g.setColour (box.isEnabled() ? panelHi : panelHi.withAlpha (0.4f));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (box.hasKeyboardFocus (false) ? box.findColour (juce::Slider::rotarySliderFillColourId) : outline);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);

            juce::Path arrow;
            const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
            arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
            g.setColour (box.isEnabled() ? textDim : textDim.withAlpha (0.4f));
            g.fillPath (arrow);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setJustificationType (juce::Justification::centredLeft);
        }

        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
        {
            using namespace colours;
            // used as a power switch: a ring that lights up in the section colour
            const auto accent = b.findColour (juce::ToggleButton::tickColourId);
            auto r = b.getLocalBounds().toFloat();
            const float d = juce::jmin (r.getWidth(), r.getHeight()) - 4.0f;
            auto circle = juce::Rectangle<float> (d, d).withCentre (r.getCentre());
            const bool on = b.getToggleState();

            if (on)
            {
                g.setColour (accent.withAlpha (0.25f));
                g.fillEllipse (circle.expanded (2.0f));
            }
            g.setColour (on ? accent : (over ? textDim : outline.brighter (0.2f)));
            g.fillEllipse (circle.reduced (d * 0.18f));
            g.setColour (on ? accent.brighter (0.3f) : outline);
            g.drawEllipse (circle, 1.2f);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
        {
            using namespace colours;
            g.setColour (panelHi);
            g.fillRoundedRectangle (0, 0, (float) w, (float) h, 5.0f);
            g.setColour (outline);
            g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 5.0f, 1.0f);
            g.setColour (text);
            g.setFont (uiFont (13.0f));
            g.drawFittedText (t, 8, 4, w - 16, h - 8, juce::Justification::centredLeft, 4);
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            const int w = juce::jmin (320, juce::GlyphArrangement::getStringWidthInt (uiFont (13.0f), t) + 24);
            const int lines = 1 + juce::GlyphArrangement::getStringWidthInt (uiFont (13.0f), t) / 300;
            const int h = 12 + lines * 17;
            return juce::Rectangle<int> (pos.x + 12, pos.y + 18, w, h).constrainedWithin (parent);
        }
    };
}
