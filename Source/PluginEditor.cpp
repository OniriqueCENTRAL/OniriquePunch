#include "PluginEditor.h"
#include "ui/OniriqueWindowSize.h"

#include <BinaryData.h>

namespace onirique
{

namespace
{
    using namespace facade;

    // Where things lie, in points, the bar included.
    constexpr float kLeft = 24.0f, kRight = 908.0f, kSideX = 944.0f, kFootY = 476.0f;
    const Rectangle<int> kStrip { 24, 112, 884, 66 }, kGraph { 16, 194, 900, 270 }, kFoot { 24, 477, 884, 236 }, kSide { 945, 53, 215, 667 };

    float value (State& s, const String& id) { return s.getRawParameterValue (id)->load(); }
    bool isOn (State& s, const String& id) { return value (s, id) > 0.5f; }
    int bandCount (State& s) { return jlimit (1, 3, roundToInt (value (s, "bands")) + 1); }
    void set (State& s, const String& id, float plain) { if (auto* p = s.getParameter (id)) setPlain (*p, plain); }
    void flip (State& s, const String& id) { set (s, id, isOn (s, id) ? 0.0f : 1.0f); }

    /** The edges of the bands in use, in Hz, from 20 Hz to 20 kHz. */
    std::vector<float> edges (State& s)
    {
        const auto n = bandCount (s);
        const auto x1 = value (s, "xover1"), x2 = jmax (value (s, "xover2"), x1 * 1.25f);
        if (n == 1) return { 20.0f, 20000.0f };
        if (n == 2) return { 20.0f, x1, 20000.0f };
        return { 20.0f, x1, x2, 20000.0f };
    }

    float xOf (float hz, float width) { return width * std::log10 (jlimit (20.0f, 20000.0f, hz) / 20.0f) / 3.0f; }
    float hzOf (float x, float width) { return 20.0f * std::pow (10.0f, 3.0f * x / width); }

    String figures (float hz) { return hz < 1000.0f ? String (roundToInt (hz)) : hz < 9950.0f && std::abs (hz / 1000.0f - std::round (hz / 1000.0f)) > 0.05f ? String (hz / 1000.0f, 1) : String (roundToInt (hz / 1000.0f)); }
    String unit (float hz)    { return hz < 1000.0f ? " Hz" : " kHz"; }
    String hzText (float hz)  { return figures (hz) + unit (hz); }

    String rangeText (float from, float to)
    {
        return figures (from) + (unit (from) == unit (to) ? String() : unit (from)) + String::fromUTF8 (" – ") + hzText (to);
    }

    String dbText (float db, int decimals = 1)
    {
        if (db <= -99.0f) return "-inf";
        return (db < -0.05f ? "-" : db > 0.05f ? "+" : "") + String (std::abs (db), decimals);
    }

    String bandName (int b, int count)
    {
        if (count == 1) return "Full range";
        if (count == 2) return b == 0 ? "Low" : "High";
        return b == 0 ? "Low" : b == 1 ? "Mid" : "High";
    }

    Path modeIcon (int mode, Point<float> at)
    {
        Path p;
        p.startNewSubPath (at);
        const auto to = [&] (float cx, float cy, float x, float y) { p.quadraticTo (at.x + cx, at.y + cy, at.x + x, at.y + y); };
        if (mode == 0)      { p.lineTo (at.x + 5.0f, at.y - 18.0f); to (10.0f, -3.0f, 32.0f, -1.0f); }
        else if (mode == 1) { p.lineTo (at.x + 11.0f, at.y - 17.0f); to (17.0f, -4.0f, 32.0f, -2.0f); }
        else                { to (9.0f, -21.0f, 17.0f, -11.0f); to (22.0f, -3.0f, 32.0f, -2.0f); }
        return p;
    }

    //==============================================================================
    /** Delta, the stereo link, and how many bands. */
    struct TopRow final : Component
    {
        explicit TopRow (PunchEditor& e) : bands (*e.processor.apvts.getParameter ("bands"), { "1", "2", "3" })
        {
            auto& s = e.processor.apvts;
            delta.follow (s, "delta");
            delta.setTip (String::fromUTF8 ("Delta : n'écoute que ce que Punch ajoute ou retire au son. Le plus simple pour régler l'attaque et le sustain à l'oreille."));
            link.follow (s, "linked");
            link.setTip (String::fromUTF8 ("Link : les deux canaux sont façonnés ensemble, l'image stéréo ne bouge pas. Éteint, chaque canal suit ses propres attaques."));
            bands.setTip (String::fromUTF8 ("Le nombre de bandes : 1 pour tout le son, 2 ou 3 pour façonner le grave, le médium et l'aigu chacun à leur façon."));

            delta.setBounds (0, 0, 70, 30);
            link.setBounds (78, 0, 66, 30);
            bands.setBounds (772, 0, 112, 30);
            for (Component* c : std::initializer_list<Component*> { &delta, &link, &bands })
                addAndMakeVisible (c);
        }

        void paint (Graphics& g) override { sobre::write (g, "Bands", 760.0f, 19.5f, sobre::text (12.5f), sobre::dim, Justification::right); }

        Toggle delta { "Delta" }, link { "Link" };
        Choice bands;
    };

    //==============================================================================
    /** The bands side by side along the spectrum, their crossovers to drag, power and solo on each. */
    struct BandStrip final : Component, SettableTooltipClient
    {
        static constexpr float kTop = 6.0f, kHeight = 54.0f;

        explicit BandStrip (PunchEditor& e) : ed (e)
        {
            setTooltip (String::fromUTF8 ("Cliquez une bande pour afficher ses réglages ; glissez les poignées pour déplacer les fréquences de coupure (double-clic : valeur d'origine). ⏻ coupe le traitement de la bande, S l'écoute seule."));
        }

        enum Part { none, handle, power, solo, body };
        struct Hit
        {
            Part part = none; int index = 0;
            bool operator== (const Hit& o) const { return part == o.part && index == o.index; }
        };

        float handleX (int k) const { return xOf (edges (ed.processor.apvts)[(size_t) k + 1], (float) getWidth()); }

        /** The two round buttons: side by side, one over the other when the band is too narrow. */
        static std::pair<Point<float>, Point<float>> buttonsAt (float x0, float x1)
        {
            const auto mid = kTop + kHeight * 0.5f;
            if (x1 - x0 < 64.0f)
                return { { (x0 + x1) * 0.5f, mid - 12.5f }, { (x0 + x1) * 0.5f, mid + 12.5f } };
            const auto right = jmin (x1 - 24.0f, x1 - (x1 - x0 - 28.0f) * 0.5f + 14.0f);
            return x1 - x0 < 130.0f ? std::pair (Point<float> (right - 28.0f, mid), Point<float> (right, mid))
                                    : std::pair (Point<float> (x1 - 54.0f, mid), Point<float> (x1 - 26.0f, mid));
        }

        Hit hitAt (Point<float> p) const
        {
            auto& s = ed.processor.apvts;
            const auto n = bandCount (s);
            const auto e = edges (s);
            const float W = (float) getWidth();

            for (int k = 0; k < n - 1; ++k)
                if (std::abs (p.x - handleX (k)) < 7.0f)
                    return { handle, k };

            for (int b = 0; b < n; ++b)
            {
                const float x0 = xOf (e[(size_t) b], W), x1 = xOf (e[(size_t) b + 1], W);
                const auto [pw, so] = buttonsAt (x0, x1);
                if (pw.getDistanceFrom (p) < 12.0f) return { power, b };
                if (so.getDistanceFrom (p) < 12.0f) return { solo, b };
                if (p.x >= x0 && p.x < x1) return { body, b };
            }
            return {};
        }

        void paint (Graphics& g) override
        {
            auto& s = ed.processor.apvts;
            const auto n = bandCount (s);
            const auto e = edges (s);
            const float W = (float) getWidth();

            for (int b = 0; b < n; ++b)
            {
                const float x0 = xOf (e[(size_t) b], W), x1 = xOf (e[(size_t) b + 1], W);
                const bool chosen = b == ed.selected(), active = isOn (s, PunchProcessor::bandId (b, "on")), alone = isOn (s, PunchProcessor::bandId (b, "solo"));
                const Rectangle<float> r (x0 + (b > 0 ? 2.0f : 0.0f), kTop, x1 - x0 - (b > 0 ? 2.0f : 0.0f) - (b < n - 1 ? 2.0f : 0.0f), kHeight);

                sobre::box (g, r, hovered == Hit { body, b });
                if (chosen)
                {
                    g.setColour (sobre::accent().withAlpha (0.17f));
                    g.fillRoundedRectangle (r, 8.0f);
                    g.setColour (sobre::accent());
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
                }

                const auto [pw, so] = buttonsAt (x0, x1);
                const auto R = x1 - x0 < 64.0f ? 10.0f : 11.5f;
                facade::power (g, pw, R, chosen ? sobre::accent() : sobre::ink, active, hovered == Hit { power, b });
                facade::solo (g, so, R, alone, hovered == Hit { solo, b });

                const auto room = pw.x - R - (r.getX() + 16.0f);
                const auto name = bandName (b, n), range = rangeText (e[(size_t) b], e[(size_t) b + 1]);
                const auto small = sobre::mono (11.0f), large = sobre::text (14.0f);
                const auto ink = (chosen ? Colours::white : sobre::ink).withMultipliedAlpha (active ? 1.0f : 0.5f);
                if (room >= GlyphArrangement::getStringWidth (small, range) + 6.0f)
                {
                    sobre::write (g, name, r.getX() + 16.0f, kTop + 24.0f, large, ink, Justification::left);
                    sobre::write (g, range, r.getX() + 16.0f, kTop + 42.0f, small, sobre::dim, Justification::left);
                }
                else if (room >= GlyphArrangement::getStringWidth (large, name) + 4.0f)
                    sobre::write (g, name, r.getX() + 16.0f, kTop + 32.0f, large, ink, Justification::left);
            }

            for (int k = 0; k < n - 1; ++k)
            {
                const float x = handleX (k);
                const bool hot = k == dragging || hovered == Hit { handle, k };
                const auto grip = Rectangle<float> (8.0f, 30.0f).withCentre ({ x, kTop + kHeight * 0.5f });
                g.setColour (hot ? Colours::white : Colour (0xffd8d0d2));
                g.fillRoundedRectangle (hot ? grip.expanded (0.0f, 3.0f) : grip, 4.0f);
                g.setColour (Colour (0xff5a5357));
                for (auto dx : { -1.5f, 1.5f })
                    g.fillRect (Rectangle<float> (1.0f, 8.0f).withCentre ({ x + dx, grip.getCentreY() }));

                if (hot)
                {
                    const auto t = hzText (edges (s)[(size_t) k + 1]);
                    const auto f = sobre::mono (12.0f);
                    const auto w = GlyphArrangement::getStringWidth (f, t) + 18.0f;
                    auto pill = Rectangle<float> (w, 22.0f).withCentre ({ x, 11.0f });
                    pill.setX (jlimit (0.0f, W - w, pill.getX()));
                    g.setColour (Colour (0xff1b181b));
                    g.fillRoundedRectangle (pill, 6.0f);
                    g.setColour (Colour (0xff5a5357));
                    g.drawRoundedRectangle (pill.reduced (0.5f), 6.0f, 1.0f);
                    g.setColour (sobre::ink);
                    g.setFont (f);
                    g.drawText (t, pill, Justification::centred, false);
                }
            }
        }

        void mouseMove (const MouseEvent& e) override
        {
            const auto h = hitAt (e.position);
            if (! (h == hovered)) { hovered = h; repaint(); }
            setMouseCursor (h.part == handle ? MouseCursor::LeftRightResizeCursor : MouseCursor::PointingHandCursor);
        }

        void mouseExit (const MouseEvent&) override { hovered = {}; repaint(); }

        RangedAudioParameter* crossover (int k) const { return ed.processor.apvts.getParameter (k == 0 ? "xover1" : "xover2"); }

        void mouseDown (const MouseEvent& e) override
        {
            auto& s = ed.processor.apvts;
            const auto h = hitAt (e.position);

            if (h.part == handle)
            {
                dragging = h.index;
                crossover (dragging)->beginChangeGesture();
            }
            else if (h.part == power) flip (s, PunchProcessor::bandId (h.index, "on"));
            else if (h.part == solo)  flip (s, PunchProcessor::bandId (h.index, "solo"));
            else if (h.part == body)  ed.select (h.index);
        }

        void mouseDrag (const MouseEvent& e) override
        {
            if (dragging < 0)
                return;

            auto& s = ed.processor.apvts;
            auto hz = hzOf (e.position.x, (float) getWidth());

            if (dragging == 0)
                hz = jlimit (40.0f, bandCount (s) == 3 ? jmin (4000.0f, value (s, "xover2") / 1.25f) : 4000.0f, hz);
            else
                hz = jlimit (jmax (400.0f, value (s, "xover1") * 1.25f), 16000.0f, hz);

            auto* p = crossover (dragging);
            p->setValueNotifyingHost (p->convertTo0to1 (hz));
            repaint();
        }

        void mouseUp (const MouseEvent&) override
        {
            if (dragging >= 0)
                crossover (dragging)->endChangeGesture();
            dragging = -1;
            repaint();
        }

        void mouseDoubleClick (const MouseEvent& e) override
        {
            if (const auto h = hitAt (e.position); h.part == handle)
            {
                auto* p = crossover (h.index);
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
        }

        PunchEditor& ed;
        int dragging = -1;
        Hit hovered;
    };

    //==============================================================================
    /** What the selected band does to the sound: the gain it applies, scrolling, and its level in a zone of its own. */
    struct Graph final : Component
    {
        explicit Graph (PunchEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); }

        static constexpr float kX = 46.0f, kWidth = 846.0f;                 // the plots, in this component
        static constexpr float kGainY = 12.0f, kGainHeight = 150.0f, kLevelY = 194.0f, kLevelHeight = 64.0f;

        static float gainY (float db)
        {
            // The ear's usual range at its ease; a deep cut keeps a place below.
            static const float marks[][2] = { { 12, 0.0f }, { 6, 0.22f }, { 0, 0.44f }, { -6, 0.66f }, { -12, 0.82f }, { -24, 1.0f } };
            float t = db >= 12.0f ? 0.0f : 1.0f;
            for (int i = 1; i < 6 && db < 12.0f; ++i)
                if (db >= marks[i][0])
                {
                    t = marks[i - 1][1] + (marks[i][1] - marks[i - 1][1]) * (marks[i - 1][0] - db) / (marks[i - 1][0] - marks[i][0]);
                    break;
                }
            return kGainY + t * kGainHeight;
        }

        static float levelY (float db) { return kLevelY + kLevelHeight * jlimit (0.0f, 1.0f, -db / 60.0f); }

        void paint (Graphics& g) override
        {
            const auto small = sobre::mono (11.0f), words = sobre::text (12.5f);
            const auto line = [&] (float y, const String& name, Colour c)
            {
                sobre::hline (g, kX, kX + kWidth, y, c);
                sobre::write (g, name, kX - 10.0f, y + 4.0f, small, sobre::dim, Justification::right);
            };

            for (float db : { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -24.0f })
                line (gainY (db), dbText (db, 0), db == 0.0f ? sobre::axis : sobre::grid);
            for (float db : { 0.0f, -30.0f, -60.0f })
                line (levelY (db), dbText (db, 0), Colour (0xff211e21));

            auto& shaper = ed.processor.shaper;
            const int written = shaper.written.load (std::memory_order_acquire);
            const int count = jmin (written, punch::kHistory - 1, (int) kWidth);
            const int band = ed.selected();
            const auto right = kX + kWidth;
            const auto accent = sobre::accent();
            float strongest = 0.0f;

            if (count >= 2)
            {
                const auto& history = shaper.history[(size_t) band];
                auto at = [&] (int i) -> const punch::Shaper::Point& { return history[(size_t) ((written - 1 - i) % punch::kHistory)]; };

                Path level, floor, gain, area;
                const auto zero = gainY (0.0f);
                for (int i = 0; i < count; ++i)
                {
                    const auto x = right - (float) i;
                    const auto ly = levelY (20.0f * std::log10 (jmax (at (i).level.load (std::memory_order_relaxed), 1.0e-6f)));
                    const auto db = at (i).gainDb.load (std::memory_order_relaxed);
                    const auto gy = gainY (db);
                    if (i < 200 && std::abs (db) > std::abs (strongest)) strongest = db;   // the last half second
                    if (i == 0) { level.startNewSubPath (x, ly); gain.startNewSubPath (x, gy); }
                    else        { level.lineTo (x, ly); gain.lineTo (x, gy); }
                }
                const auto end = right - (float) (count - 1);
                floor = level;
                floor.lineTo (end, kLevelY + kLevelHeight); floor.lineTo (right, kLevelY + kLevelHeight); floor.closeSubPath();
                area = gain;
                area.lineTo (end, zero); area.lineTo (right, zero); area.closeSubPath();

                g.setGradientFill (ColourGradient (Colour (0xffd9d2d4).withAlpha (0.22f), 0.0f, kLevelY, Colour (0xffd9d2d4).withAlpha (0.02f), 0.0f, kLevelY + kLevelHeight, false));
                g.fillPath (floor);
                g.setColour (sobre::dim);
                g.strokePath (level, PathStrokeType (1.2f, PathStrokeType::curved));

                ColourGradient fill (accent.withAlpha (0.5f), 0.0f, gainY (12.0f), accent.withAlpha (0.5f), 0.0f, gainY (-24.0f), false);
                fill.addColour (0.44, accent.withAlpha (0.1f));
                g.setGradientFill (fill);
                g.fillPath (area);
                g.setColour (accent);
                g.strokePath (gain, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
            }

            const auto n = bandCount (ed.processor.apvts);
            const auto name = "Gain applied" + (n > 1 ? " to " + bandName (band, n) : String());
            sobre::write (g, name, kX + 10.0f, kGainY + 18.0f, words, sobre::dim, Justification::left);
            sobre::write (g, dbText (strongest) + " dB", right - 10.0f, kGainY + 18.0f, sobre::mono (15.0f), std::abs (strongest) < 0.05f ? sobre::dim : sobre::ink, Justification::right);
            sobre::write (g, "Level", kX + 10.0f, kLevelY + 16.0f, words, sobre::dim, Justification::left);
        }

        PunchEditor& ed;
    };

    //==============================================================================
    /** The selected band's attack, sustain and how it reacts. */
    struct Foot final : Component
    {
        explicit Foot (PunchEditor& e) : ed (e)
        {
            attack.setTip (String::fromUTF8 ("Attack : monte (+) ou adoucit (−) le début de chaque coup. Vers le haut, la caisse claque et le kick tape ; vers le bas, les attaques s'arrondissent."));
            sustain.setTip (String::fromUTF8 ("Sustain : allonge (+) ou raccourcit (−) ce qui suit chaque coup. Vers le bas, la pièce et la résonance disparaissent ; vers le haut, le son s'épaissit."));

            const char* names[] = { "Sharp", "Medium", "Smooth" };
            const char* tips[] = { "Sharp : ne prend que l'instant du coup, très court et très net.",
                                   "Medium : le début du coup, avec un peu de corps.",
                                   "Smooth : un façonnage plus large et plus doux, qui laisse respirer l'attaque." };

            for (int i = 0; i < 3; ++i)
            {
                modes[i].draw = [this, i, name = String (names[i])] (Graphics& g, Rectangle<float> r, bool over)
                {
                    const bool lit = roundToInt (value (ed.processor.apvts, PunchProcessor::bandId (band, "mode"))) == i;
                    if (lit) sobre::litBox (g, r); else sobre::box (g, r, over);
                    const auto ink = lit ? Colours::white : over ? sobre::ink : sobre::dim;
                    g.setColour (ink);
                    g.strokePath (modeIcon (i, { r.getX() + 22.0f, r.getY() + 30.0f }), PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
                    sobre::write (g, name, r.getCentreX(), r.getY() + 53.0f, sobre::text (12.0f), ink);
                };
                modes[i].onClick = [this, i] { set (ed.processor.apvts, PunchProcessor::bandId (band, "mode"), (float) i); };
                modes[i].setTip (String::fromUTF8 (tips[i]));
                modes[i].setBounds (644 + i * 80, 550 - kFoot.getY(), 76, 64);
                addAndMakeVisible (modes[i]);
            }

            addAndMakeVisible (attack);
            addAndMakeVisible (sustain);
        }

        void bind (int b)
        {
            if (b == band)
                return;
            band = b;
            attack.follow (ed.processor.apvts, PunchProcessor::bandId (b, "attack"));
            sustain.follow (ed.processor.apvts, PunchProcessor::bandId (b, "sustain"));
            const auto y = 592.0f - (float) kFoot.getY();
            attack.place (312.0f - kLeft, y, 52.0f, 17.0f);
            sustain.place (520.0f - kLeft, y, 52.0f, 17.0f);
        }

        void paint (Graphics& g) override
        {
            auto& s = ed.processor.apvts;
            const auto n = bandCount (s);
            const auto e = edges (s);
            const auto y = (float) -kFoot.getY();
            sobre::write (g, bandName (band, n), 16.0f, 592.0f + y, sobre::text (22.0f), sobre::ink, Justification::left);
            sobre::write (g, isOn (s, PunchProcessor::bandId (band, "on")) ? rangeText (e[(size_t) band], e[(size_t) band + 1]) : String ("Band off"), 16.0f, 613.0f + y, sobre::mono (12.0f), sobre::dim, Justification::left);
            sobre::write (g, "Shape", 644.0f, 536.0f + y, sobre::text (13.0f), sobre::ink, Justification::left);
        }

        PunchEditor& ed;
        int band = -1;
        Dial attack { "Attack" }, sustain { "Sustain" };
        Pad modes[3];
    };

    //==============================================================================
    /** Input and output faders with their meters, then the stereo tools and the blend. */
    struct Side final : Component
    {
        static constexpr float kMeterY = 74.0f, kMeterHeight = 246.0f;   // in this component

        explicit Side (PunchEditor& e) : ed (e)
        {
            auto& s = ed.processor.apvts;
            const auto show = [&] (auto& c, const char* id, const char* tip)
            {
                c.follow (s, id);
                c.setTip (String::fromUTF8 (tip));
                addAndMakeVisible (c);
            };

            show (input, "ingain", "Input : le niveau qui entre dans Punch, de −24 à +12 dB.");
            show (inputValue, "ingain", "Input : le niveau qui entre dans Punch, de −24 à +12 dB. À tirer vers le haut ou le bas.");
            show (output, "outgain", "Output : le niveau qui en sort, de −24 à +12 dB.");
            show (outputValue, "outgain", "Output : le niveau qui en sort, de −24 à +12 dB. À tirer vers le haut ou le bas.");
            show (pan, "pan", "Pan : la balance gauche / droite. Glissez vers le haut ou le bas ; double-clic : au centre.");
            show (width, "width", "Width : l'image stéréo, de −100 (mono) à +100 (deux fois plus large).");
            show (mix, "mix", "Mix : le son façonné mêlé au son d'origine, de 0 à 100 %.");
            show (mono, "mono", "Mono : additionne la gauche et la droite.");
            show (phase, "phase", "Phase : inverse la polarité du signal.");
            show (swap, "swap", "Swap : échange la gauche et la droite.");

            const auto put = [this] (Component& c, int x, int y, int w, int h) { c.setBounds (x - kSide.getX(), y - kSide.getY(), w, h); };
            put (inputValue, 960, 392, 72, 30);
            put (outputValue, 1072, 392, 72, 30);
            put (mono, 960, 456, 58, 30);
            put (phase, 1023, 456, 58, 30);
            put (swap, 1086, 456, 58, 30);
            put (pan, 1060, 501, 84, 30);
            put (width, 1060, 539, 84, 30);
            put (mix, 950, 628, 200, 28);
        }

        /** Where a level sits, from 0 to 1: the top twelve decibels take two thirds of the height. */
        static float place (float db)
        {
            static const float marks[][2] = { { 0, 0.0f }, { -6, 0.163f }, { -12, 0.333f }, { -24, 0.61f }, { -48, 0.919f }, { -60, 1.0f } };
            if (db >= 0.0f) return 1.0f;
            for (int i = 1; i < 6; ++i)
                if (db >= marks[i][0])
                    return 1.0f - (marks[i - 1][1] + (marks[i][1] - marks[i - 1][1]) * (marks[i - 1][0] - db) / (marks[i - 1][0] - marks[i][0]));
            return 0.0f;
        }

        Rectangle<int> meterArea() const { return { 10, 38, 196, 288 }; }

        void placeFaders()
        {
            input.place (978.0f - (float) kSide.getX(), kMeterY, kMeterHeight);
            output.place (1126.0f - (float) kSide.getX(), kMeterY, kMeterHeight);
        }

        void paint (Graphics& g) override
        {
            const auto x = (float) -kSide.getX(), y = (float) -kSide.getY();
            const auto name = sobre::text (13.5f), small = sobre::mono (12.0f), label = sobre::text (12.5f);

            const float centre[] = { 996.0f, 1108.0f }, bars[] = { 1000.0f, 1013.0f, 1081.0f, 1094.0f };
            for (int k = 0; k < 2; ++k)
            {
                const auto peak = jmax (ed.held[2 * k], ed.held[2 * k + 1]);
                sobre::write (g, k == 0 ? "In" : "Out", centre[k] + x, 84.0f + y, name, sobre::ink);
                sobre::write (g, dbText (peak), centre[k] + x, 110.0f + y, small, peak > -0.1f && peak < 90.0f ? sobre::accent().brighter (0.3f) : sobre::dim);
            }

            for (int k = 0; k < 4; ++k)
                facade::meter (g, { bars[k] + x, kMeterY, 10.0f, kMeterHeight }, place (ed.level[k]), ed.held[k] > -59.0f ? place (ed.held[k]) : 0.0f,
                               onirique::look::tint (0xff8c1b2c), ed.held[k] > -0.1f ? sobre::accent().brighter (0.3f) : sobre::ink);

            for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
                sobre::write (g, dbText (db, 0), 1052.0f + x, kMeterY + (1.0f - place (db)) * kMeterHeight + 4.0f, sobre::mono (11.0f), sobre::dim);

            sobre::hline (g, 960.0f + x, 1144.0f + x, 440.0f + y);
            sobre::hline (g, 960.0f + x, 1144.0f + x, 586.0f + y);
            sobre::write (g, "Pan", 960.0f + x, 520.5f + y, label, sobre::dim, Justification::left);
            sobre::write (g, "Width", 960.0f + x, 558.5f + y, label, sobre::dim, Justification::left);
            sobre::write (g, "Mix", 960.0f + x, 618.0f + y, name, sobre::ink, Justification::left);
            sobre::write (g, mix.getTextFromValue (mix.getValue()), 1144.0f + x, 618.0f + y, sobre::mono (15.0f), sobre::ink, Justification::right);
        }

        PunchEditor& ed;
        Fader input, output;
        Field inputValue, outputValue, pan, width;
        Amount mix;
        Toggle mono { "Mono" }, phase { "Phase" }, swap { "Swap" };
    };

    Image sigil()
    {
        return ImageCache::getFromMemory (BinaryData::sigil_png, BinaryData::sigil_pngSize);
    }
}

//==============================================================================
PunchEditor::PunchEditor (PunchProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      bar (p.presets, p.apvts, "PUNCH", sigil(), kUnits, kUnits)
{
    setLookAndFeel (&look);

    front.onPaint = [] (Graphics& g)
    {
        sobre::vline (g, kSideX, (float) kBarHeight, (float) kTotalHeight);
        sobre::hline (g, kLeft, kRight, kFootY);
    };

    top = std::make_unique<TopRow> (*this);
    strip = std::make_unique<BandStrip> (*this);
    graph = std::make_unique<Graph> (*this);
    foot = std::make_unique<Foot> (*this);
    side = std::make_unique<Side> (*this);
    top->setBounds (24, 70, 884, 30);
    strip->setBounds (kStrip);
    graph->setBounds (kGraph);
    foot->setBounds (kFoot);
    side->setBounds (kSide);

    for (auto* c : { top.get(), strip.get(), graph.get(), foot.get(), side.get() })
        front.addAndMakeVisible (c);

    addAndMakeVisible (front);
    static_cast<Side*> (side.get())->placeFaders();
    addAndMakeVisible (bar);
    bar.onThemeChanged = [this] { themeSeen = -1; };
    jassert (nuit::Bar::heightFor (kUnits) == kBarHeight);

    licenseOverlay = std::make_unique<license::Overlay> ("PUNCH", processor.license);
    addAndMakeVisible (*licenseOverlay);
    bar.setLicenceAction ([this] { licenseOverlay->openPage(); });

    constexpr int defaultWidth = kUnits, minWidth = defaultWidth * 7 / 10, maxWidth = defaultWidth * 2;
    setResizable (true, true);
    setResizeLimits (minWidth, minWidth * kTotalHeight / kUnits, maxWidth, maxWidth * kTotalHeight / kUnits);
    getConstrainer()->setFixedAspectRatio ((double) kUnits / (double) kTotalHeight);

    const auto opening = window::openingSize ({}, "ONIRIQUE PUNCH", { defaultWidth, defaultWidth * kTotalHeight / kUnits },
                                              { minWidth, minWidth * kTotalHeight / kUnits }, { maxWidth, maxWidth * kTotalHeight / kUnits });
    const auto width = jmin (opening.x, opening.y * kUnits / kTotalHeight);
    setSize (width, width * kTotalHeight / kUnits);

    timerCallback();
    startTimerHz (60);
}

PunchEditor::~PunchEditor()
{
    window::rememberOnThisComputer ("ONIRIQUE PUNCH", getWidth(), getHeight());
    setLookAndFeel (nullptr);
}

int PunchEditor::selected() const
{
    return jlimit (0, bandCount (processor.apvts) - 1, (int) processor.apvts.state.getProperty ("selected", 1));
}

void PunchEditor::select (int band)
{
    processor.apvts.state.setProperty ("selected", band, nullptr);
}

void PunchEditor::resized()
{
    const auto scale = (float) getWidth() / (float) kUnits;

    front.setBounds (0, 0, kUnits, kTotalHeight);
    front.setTransform (AffineTransform::scale (scale));

    bar.setPillWidth (licenseOverlay != nullptr ? licenseOverlay->pillWidth() : 0);
    bar.place (scale, getLocalBounds());

    if (licenseOverlay != nullptr)
        licenseOverlay->fit (getLocalBounds(), scale, bar.getPillArea(), Justification::centredRight);
}

void PunchEditor::paint (Graphics& g)
{
    sobre::backdrop (g, getLocalBounds().toFloat());
}

void PunchEditor::timerCallback()
{
    if (onirique::look::changedSince (themeSeen))
    {
        look.applyColours();
        sendLookAndFeelChange();
        facade::repaintAll (*this);
    }

    // The meters: up at once, down at about 40 dB a second; the peak held for a second and a half.
    const bool monoBus = processor.getTotalNumOutputChannels() < 2;
    for (int k = 0; k < 4; ++k)
    {
        const auto source = monoBus ? (k & 2) : k;
        const auto db = 20.0f * std::log10 (jmax (processor.shaper.takePeak (source >= 2, source & 1), 1.0e-6f));
        level[k] = db > level[k] ? db : jmax (-100.0f, level[k] - 0.7f);

        if (db >= held[k]) { held[k] = db; heldFor[k] = 90; }
        else if (--heldFor[k] < 0) held[k] = jmax (-100.0f, held[k] - 0.4f);
    }

    if (monoBus) { level[1] = level[0]; level[3] = level[2]; held[1] = held[0]; held[3] = held[2]; }

    side->repaint (static_cast<Side*> (side.get())->meterArea());
    graph->repaint();

    // Anything set from elsewhere (the host, a preset, the other controls) is drawn again.
    std::vector<float> values;
    for (auto* parameter : processor.getParameters())
        values.push_back (parameter->getValue());

    if (values != seenValues || selected() != seenSelected)
    {
        seenValues = std::move (values);
        seenSelected = selected();
        static_cast<Foot*> (foot.get())->bind (seenSelected);
        facade::repaintAll (*foot);
        strip->repaint();
        side->repaint();
    }
}

} // namespace onirique
