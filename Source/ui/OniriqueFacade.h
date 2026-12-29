#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "OniriqueSobre.h"

//==============================================================================
//  Les pièces des façades sobres : le potard et son nom, le champ, le bouton, le choix, le fader, le niveau. Le même
//  fichier dans PUNCH, SHAPER, TAME, HORIZON et WISP. Tout est en points ; la façade est mise à l'échelle d'un bloc.
//==============================================================================
namespace onirique::facade
{

using namespace juce;
using State = AudioProcessorValueTreeState;

inline void setPlain (RangedAudioParameter& p, float plain)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.convertTo0to1 (plain));
    p.endChangeGesture();
}

/** Relie un curseur à son paramètre ; un double-clic le remet à sa valeur de départ. */
inline std::unique_ptr<State::SliderAttachment> attach (State& state, const String& id, Slider& s)
{
    auto attachment = std::make_unique<State::SliderAttachment> (state, id, s);
    auto* p = state.getParameter (id);
    s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    s.setTitle (p->getName (40));
    return attachment;
}

//==============================================================================
/** Un potard, son nom dessus, sa valeur dessous ; un clic sur la valeur permet de la taper. */
class Dial final : public Component
{
public:
    explicit Dial (const String& nameToShow) : name (nameToShow)
    {
        slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        slider.setMouseDragSensitivity (230);
        slider.onValueChange = [this] { updateText(); };
        addAndMakeVisible (slider);

        value.getProperties().set ("pill", true);
        value.setJustificationType (Justification::centred);
        value.setEditable (true);
        value.onEditorShow = [this]
        {
            if (auto* editor = value.getCurrentTextEditor())
            {
                editor->setFont (sobre::mono (valueSize));
                editor->setJustification (Justification::centred);
            }
        };
        value.onTextChange = [this]
        {
            slider.setValue (slider.getValueFromText (value.getText()), sendNotificationSync);
            updateText();
        };
        addAndMakeVisible (value);
        setInterceptsMouseClicks (false, true);
    }

    void follow (State& state, const String& id)
    {
        attachment.reset();
        attachment = attach (state, id, slider);
        updateText();
    }

    void release()   { attachment.reset(); }

    void updateText()
    {
        const auto written = shown != nullptr ? shown (slider.getValue()) : slider.getTextFromValue (slider.getValue());
        value.setText (sobre::sentence (written), dontSendNotification);
    }

    void setName (const String& n)        { if (name != n) { name = n; repaint(); } }
    void setTip (const String& words)     { slider.setTooltip (words); value.setTooltip (words); }
    void setAccent (Colour c)
    {
        const auto argb = (int64) c.getARGB();
        if (slider.getProperties().contains ("accent") && (int64) slider.getProperties()["accent"] == argb) return;
        slider.getProperties().set ("accent", argb);
        slider.repaint();
    }

    /** Le centre et le rayon du potard, en points. */
    void place (float x, float y, float R, float nameSize = 0.0f)
    {
        radius = R;
        const auto large = R > 36.0f;
        nameHeight = nameSize > 0.0f ? nameSize : (large ? 15.0f : 12.5f);
        valueSize = large ? 16.0f : 12.5f;

        const auto half = jmax (R * 1.55f, 40.0f), top = R * 1.46f + 12.0f + nameHeight, bottom = R * 1.3f + (large ? 20.0f : 16.0f) + 7.0f;
        const auto area = Rectangle<float> (x - half, y - top, half * 2.0f, top + bottom).getSmallestIntegerContainer();
        setBounds (area);
        centre = { x - (float) area.getX(), y - (float) area.getY() };
        slider.setBounds (Rectangle<float> (3.0f * R, 3.0f * R).withCentre (centre).toNearestInt());
        value.getProperties().set ("px", valueSize);
        value.setBounds (Rectangle<float> (half * 2.0f, valueSize + 8.0f)
                             .withCentre ({ centre.x, centre.y + bottom - 7.0f - valueSize * 0.36f }).toNearestInt());
        value.toFront (false);
        updateText();
    }

    void paint (Graphics& g) override
    {
        sobre::write (g, name, centre.x, centre.y - radius * 1.46f - 10.0f, sobre::text (nameHeight), sobre::ink);
    }

    /** Une autre façon d'écrire la valeur ; vide : celle du paramètre. */
    std::function<String (double)> shown;

    Slider slider;
    Label value;

private:
    String name;
    Point<float> centre;
    float radius = 20.0f, nameHeight = 12.5f, valueSize = 12.5f;
    std::unique_ptr<State::SliderAttachment> attachment;
};

//==============================================================================
/** Une valeur dans son cadre, à tirer vers le haut ou le bas. */
class Field final : public Slider
{
public:
    Field()
    {
        setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        setMouseDragSensitivity (220);
        setMouseCursor (MouseCursor::UpDownResizeCursor);
    }

    void follow (State& state, const String& id)   { attachment.reset(); attachment = attach (state, id, *this); }
    void setTip (const String& words)              { setTooltip (words); }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto hot = isMouseOverOrDragging();
        sobre::box (g, r, hot, jmin (8.0f, r.getHeight() * 0.27f));
        const auto value = getValue();
        const auto text = sobre::sentence (shown != nullptr ? shown (value) : getTextFromValue (value));
        g.setColour (hot ? Colours::white : text == "Auto" ? sobre::dim : sobre::ink);
        g.setFont (sobre::mono (px));
        g.drawText (text, r, Justification::centred, false);
    }

    void mouseEnter (const MouseEvent& e) override   { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override    { Slider::mouseExit (e); repaint(); }

    std::function<String (double)> shown;
    float px = 13.0f;

private:
    std::unique_ptr<State::SliderAttachment> attachment;
};

//==============================================================================
/** Un bouton à deux états, relié ou non à un paramètre. */
class Toggle final : public Button
{
public:
    explicit Toggle (const String& words, bool toggles = true) : Button (words)
    {
        setClickingTogglesState (toggles);
        setMouseCursor (MouseCursor::PointingHandCursor);
    }

    void follow (State& state, const String& id)
    {
        attachment.reset();
        attachment = std::make_unique<State::ButtonAttachment> (state, id, *this);
    }

    void setTip (const String& words)   { setTooltip (words); }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto on = getToggleState(), hot = (over || down) && isEnabled();

        if (on && colour != Colour())
        {
            g.setColour (colour);
            g.fillRoundedRectangle (r, radius);
        }
        else if (on)
            sobre::litBox (g, r, radius);
        else
            sobre::box (g, r, hot, radius);

        const auto ink = on ? (colour != Colour() ? sobre::ground : Colours::white) : ! isEnabled() ? sobre::low : hot ? sobre::ink : sobre::dim;
        g.setColour (ink);

        if (draw != nullptr)
            draw (g, r, ink);
        else
        {
            g.setFont (sobre::text (px));
            g.drawText (getName(), r, Justification::centred, false);
        }
    }

    std::function<void (Graphics&, Rectangle<float>, Colour)> draw;
    Colour colour;         // l'allumage d'une bande à sa couleur ; sinon celle de l'interface
    float px = 12.0f, radius = 8.0f;

private:
    std::unique_ptr<State::ButtonAttachment> attachment;
};

//==============================================================================
/** Quelques choix côte à côte, celui du moment allumé. */
class Choice final : public Component, public SettableTooltipClient
{
public:
    Choice (RangedAudioParameter& p, StringArray names) : parameter (p), items (std::move (names))
    {
        setMouseCursor (MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (true);
        setTitle (p.getName (40));
        listener = std::make_unique<ParameterAttachment> (p, [this] (float) { repaint(); });
    }

    void setTip (const String& words)   { setTooltip (words); }
    int current() const                 { return roundToInt (parameter.convertFrom0to1 (parameter.getValue())); }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        sobre::box (g, r);
        const auto each = r.getWidth() / (float) items.size();

        for (int i = 0; i < items.size(); ++i)
        {
            const auto cell = Rectangle<float> ((float) i * each, 0.0f, each, r.getHeight());
            const auto on = i == current();
            if (on) sobre::litBox (g, cell.reduced (2.0f), 6.0f);
            g.setColour (on ? Colours::white : i == hovered ? sobre::ink : sobre::dim);
            g.setFont (sobre::text (12.0f));
            g.drawText (items[i], cell, Justification::centred, false);
        }
    }

    void mouseMove (const MouseEvent& e) override   { hover (at (e.position.x)); }
    void mouseExit (const MouseEvent&) override     { hover (-1); }
    void mouseDown (const MouseEvent& e) override   { choose (at (e.position.x)); }

    bool keyPressed (const KeyPress& key) override
    {
        const auto step = key == KeyPress::leftKey ? -1 : key == KeyPress::rightKey ? 1 : 0;
        if (step == 0) return false;
        choose (jlimit (0, items.size() - 1, current() + step));
        return true;
    }

private:
    int at (float x) const   { return jlimit (0, items.size() - 1, (int) (x * (float) items.size() / (float) jmax (1, getWidth()))); }
    void hover (int i)       { if (i != hovered) { hovered = i; repaint(); } }
    void choose (int i)      { if (i != current()) setPlain (parameter, (float) i); }

    RangedAudioParameter& parameter;
    StringArray items;
    int hovered = -1;
    std::unique_ptr<ParameterAttachment> listener;
};

//==============================================================================
/** Un choix dans son cadre ; il ouvre une liste. */
class Selector final : public Button
{
public:
    explicit Selector (const String& name) : Button (name)   { setMouseCursor (MouseCursor::PointingHandCursor); }

    void show (const String& t)         { if (text != t) { text = t; setTitle (getName() + " " + t); repaint(); } }
    void setTip (const String& words)   { setTooltip (words); }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat();
        const auto open = (bool) getProperties()["open"];
        sobre::box (g, r, over || down || open);
        sobre::chevron (g, { r.getRight() - 16.0f, r.getCentreY() }, sobre::dim, open);
        g.setColour (sobre::ink);
        g.setFont (sobre::text (12.0f));
        g.drawText (text, r.withTrimmedLeft (12.0f).withTrimmedRight (26.0f), Justification::centredLeft, true);
    }

private:
    String text;
};

/** La liste qu'ouvre un choix : chaque nom et ce qu'il fait, sous le bouton ou au-dessus s'il n'y a pas la place. Elle
    couvre toute la façade : un clic à côté ou Échap la referme. */
class ListSheet final : public Component
{
public:
    struct Row { String name, words; };

    ListSheet()   { setWantsKeyboardFocus (true); }

    void open (std::vector<Row> newRows, int current, Component& button, std::function<void (int)> chosenCallback)
    {
        close();
        rows = std::move (newRows);
        chosen = current;
        hovered = -1;
        target = &button;
        onChoose = std::move (chosenCallback);

        nameWidth = 0.0f;
        float wordsWidth = 0.0f;
        for (const auto& row : rows)
        {
            nameWidth = jmax (nameWidth, GlyphArrangement::getStringWidth (sobre::text (13.0f), row.name));
            wordsWidth = jmax (wordsWidth, GlyphArrangement::getStringWidth (sobre::text (12.0f), row.words));
        }
        const auto width = jmax ((float) button.getWidth(), 2.0f * kPadding + 24.0f + nameWidth + (wordsWidth > 0.0f ? 24.0f + wordsWidth : 0.0f));
        const auto height = 2.0f * kPadding + (float) rows.size() * kStride;
        const auto from = getLocalArea (&button, button.getLocalBounds()).toFloat();
        card = Rectangle<float> (width, height).withPosition (from.getX(), from.getBottom() + 6.0f + height < (float) getHeight() ? from.getBottom() + 6.0f : from.getY() - 6.0f - height);
        card.setX (jlimit (8.0f, (float) getWidth() - 8.0f - width, card.getX()));

        button.getProperties().set ("open", true);
        button.repaint();
        setVisible (true);
        toFront (true);
        grabKeyboardFocus();
        repaint();
    }

    void close()
    {
        if (target != nullptr)
        {
            target->getProperties().set ("open", false);
            target->repaint();
        }
        target = nullptr;
        setVisible (false);
    }

    void paint (Graphics& g) override
    {
        Path outline;
        outline.addRoundedRectangle (card, 12.0f);
        DropShadow (Colours::black.withAlpha (0.6f), 28, { 0, 10 }).drawForPath (g, outline);
        g.setColour (Colour (0xff121012));
        g.fillPath (outline);
        g.setColour (Colour (0xff4a4347));
        g.drawRoundedRectangle (card.reduced (0.5f), 12.0f, 1.0f);

        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto r = rowArea (i);
            const auto on = i == chosen, hot = i == hovered;
            if (on)
                sobre::litBox (g, r.reduced (0.0f, 1.0f), 7.0f);
            else if (hot)
            {
                g.setColour (Colours::white.withAlpha (0.07f));
                g.fillRoundedRectangle (r.reduced (0.0f, 1.0f), 7.0f);
            }
            const auto text = r.withTrimmedLeft (12.0f).withTrimmedRight (12.0f);
            g.setColour (on || hot ? Colours::white : sobre::ink);
            g.setFont (sobre::text (13.0f));
            g.drawText (rows[(size_t) i].name, text, Justification::centredLeft, false);
            g.setColour (on || hot ? sobre::ink : sobre::dim);
            g.setFont (sobre::text (12.0f));
            g.drawText (rows[(size_t) i].words, text.withTrimmedLeft (nameWidth + 24.0f), Justification::centredLeft, false);
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        if (const auto i = rowAt (e.position); i != hovered)
        {
            hovered = i;
            setMouseCursor (i >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const MouseEvent&) override   { hovered = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { if (const auto i = rowAt (e.position); i >= 0) choose (i); else if (! card.contains (e.position)) close(); }

    bool keyPressed (const KeyPress& key) override
    {
        if (key == KeyPress::escapeKey)
            close();
        else if (key == KeyPress::upKey || key == KeyPress::downKey)
        {
            const auto n = (int) rows.size();
            hovered = ((hovered < 0 ? chosen : hovered) + (key == KeyPress::upKey ? n - 1 : 1)) % n;
            repaint();
        }
        else if (key == KeyPress::returnKey && hovered >= 0)
            choose (hovered);
        else
            return false;
        return true;
    }

private:
    static constexpr float kPadding = 6.0f, kStride = 32.0f;

    Rectangle<float> rowArea (int i) const   { return { card.getX() + kPadding, card.getY() + kPadding + (float) i * kStride, card.getWidth() - 2.0f * kPadding, kStride }; }
    int rowAt (Point<float> p) const         { for (int i = 0; i < (int) rows.size(); ++i) if (rowArea (i).contains (p)) return i; return -1; }

    void choose (int i)
    {
        const auto callback = onChoose;
        close();
        if (callback)
            callback (i);
    }

    std::vector<Row> rows;
    int chosen = -1, hovered = -1;
    float nameWidth = 0.0f;
    Rectangle<float> card;
    Component::SafePointer<Component> target;
    std::function<void (int)> onChoose;
};

//==============================================================================
/** Ce qui se clique et se dessine à sa façon. */
class Pad final : public Component, public SettableTooltipClient
{
public:
    Pad()   { setMouseCursor (MouseCursor::PointingHandCursor); }

    std::function<void (Graphics&, Rectangle<float>, bool over)> draw;
    std::function<void()> onClick;

    void setTip (const String& words)   { setTooltip (words); }
    void paint (Graphics& g) override   { if (draw) draw (g, getLocalBounds().toFloat(), isMouseOver()); }
    void mouseEnter (const MouseEvent&) override   { repaint(); }
    void mouseExit (const MouseEvent&) override    { repaint(); }
    void mouseUp (const MouseEvent& e) override
    {
        if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }
};

//==============================================================================
/** Le bouton d'un fader : une plaquette sombre et son trait. */
inline void faderCap (Graphics& g, Point<float> c, Colour line, bool hot)
{
    const auto cap = Rectangle<float> (26.0f, 15.0f).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (cap.translated (0.0f, 2.0f), 4.0f);
    g.setGradientFill (ColourGradient (Colour (hot ? 0xff5a5357 : 0xff4a4447), 0.0f, cap.getY(), Colour (0xff181518), 0.0f, cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (Colour (0xff5a5357));
    g.drawRoundedRectangle (cap.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (line);
    g.fillRoundedRectangle (Rectangle<float> (16.0f, 2.0f).withCentre (c), 1.0f);
}

/** Un fader vertical, à prendre où l'on veut sur sa course. */
class Fader final : public Slider
{
public:
    Fader()
    {
        setSliderStyle (Slider::LinearVertical);
        setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        setSliderSnapsToMousePosition (false);
    }

    void follow (State& state, const String& id)   { attachment.reset(); attachment = attach (state, id, *this); }
    void setTip (const String& words)              { setTooltip (words); }

    /** La course va de `top` à `top + travel`, en points de la façade ; le fader déborde de chaque côté pour sa plaquette. */
    void place (float centreX, float top, float travel)
    {
        const auto margin = 12.0f;   // celle que JUCE garde aux deux bouts d'un fader de cette largeur
        setBounds (Rectangle<float> (centreX - 15.0f, top - margin, 30.0f, travel + 2.0f * margin).toNearestInt());
    }

    void paint (Graphics& g) override
    {
        const auto cx = (float) getWidth() * 0.5f;
        const auto top = (float) getPositionOfValue (getMaximum()), bottom = (float) getPositionOfValue (getMinimum());
        g.setColour (Colour (0xff232023));
        g.fillRoundedRectangle (cx - 2.0f, top, 4.0f, bottom - top, 2.0f);

        if (getMinimum() < 0.0 && getMaximum() > 0.0 && markZero)
        {
            g.setColour (sobre::idle);
            g.fillRect (cx - 7.0f, (float) getPositionOfValue (0.0) - 0.5f, 14.0f, 1.0f);
        }

        faderCap (g, { cx, (float) getPositionOfValue (getValue()) }, line, isMouseOverOrDragging());
    }

    void mouseEnter (const MouseEvent& e) override   { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override    { Slider::mouseExit (e); repaint(); }

    Colour line { Colours::white };
    bool markZero = true;

private:
    std::unique_ptr<State::SliderAttachment> attachment;
};

/** Une dose, tirée de gauche à droite. */
class Amount final : public Slider
{
public:
    Amount()
    {
        setSliderStyle (Slider::LinearHorizontal);
        setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    }

    void follow (State& state, const String& id)   { attachment.reset(); attachment = attach (state, id, *this); }
    void setTip (const String& words)              { setTooltip (words); }

    void paint (Graphics& g) override
    {
        const auto cy = (float) getHeight() * 0.5f;
        const auto left = (float) getPositionOfValue (getMinimum()), right = (float) getPositionOfValue (getMaximum()), x = (float) getPositionOfValue (getValue());
        g.setColour (Colour (0xff2a262a));
        g.fillRoundedRectangle (left, cy - 2.0f, right - left, 4.0f, 2.0f);
        g.setColour (sobre::accent());
        g.fillRoundedRectangle (left, cy - 2.0f, x - left, 4.0f, 2.0f);
        const auto r = isMouseOverOrDragging() ? 9.0f : 8.0f;
        g.setColour (sobre::ink);
        g.fillEllipse (Rectangle<float> (2.0f * r, 2.0f * r).withCentre ({ x, cy }));
    }

    void mouseEnter (const MouseEvent& e) override   { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const MouseEvent& e) override    { Slider::mouseExit (e); repaint(); }

private:
    std::unique_ptr<State::SliderAttachment> attachment;
};

//==============================================================================
/** Une colonne de niveau, de 0 (vide) à 1 (pleine), et sa crête tenue. */
inline void meter (Graphics& g, Rectangle<float> r, float level, float peak, Colour colour, Colour peakColour = sobre::ink)
{
    g.setColour (Colour (0xff1a171a));
    g.fillRoundedRectangle (r, 2.0f);
    if (level > 0.0f)
    {
        g.setColour (colour);
        g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * jmin (1.0f, level)), 2.0f);
    }
    if (peak > 0.0f)
    {
        g.setColour (peakColour);
        g.fillRect (r.getX(), r.getBottom() - r.getHeight() * jmin (1.0f, peak) - 1.0f, r.getWidth(), 2.0f);
    }
}

/** Le témoin de marche d'une bande. */
inline void power (Graphics& g, Point<float> c, float R, Colour colour, bool on, bool hot)
{
    const auto r = Rectangle<float> (2.0f * R, 2.0f * R).withCentre (c);
    const auto ink = on ? colour : hot ? sobre::dim : sobre::low;
    g.setColour (sobre::well);
    g.fillEllipse (r);
    g.setColour (on ? colour : hot ? sobre::idle.brighter (0.25f) : sobre::frame);
    g.drawEllipse (r.reduced (0.75f), 1.5f);
    Path p;
    p.addCentredArc (c.x, c.y + R * 0.06f, R * 0.42f, R * 0.42f, 0.0f, degreesToRadians (42.0f), degreesToRadians (318.0f), true);
    p.startNewSubPath (c.x, c.y - R * 0.5f);
    p.lineTo (c.x, c.y - R * 0.05f);
    g.setColour (ink);
    g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

/** Le « S » rond d'une écoute seule. */
inline void solo (Graphics& g, Point<float> c, float R, bool on, bool hot)
{
    const auto r = Rectangle<float> (2.0f * R, 2.0f * R).withCentre (c);
    g.setColour (on ? sobre::ink : sobre::well);
    g.fillEllipse (r);
    g.setColour (on ? sobre::ink : hot ? sobre::idle.brighter (0.25f) : sobre::frame);
    g.drawEllipse (r.reduced (0.75f), 1.5f);
    g.setColour (on ? sobre::ground : hot ? sobre::ink : sobre::dim);
    g.setFont (sobre::text (R * 1.05f));
    g.drawText ("S", r, Justification::centred, false);
}

/** Tout redessiner, enfants compris : la couleur de l'interface vient de changer. */
inline void repaintAll (Component& c)
{
    c.repaint();
    for (auto* child : c.getChildren())
        repaintAll (*child);
}

} // namespace onirique::facade
