#pragma once

#include "Common.h"
#include "BinaryData.h"

namespace lw
{
    /** Inter, embedded (SIL Open Font License, see Resources/Fonts/OFL.txt). */
    struct Fonts
    {
        static juce::Typeface::Ptr regular()
        {
            static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::Inter_400Regular_ttf, BinaryData::Inter_400Regular_ttfSize);
            return t;
        }
        static juce::Typeface::Ptr semibold()
        {
            static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::Inter_600SemiBold_ttf, BinaryData::Inter_600SemiBold_ttfSize);
            return t;
        }
        static juce::Typeface::Ptr bold()
        {
            static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::Inter_700Bold_ttf, BinaryData::Inter_700Bold_ttfSize);
            return t;
        }
    };

    inline juce::Font uiFont (float size, bool strong = false)
    {
        return juce::Font (juce::FontOptions (strong ? Fonts::semibold() : Fonts::regular()).withHeight (size));
    }

    inline juce::Font uiFontBold (float size)
    {
        return juce::Font (juce::FontOptions (Fonts::bold()).withHeight (size));
    }

    /** Small spaced-out capital labels used across the UI. */
    inline juce::Font labelFont (float size = 10.0f)
    {
        return uiFont (size, true).withExtraKerningFactor (0.08f);
    }

    class VRLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        VRLookAndFeel()
        {
            using namespace colours;
            setDefaultSansSerifTypeface (Fonts::regular());
            setColour (juce::ResizableWindow::backgroundColourId, bg);
            setColour (juce::Label::textColourId, text);
            setColour (juce::Slider::textBoxTextColourId, text);
            setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
            setColour (juce::Slider::textBoxHighlightColourId, line);
            setColour (juce::Slider::backgroundColourId, line);
            setColour (juce::ComboBox::backgroundColourId, surface2);
            setColour (juce::ComboBox::outlineColourId, line);
            setColour (juce::ComboBox::textColourId, text);
            setColour (juce::ComboBox::arrowColourId, textDim);
            setColour (juce::PopupMenu::backgroundColourId, surface2);
            setColour (juce::PopupMenu::textColourId, text);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, line);
            setColour (juce::PopupMenu::highlightedTextColourId, text);
            setColour (juce::PopupMenu::headerTextColourId, textDim);
            setColour (juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            setColour (juce::TextButton::buttonOnColourId, throwCol);
            setColour (juce::TextButton::textColourOffId, text);
            setColour (juce::TextButton::textColourOnId, bg);
            setColour (juce::TooltipWindow::backgroundColourId, surface2);
            setColour (juce::TooltipWindow::textColourId, text);
            setColour (juce::TooltipWindow::outlineColourId, line);
            setColour (juce::TextEditor::backgroundColourId, surface2);
            setColour (juce::TextEditor::textColourId, text);
            setColour (juce::TextEditor::highlightColourId, line);
            setColour (juce::TextEditor::outlineColourId, line);
            setColour (juce::TextEditor::focusedOutlineColourId, throwCol);
            setColour (juce::CaretComponent::caretColourId, text);
            setColour (juce::ListBox::backgroundColourId, surface);
            setColour (juce::ListBox::textColourId, text);
            setColour (juce::ScrollBar::thumbColourId, line);
            setColour (juce::AlertWindow::backgroundColourId, surface);
            setColour (juce::AlertWindow::textColourId, text);
            setColour (juce::AlertWindow::outlineColourId, line);
            setColour (juce::TableHeaderComponent::backgroundColourId, surface2);
            setColour (juce::TableHeaderComponent::textColourId, text);
            setColour (juce::TableHeaderComponent::outlineColourId, line);
            setColour (juce::DocumentWindow::textColourId, text);
            setColour (juce::ToggleButton::textColourId, text);
            setColour (juce::ToggleButton::tickColourId, throwCol);
            setColour (juce::ToggleButton::tickDisabledColourId, textDim);
        }

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            return f.isBold() ? Fonts::semibold() : Fonts::regular();
        }

        juce::Font getLabelFont (juce::Label& l) override               { return uiFont (l.getFont().getHeight(), l.getFont().isBold()); }
        juce::Font getComboBoxFont (juce::ComboBox&) override            { return uiFont (13.0f); }
        juce::Font getPopupMenuFont() override                           { return uiFont (14.0f); }
        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return labelFont (juce::jmin (12.0f, (float) h * 0.42f)); }

        int getPopupMenuBorderSize() override { return 6; }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (colours::surface2);
            g.setColour (colours::line);
            g.drawRect (0, 0, w, h, 1);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::textColourId, colours::text);
            l->setColour (juce::Label::outlineWhenEditingColourId, colours::line);
            l->setColour (juce::TextEditor::backgroundColourId, colours::surface2);
            l->setColour (juce::TextEditor::textColourId, colours::text);
            l->setColour (juce::TextEditor::highlightColourId, colours::line);
            l->setFont (uiFont (12.0f, true));
            return l;
        }

        // Thin ring knob: track ring, glowing value arc, dot at the end
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            using namespace colours;
            const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
            const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
            const auto c = bounds.getCentre();
            const auto accent = s.isEnabled() ? s.findColour (juce::Slider::rotarySliderFillColourId) : textDim.withAlpha (0.4f);
            const float ring = juce::jmax (2.5f, r * 0.09f);
            const float rr = r - ring;

            // face
            juce::ColourGradient face (surface2.brighter (0.06f), c.x, c.y - r, surface.darker (0.2f), c.x, c.y + r, false);
            g.setGradientFill (face);
            g.fillEllipse (c.x - rr * 0.72f, c.y - rr * 0.72f, rr * 1.44f, rr * 1.44f);
            g.setColour (line.withAlpha (0.9f));
            g.drawEllipse (c.x - rr * 0.72f, c.y - rr * 0.72f, rr * 1.44f, rr * 1.44f, 1.0f);

            juce::Path track;
            track.addCentredArc (c.x, c.y, rr, rr, 0.0f, startAngle, endAngle, true);
            g.setColour (line);
            g.strokePath (track, juce::PathStrokeType (ring, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const bool bipolar = (bool) s.getProperties()["bipolar"];
            const float angle = startAngle + pos * (endAngle - startAngle);
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            if (std::abs (angle - from) > 0.01f)
            {
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, rr, rr, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
                g.setColour (accent.withAlpha (0.18f));
                g.strokePath (arc, juce::PathStrokeType (ring * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (accent);
                g.strokePath (arc, juce::PathStrokeType (ring, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            // pointer: short line from the face edge toward the centre
            const auto p1 = c.getPointOnCircumference (rr * 0.62f, angle);
            const auto p2 = c.getPointOnCircumference (rr * 0.30f, angle);
            g.setColour (s.isEnabled() ? text : textDim);
            g.drawLine ({ p1, p2 }, 2.0f);
        }

        // Linear sliders (section settings): thin track, accent fill, round thumb
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (style != juce::Slider::LinearHorizontal)
            {
                LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);
                return;
            }
            using namespace colours;
            const float cy = (float) y + (float) h * 0.5f;
            const auto accent = s.findColour (juce::Slider::thumbColourId);
            g.setColour (line);
            g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
            g.setColour (accent.withAlpha (0.85f));
            g.fillRoundedRectangle ((float) x, cy - 2.0f, sliderPos - (float) x, 4.0f, 2.0f);
            g.setColour (text);
            g.fillEllipse (sliderPos - 7.0f, cy - 7.0f, 14.0f, 14.0f);
            g.setColour (accent);
            g.fillEllipse (sliderPos - 3.5f, cy - 3.5f, 7.0f, 7.0f);
        }

        // Buttons: ghost style when off, filled with the accent when toggled on
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            using namespace colours;
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const float rad = juce::jmin (9.0f, r.getHeight() * 0.5f);
            const bool on = b.getToggleState();
            auto base = b.findColour (juce::TextButton::buttonColourId);
            juce::Colour fill = on ? b.findColour (juce::TextButton::buttonOnColourId)
                                   : (base.isTransparent() ? surface2 : base);
            if (over) fill = fill.brighter (0.07f);
            if (down) fill = fill.darker (0.08f);
            if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.45f);
            g.setColour (fill);
            g.fillRoundedRectangle (r, rad);
            g.setColour (on ? fill.brighter (0.15f) : line.withAlpha (over ? 1.0f : 0.8f));
            g.drawRoundedRectangle (r, rad, 1.0f);
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            const auto col = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
            g.setColour (b.isEnabled() ? col : col.withMultipliedAlpha (0.4f));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, 1);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            using namespace colours;
            auto r = juce::Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
            g.setColour (box.isEnabled() ? surface2 : surface2.withAlpha (0.4f));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (box.hasKeyboardFocus (false) ? box.findColour (juce::Slider::rotarySliderFillColourId) : line);
            g.drawRoundedRectangle (r, 8.0f, 1.0f);

            juce::Path chevron;
            const float ax = (float) w - 15.0f, ay = (float) h * 0.5f;
            chevron.startNewSubPath (ax - 3.5f, ay - 1.8f);
            chevron.lineTo (ax, ay + 1.8f);
            chevron.lineTo (ax + 3.5f, ay - 1.8f);
            g.setColour (box.isEnabled() ? textDim : textDim.withAlpha (0.4f));
            g.strokePath (chevron, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
            label.setJustificationType (juce::Justification::centredLeft);
        }

        // Toggle buttons are drawn as modern pill switches in the section colour
        void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
        {
            using namespace colours;
            const auto accent = b.findColour (juce::ToggleButton::tickColourId);
            auto r = b.getLocalBounds().toFloat();
            const float hgt = juce::jmin (18.0f, r.getHeight() - 2.0f);
            auto pill = juce::Rectangle<float> (hgt * 1.85f, hgt).withCentre (r.getCentre());
            const bool on = b.getToggleState();

            g.setColour (on ? accent : (over ? line.brighter (0.15f) : line));
            g.fillRoundedRectangle (pill, hgt * 0.5f);
            const float knob = hgt - 4.0f;
            const float kx = on ? pill.getRight() - knob - 2.0f : pill.getX() + 2.0f;
            g.setColour (on ? bg : textDim);
            g.fillEllipse (kx, pill.getY() + 2.0f, knob, knob);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
        {
            using namespace colours;
            g.setColour (surface2);
            g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6.0f);
            g.setColour (line);
            g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, 6.0f, 1.0f);
            g.setColour (text);
            g.setFont (uiFont (13.0f));
            g.drawFittedText (t, 10, 5, w - 20, h - 10, juce::Justification::centredLeft, 4);
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            const int textW = juce::GlyphArrangement::getStringWidthInt (uiFont (13.0f), t);
            const int w = juce::jmin (340, textW + 28);
            const int lines = 1 + textW / 312;
            return juce::Rectangle<int> (pos.x + 12, pos.y + 18, w, 14 + lines * 17).constrainedWithin (parent);
        }

        void drawCallOutBoxBackground (juce::CallOutBox& box, juce::Graphics& g, const juce::Path& path, juce::Image&) override
        {
            juce::ignoreUnused (box);
            g.setColour (colours::surface2);
            g.fillPath (path);
            g.setColour (colours::line);
            g.strokePath (path, juce::PathStrokeType (1.0f));
        }
    };
}
