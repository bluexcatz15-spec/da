#include "PluginEditor.h"

// ===========================================================================
//  LookAndFeel
// ===========================================================================
CinderLNF::CinderLNF()
{
    setColour (ComboBox::textColourId, Pal::bone);
    setColour (PopupMenu::backgroundColourId, Pal::sandDark);
    setColour (PopupMenu::textColourId, Pal::bone);
    setColour (PopupMenu::headerTextColourId, Pal::brass);
    setColour (PopupMenu::highlightedBackgroundColourId, Pal::verdiDark);
    setColour (PopupMenu::highlightedTextColourId, Pal::bone);
    setColour (Label::textColourId, Pal::bone);
    setColour (TextButton::textColourOffId, Pal::bone);
    setColour (TextButton::textColourOnId, Pal::bone);
    setColour (AlertWindow::backgroundColourId, Pal::iron);
    setColour (AlertWindow::textColourId, Pal::bone);
}

void CinderLNF::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.f);
    const float d = jmin (b.getWidth(), b.getHeight()), r = d * 0.5f;
    const auto c = b.getCentre();
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const float ang = a0 + pos * (a1 - a0), mid = a0 + 0.5f * (a1 - a0);

    Path track; track.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.f, a0, a1, true);
    g.setColour (Pal::ink); g.strokePath (track, PathStrokeType (3.2f, PathStrokeType::curved, PathStrokeType::rounded));

    Path val; const float from = bipolar ? mid : a0;
    val.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.f, jmin (from, ang), jmax (from, ang), true);
    g.setColour (Pal::brassDim.interpolatedWith (Pal::ember, pos).withMultipliedBrightness (s.isEnabled() ? 1.f : 0.5f));
    g.strokePath (val, PathStrokeType (3.2f, PathStrokeType::curved, PathStrokeType::rounded));

    const float br = r - 7.f;
    g.setGradientFill (ColourGradient (Pal::ironHi.brighter (0.15f), c.x - br * 0.5f, c.y - br * 0.7f, Pal::ironLo, c.x + br * 0.6f, c.y + br, true));
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (Pal::ink); g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 1.2f);
    // knurled rim
    g.setColour (Pal::ink.withAlpha (0.55f));
    for (int i = 0; i < 30; ++i)
    {
        const float t = MathConstants<float>::twoPi * i / 30.f, sn = std::sin (t), cs = -std::cos (t);
        g.drawLine (c.x + sn * (br - 3.f), c.y + cs * (br - 3.f), c.x + sn * br, c.y + cs * br, 1.f);
    }
    // brass pointer
    const float sn = std::sin (ang), cs = -std::cos (ang);
    g.setColour (Pal::brass);
    g.drawLine (c.x + sn * br * 0.25f, c.y + cs * br * 0.25f, c.x + sn * (br - 4.f), c.y + cs * (br - 4.f), 2.4f);
}

void CinderLNF::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.f);
    const bool on = b.getToggleState(), hot = (bool) b.getProperties().getWithDefault ("hot", false);
    Colour base = hot ? Pal::ember.darker (0.35f) : on ? Pal::verdiDark : Pal::iron;
    if (down) base = base.darker (0.25f); else if (over) base = base.brighter (0.12f);
    g.setGradientFill (ColourGradient (base.brighter (0.12f), r.getX(), r.getY(), base.darker (0.22f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.f);
    g.setColour (hot ? Pal::molten.withAlpha (0.8f) : on ? Pal::verdi : Pal::ironHi);
    g.drawRoundedRectangle (r, 3.f, 1.f);
    g.setColour (Colours::white.withAlpha (0.06f)); g.drawLine (r.getX() + 3, r.getY() + 1.5f, r.getRight() - 3, r.getY() + 1.5f);
}

void CinderLNF::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (foundryFont (b.getHeight() > 34 ? 16.f : 14.f, true));
    g.setColour (b.isEnabled() ? Pal::bone : Pal::dim);
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred);
}

void CinderLNF::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto lamp = Rectangle<float> (r.getX() + 1, r.getCentreY() - 7.f, 14.f, 14.f);
    const bool on = b.getToggleState();
    if (on) { g.setColour (Pal::ember.withAlpha (0.28f)); g.fillEllipse (lamp.expanded (4.f)); }
    g.setGradientFill (on ? ColourGradient (Pal::molten, lamp.getCentreX(), lamp.getY(), Pal::ember.darker (0.3f), lamp.getCentreX(), lamp.getBottom(), false)
                          : ColourGradient (Pal::ink, lamp.getX(), lamp.getY(), Pal::sandDark, lamp.getX(), lamp.getBottom(), false));
    g.fillEllipse (lamp);
    g.setColour (over ? Pal::brass : Pal::ironHi); g.drawEllipse (lamp, 1.2f);
    g.setColour (on ? Pal::bone : Pal::dim); g.setFont (foundryFont (13.f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (22.f), Justification::centredLeft);
}

void CinderLNF::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Pal::ink); g.fillRoundedRectangle (r, 3.f);
    g.setColour (box.hasKeyboardFocus (true) ? Pal::brass : Pal::ironHi); g.drawRoundedRectangle (r, 3.f, 1.f);
    Path p; const float ax = (float) w - 14.f, ay = h * 0.5f;
    p.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (Pal::brass); g.fillPath (p);
}
void CinderLNF::positionComboBoxText (ComboBox& box, Label& l)
{ l.setBounds (7, 1, box.getWidth() - 26, box.getHeight() - 2); l.setFont (getComboBoxFont (box)); }

void CinderLNF::drawBubble (Graphics& g, BubbleComponent&, const Point<float>&, const Rectangle<float>& body)
{
    g.setColour (Pal::ink); g.fillRoundedRectangle (body.reduced (0.5f), 3.f);
    g.setColour (Pal::brass); g.drawRoundedRectangle (body.reduced (0.5f), 3.f, 1.f);
}

// ===========================================================================
//  Small widgets
// ===========================================================================
Knob::Knob (AudioProcessorValueTreeState& s, const String& id, const String& t, bool bipolar) : title (t)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setScrollWheelEnabled (false);
    slider.setPopupDisplayEnabled (true, false, nullptr);
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);
    att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
}
void Knob::paint (Graphics& g)
{
    g.setColour (Pal::dim); g.setFont (foundryFont (12.f));
    g.drawFittedText (title, getLocalBounds().removeFromBottom (16), Justification::centred, 1);
}

Choice::Choice (AudioProcessorValueTreeState& s, const String& id)
{
    if (auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id))) addItemList (p->choices, 1);
    att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, *this);
}
Switch::Switch (AudioProcessorValueTreeState& s, const String& id, const String& t)
{
    setButtonText (t);
    att = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (s, id, *this);
}

WavePicker::WavePicker (AudioProcessorValueTreeState& s, const String& id, bool lfo)
    : param (*s.getParameter (id)), att (param, [this] (float v) { idx = (int) std::lround (v); repaint(); }), isLfo (lfo)
{ att.sendInitialUpdate(); }

void WavePicker::paint (Graphics& g)
{
    const int n = 5; const float cw = (float) getWidth() / n;
    for (int i = 0; i < n; ++i)
    {
        auto c = Rectangle<float> (i * cw, 0, cw, (float) getHeight()).reduced (2.f);
        const bool on = i == idx;
        g.setColour (on ? Pal::verdiDark : Pal::ink); g.fillRoundedRectangle (c, 3.f);
        g.setColour (on ? Pal::verdi : Pal::ironHi); g.drawRoundedRectangle (c, 3.f, 1.f);
        auto gl = c.reduced (7.f, 6.f);
        Path p; const int pts = 28;
        for (int k = 0; k <= pts; ++k)
        {
            const float t = (float) k / pts; float y;
            switch (i) {
                case 0: y = -std::sin (t * MathConstants<float>::twoPi); break;
                case 1: y = t < 0.25f ? t * 4 : t < 0.75f ? 2 - t * 4 : t * 4 - 4; y = -y; break;
                case 2: y = -(2 * t - 1); break;
                case 3: y = t < 0.5f ? -1.f : 1.f; break;
                default: { static const float st[] { 0.2f, -0.7f, 0.5f, -0.2f, 0.8f, -0.5f, 0.1f }; y = -st[jmin (6, (int) (t * 7))]; } }
            const float px = gl.getX() + t * gl.getWidth(), py = gl.getCentreY() + y * gl.getHeight() * 0.5f;
            if (k == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (on ? Pal::bone : Pal::dim); g.strokePath (p, PathStrokeType (1.5f));
    }
    juce::ignoreUnused (isLfo);
}
void WavePicker::mouseDown (const MouseEvent& e)
{ att.setValueAsCompleteGesture ((float) jlimit (0, 4, (int) (e.x / ((float) getWidth() / 5)))); }

Furnace::Furnace (CinderProcessor& p) : proc (p) { wave.assign (600, 0.f); startTimerHz (30); }

void Furnace::timerCallback()
{
    // snapshot the output history, oldest first
    float s[2048]; const int pos = proc.fftPos.load();
    for (int i = 0; i < 2048; ++i) s[i] = proc.fftRing[(pos + i) & 2047];

    // spectrum: 64 log-spaced bands, 30 Hz to 16 kHz
    float data[4096] {};
    for (int i = 0; i < 2048; ++i) data[i] = s[i];
    window.multiplyWithWindowingTable (data, 2048);
    fft.performFrequencyOnlyForwardTransform (data);
    const double sr = jmax (8000.0, proc.getSampleRate()), binHz = sr / 2048.0;
    for (int b = 0; b < 64; ++b)
    {
        const double f0 = 30.0 * std::pow (16000.0 / 30.0, b / 64.0), f1 = 30.0 * std::pow (16000.0 / 30.0, (b + 1) / 64.0);
        const int k0 = jlimit (1, 1022, (int) std::floor (f0 / binHz)), k1 = jlimit (k0, 1023, (int) std::ceil (f1 / binHz));
        float m = 0; for (int k = k0; k <= k1; ++k) m = jmax (m, data[k]);
        const float db = 20.f * std::log10 (m / 512.f + 1e-6f);
        const float v = jlimit (0.f, 1.f, (db + 66.f + b * 0.10f) / 58.f);   // a little tilt so highs stay visible
        bars[b] = jmax (v, bars[b] * 0.84f);
        peaks[b] = jmax (bars[b], peaks[b] - 0.012f);
    }

    // oscilloscope: lock onto a rising zero crossing so the picture stands still
    int t = 120; for (; t < 1300; ++t) if (s[t] <= 0.f && s[t + 1] > 0.f) break;
    if (t >= 1300) t = 120;
    float pk = 0.f; for (int i = 0; i < 600; ++i) pk = jmax (pk, std::abs (s[t + i]));
    const float want = pk > 0.01f ? jlimit (1.f, 8.f, 0.9f / pk) : 1.f;
    gain += (want - gain) * 0.15f;
    trails.insert (trails.begin(), wave);
    if (trails.size() > 5) trails.pop_back();
    for (int i = 0; i < 600; ++i) wave[(size_t) i] = jlimit (-1.f, 1.f, s[t + i] * gain);
    repaint();
}

void Furnace::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::ink); g.fillRoundedRectangle (b, 4.f);
    auto in = b.reduced (6.f, 6.f);
    g.setColour (Pal::ironLo.brighter (0.15f).withAlpha (0.55f));
    for (int i = 1; i < 8; ++i) g.drawVerticalLine ((int) (in.getX() + in.getWidth() * i / 8.f), in.getY(), in.getBottom());
    for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (in.getY() + in.getHeight() * i / 4.f), in.getX(), in.getRight());

    if (mode != 1)   // spectrum
    {
        const float bw = in.getWidth() / 64.f, H = in.getHeight() * (mode == 0 ? 0.92f : 1.f);
        g.setGradientFill (ColourGradient (Pal::brassDim.darker (0.5f), 0, in.getBottom(), Pal::molten, 0, in.getBottom() - H, false));
        for (int i = 0; i < 64; ++i)
        {
            const float h = bars[i] * H;
            g.setOpacity (mode == 0 ? 0.78f : 1.f);
            g.fillRect (in.getX() + i * bw + 0.5f, in.getBottom() - h, bw - 1.5f, h);
        }
        g.setColour (Pal::bone.withAlpha (0.8f));
        for (int i = 0; i < 64; ++i) g.fillRect (in.getX() + i * bw + 0.5f, in.getBottom() - peaks[i] * H - 2.f, bw - 1.5f, 1.6f);
    }
    if (mode != 2)   // oscilloscope with afterglow
    {
        const float amp = in.getHeight() * (mode == 0 ? 0.28f : 0.45f), cy = in.getCentreY() - (mode == 0 ? in.getHeight() * 0.12f : 0.f);
        auto trace = [&] (const std::vector<float>& w)
        {
            Path p;
            for (size_t i = 0; i < w.size(); ++i)
            {
                const float x = in.getX() + in.getWidth() * (float) i / (float) (w.size() - 1), y = cy - w[i] * amp;
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            return p;
        };
        for (size_t t = trails.size(); t-- > 0;) { g.setColour (Pal::ember.withAlpha (0.05f + 0.045f * (float) (trails.size() - t))); g.strokePath (trace (trails[t]), PathStrokeType (1.6f)); }
        auto cur = trace (wave);
        g.setColour (Pal::ember.withAlpha (0.28f)); g.strokePath (cur, PathStrokeType (5.f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Pal::molten); g.strokePath (cur, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (Pal::dim.withAlpha (0.8f)); g.setFont (foundryFont (11.f));
    g.drawText (mode == 0 ? "wave and spectrum" : mode == 1 ? "wave" : "spectrum", getLocalBounds().reduced (10, 6), Justification::topRight);
    g.setColour (Pal::ironHi.withAlpha (0.6f)); g.drawRoundedRectangle (b.reduced (0.5f), 4.f, 1.f);
}

EnvView::EnvView (AudioProcessorValueTreeState& s, const String& prefix) : state (s), pre (prefix) { timerCallback(); startTimerHz (20); }
void EnvView::timerCallback()
{
    auto g = [&] (const char* c) { return state.getRawParameterValue (pre + c)->load(); };
    const float na = g ("A"), nd = g ("D"), ns = g ("S"), nr = g ("R"), h = na * 3.1f + nd * 7.7f + ns * 13.3f + nr * 5.9f;
    if (std::abs (h - hash) > 1e-6f) { hash = h; a = na; d = nd; su = ns; r = nr; repaint(); }
}
void EnvView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::ink); g.fillRoundedRectangle (b, 3.f);
    auto in = b.reduced (5.f, 4.f);
    const float wa = std::sqrt (a), wd = std::sqrt (d), ws = 0.7f, wr = std::sqrt (r), tot = wa + wd + ws + wr;
    const float x0 = in.getX(), W = in.getWidth(), yb = in.getBottom(), yt = in.getY();
    const float xa = x0 + W * wa / tot, xd = xa + W * wd / tot, xs = xd + W * ws / tot, xr = x0 + W;
    const float ys = yb - su * (yb - yt);
    Path line; line.startNewSubPath (x0, yb); line.lineTo (xa, yt); line.lineTo (xd, ys); line.lineTo (xs, ys); line.lineTo (xr, yb);
    Path fill (line); fill.closeSubPath();
    g.setGradientFill (ColourGradient (Pal::ember.withAlpha (0.45f), 0, yt, Pal::ember.withAlpha (0.02f), 0, yb, false)); g.fillPath (fill);
    g.setColour (Pal::molten); g.strokePath (line, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Pal::ironHi.withAlpha (0.6f)); g.drawRoundedRectangle (b.reduced (0.5f), 3.f, 1.f);
}

void HeatGauge::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::ink); g.fillRoundedRectangle (b, 3.f);
    const int n = 26; const float w = (b.getWidth() - 8.f) / n; const float lit = std::sqrt (jlimit (0.f, 1.f, shown)) * n, ph = std::sqrt (jlimit (0.f, 1.f, hold)) * n;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (n - 1);
        Colour c = t < 0.55f ? Pal::brassDim.interpolatedWith (Pal::ember, t / 0.55f) : t < 0.88f ? Pal::ember.interpolatedWith (Pal::molten, (t - 0.55f) / 0.33f) : Pal::molten.interpolatedWith (Pal::bone, (t - 0.88f) / 0.12f);
        const bool on = i < (int) lit || i == (int) ph;
        auto r = Rectangle<float> (b.getX() + 4.f + i * w, b.getY() + 4.f, w - 2.f, b.getHeight() - 8.f);
        if (on) { g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (r.expanded (1.5f), 2.f); }
        g.setColour (on ? c : Pal::ironLo.withAlpha (0.8f)); g.fillRoundedRectangle (r, 1.5f);
    }
    g.setColour (Pal::ironHi.withAlpha (0.6f)); g.drawRoundedRectangle (b.reduced (0.5f), 3.f, 1.f);
}

void DragChip::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.f);
    g.setColour (Pal::sandDark); g.fillRoundedRectangle (b, 3.f);
    const float dashes[] { 4.f, 3.f };
    Path p; p.addRoundedRectangle (b, 3.f); Path dp;
    PathStrokeType (1.2f).createDashedStroke (dp, p, dashes, 2);
    g.setColour (Pal::brass); g.fillPath (dp);
    for (int i = 0; i < 3; ++i) { g.setColour (Pal::brassDim); g.fillRect (b.getX() + 10, b.getCentreY() - 5 + i * 5.f, 12.f, 2.f); }
    g.setColour (Pal::bone); g.setFont (foundryFont (13.f, true));
    g.drawText (text, b.withTrimmedLeft (30.f), Justification::centredLeft);
}
void DragChip::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    const File f = provider();
    if (f.existsAsFile()) { dragging = true; DragAndDropContainer::performExternalDragDropOfFiles (StringArray (f.getFullPathName()), false, this); dragging = false; }
}

// ===========================================================================
//  Mold view: waveform strip on top, piano roll underneath, shared time axis
// ===========================================================================
void WaveRoll::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::ink); g.fillRoundedRectangle (b, 4.f);
    g.setColour (Pal::ironHi.withAlpha (0.6f)); g.drawRoundedRectangle (b.reduced (0.5f), 4.f, 1.f);
    auto wf = proc.getWave(); const double dur = proc.getRefDuration();
    if (wf == nullptr || dur <= 0)
    {
        g.setColour (Pal::dim); g.setFont (foundryFont (17.f));
        g.drawText ("Drop a wav, mp3, ogg or flac here, or press Load audio.", b, Justification::centred);
        return;
    }
    if (viewLen <= 0 || viewLen > dur) viewLen = dur;
    viewStart = jlimit (0.0, jmax (0.0, dur - viewLen), viewStart);
    auto snap = proc.getMold();

    auto area = b.withTrimmedLeft (36.f).reduced (0.f, 6.f).withTrimmedRight (6.f);
    auto waveArea = area.removeFromTop (52.f); area.removeFromTop (6.f);
    auto tx = [&] (double t) { return area.getX() + (float) ((t - viewStart) / viewLen * area.getWidth()); };

    // waveform
    const int cols = (int) (wf->size() / 2), w = (int) area.getWidth();
    g.setColour (Pal::brass.withAlpha (0.6f));
    for (int px = 0; px < w; ++px)
    {
        const double t0 = viewStart + px / (double) w * viewLen, t1 = viewStart + (px + 1) / (double) w * viewLen;
        const int c0 = jlimit (0, cols - 1, (int) (t0 / dur * cols)), c1 = jlimit (c0, cols - 1, (int) (t1 / dur * cols));
        float mn = 0, mx = 0;
        for (int c = c0; c <= c1; ++c) { mn = jmin (mn, (*wf)[(size_t) c * 2]); mx = jmax (mx, (*wf)[(size_t) c * 2 + 1]); }
        g.drawVerticalLine ((int) area.getX() + px, waveArea.getCentreY() - mx * waveArea.getHeight() * 0.5f, waveArea.getCentreY() - mn * waveArea.getHeight() * 0.5f + 1.f);
    }

    // pitch lanes
    int lo = 48, hi = 77;
    if (snap != nullptr && ! snap->notes.empty())
    {
        lo = 127; hi = 0;
        for (auto& n : snap->notes) { lo = jmin (lo, n.outNote); hi = jmax (hi, n.outNote); }
        lo -= 2; hi += 2;
        while (hi - lo < 20) { --lo; ++hi; }
    }
    lo = jmax (0, lo); hi = jmin (127, hi);
    const float rowH = area.getHeight() / (float) (hi - lo + 1);
    auto yOf = [&] (int n) { return area.getBottom() - (n - lo + 1) * rowH; };
    for (int n = lo; n <= hi; ++n)
    {
        const int pc = n % 12; const bool blk = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        g.setColour (blk ? Pal::sandDark.withAlpha (0.55f) : Pal::iron.withAlpha (0.18f));
        g.fillRect (area.getX(), yOf (n), area.getWidth(), rowH);
        if (pc == 0) { g.setColour (Pal::dim); g.setFont (foundryFont (11.f)); g.drawText (CP::noteName (n), Rectangle<float> (b.getX() + 2, yOf (n), 32.f, rowH), Justification::centredLeft); }
    }

    if (snap != nullptr)
    {
        const double spb = 60.0 / snap->bpm;
        const int k0 = (int) std::floor ((viewStart - snap->offsetSec) / spb), k1 = (int) std::ceil ((viewStart + viewLen - snap->offsetSec) / spb);
        if (k1 - k0 < 600)
            for (int k = jmax (0, k0); k <= k1; ++k)
            {
                const float x = tx (k * spb + snap->offsetSec);
                if (x < area.getX() || x > area.getRight()) continue;
                g.setColour ((k % 4 == 0) ? Pal::ironHi.withAlpha (0.75f) : Pal::ironLo.brighter (0.3f).withAlpha (0.5f));
                g.drawVerticalLine ((int) x, waveArea.getY(), area.getBottom());
            }
        for (auto& n : snap->notes)
        {
            const float x0 = tx (n.startBeat * spb + snap->offsetSec), x1 = tx ((n.startBeat + n.lenBeats) * spb + snap->offsetSec);
            if (x1 < area.getX() || x0 > area.getRight()) continue;
            auto r = Rectangle<float> (jmax (x0, area.getX()), yOf (n.outNote) + 1, jmax (2.f, jmin (x1, area.getRight()) - jmax (x0, area.getX()) - 1.f), rowH - 2.f);
            g.setColour (Pal::brassDim.interpolatedWith (Pal::molten, n.vel / 127.f)); g.fillRoundedRectangle (r, 2.f);
            g.setColour (Pal::ink.withAlpha (0.7f)); g.drawRoundedRectangle (r, 2.f, 0.8f);
        }
        g.setColour (Pal::dim); g.setFont (foundryFont (12.f));
        g.drawText (String ((int) snap->notes.size()) + " notes, tuned " + String (snap->tuning, 1) + " cents from A440",
                    waveArea.removeFromBottom (14.f).withTrimmedRight (4.f), Justification::centredRight);
    }

    if (proc.isPreviewing())
    {
        const float x = tx (proc.getPreviewSec());
        g.setColour (Pal::ember); g.drawVerticalLine ((int) x, waveArea.getY(), area.getBottom());
    }
}
void WaveRoll::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const double dur = proc.getRefDuration(); if (dur <= 0) return;
    if (viewLen <= 0) viewLen = dur;
    const double span = jmax (1.0, getWidth() - 42.0), frac = jlimit (0.0, 1.0, (e.x - 36.0) / span), at = viewStart + frac * viewLen;
    viewLen = jlimit (2.0, dur, viewLen * (w.deltaY > 0 ? 0.8 : 1.25));
    viewStart = jlimit (0.0, jmax (0.0, dur - viewLen), at - frac * viewLen); repaint();
}
void WaveRoll::mouseDrag (const MouseEvent& e)
{
    const double dur = proc.getRefDuration(); if (dur <= 0 || viewLen <= 0) return;
    viewStart = jlimit (0.0, jmax (0.0, dur - viewLen), dragStart - (e.x - dragX) / jmax (1.0, getWidth() - 42.0) * viewLen); repaint();
}

void MatchView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Pal::ink); g.fillRoundedRectangle (b, 4.f);
    g.setColour (Pal::ironHi.withAlpha (0.6f)); g.drawRoundedRectangle (b.reduced (0.5f), 4.f, 1.f);
    auto wf = proc.getWave(); auto mi = proc.getMatch();
    if (wf == nullptr)
    {
        g.setColour (Pal::dim); g.setFont (foundryFont (17.f));
        g.drawFittedText ("Load a sample of an instrument (one clean note works best), then press Match it.\nIt finds the exact pitch, then tries patches until one sounds as close as it can get.",
                          getLocalBounds().reduced (60), Justification::centred, 3);
        return;
    }
    auto area = b.reduced (14.f);
    auto left = area.removeFromLeft (area.getWidth() * 0.64f); area.removeFromLeft (14.f);
    auto wave = left.removeFromTop (118.f); left.removeFromTop (12.f);
    // sample waveform
    g.setColour (Pal::brass.withAlpha (0.65f));
    const int cols = (int) (wf->size() / 2), w = (int) wave.getWidth();
    for (int px = 0; px < w; ++px)
    {
        const int c0 = jlimit (0, cols - 1, px * cols / w), c1 = jlimit (c0, cols - 1, (px + 1) * cols / w);
        float mn = 0, mx = 0; for (int c = c0; c <= c1; ++c) { mn = jmin (mn, (*wf)[(size_t) c * 2]); mx = jmax (mx, (*wf)[(size_t) c * 2 + 1]); }
        g.drawVerticalLine ((int) wave.getX() + px, wave.getCentreY() - mx * wave.getHeight() * 0.5f, wave.getCentreY() - mn * wave.getHeight() * 0.5f + 1.f);
    }
    g.setColour (Pal::dim); g.setFont (foundryFont (12.f)); g.drawText ("your sample", wave.reduced (4.f), Justification::topLeft);
    // search graph
    g.setColour (Pal::sandDark); g.fillRoundedRectangle (left, 3.f);
    g.setColour (Pal::ironLo.brighter (0.2f)); for (int i = 1; i < 4; ++i) g.drawHorizontalLine ((int) (left.getY() + left.getHeight() * i / 4.f), left.getX(), left.getRight());
    const std::vector<float>* h = mi ? (mi->done ? &mi->r.history : &mi->hist) : nullptr;
    if (h != nullptr && h->size() > 1)
    {
        Path p; float lo = 100.f; for (float v : *h) lo = jmin (lo, v); lo = jmax (0.f, lo - 8.f);
        for (size_t i = 0; i < h->size(); ++i)
        { const float x = left.getX() + left.getWidth() * (float) i / (float) (h->size() - 1), y = left.getBottom() - 6.f - (left.getHeight() - 12.f) * ((*h)[i] - lo) / (100.f - lo);
          if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        Path fill (p); fill.lineTo (left.getRight(), left.getBottom()); fill.lineTo (left.getX(), left.getBottom()); fill.closeSubPath();
        g.setGradientFill (ColourGradient (Pal::ember.withAlpha (0.4f), 0, left.getY(), Pal::ember.withAlpha (0.02f), 0, left.getBottom(), false)); g.fillPath (fill);
        g.setColour (Pal::ember.withAlpha (0.3f)); g.strokePath (p, PathStrokeType (5.f)); g.setColour (Pal::molten); g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (Pal::dim); g.drawText ("how close the best patch is, over time", left.reduced (6.f), Justification::topLeft);

    // readouts
    const bool done = mi && mi->done;
    g.setColour (Pal::brass); g.setFont (foundryFont (14.f, true)); g.drawText ("Pitch found", area.removeFromTop (20.f), Justification::centredLeft);
    g.setColour (Pal::bone); g.setFont (foundryFont (52.f, true));
    g.drawText (done ? CP::noteName (mi->r.pitch.note) : String ("--"), area.removeFromTop (58.f), Justification::centredLeft);
    g.setColour (Pal::dim); g.setFont (foundryFont (17.f));
    g.drawText (done ? String (mi->r.pitch.cents >= 0 ? "+" : "") + String (mi->r.pitch.cents, 1) + " cents (" + String (mi->r.pitch.hz, 2) + " Hz)" : String ("measuring..."), area.removeFromTop (26.f), Justification::centredLeft);
    area.removeFromTop (10.f);
    g.setColour (Pal::brass); g.setFont (foundryFont (14.f, true)); g.drawText (done ? "Match" : (mi && mi->running ? "Match so far" : "Match"), area.removeFromTop (20.f), Justification::centredLeft);
    const float score = mi ? (done ? mi->r.score : mi->liveScore) : 0.f;
    g.setColour (score > 85.f ? Pal::molten : Pal::bone); g.setFont (foundryFont (52.f, true));
    g.drawText (mi ? String ((int) (score + 0.5f)) + "%" : String ("--"), area.removeFromTop (58.f), Justification::centredLeft);
    g.setColour (Pal::dim); g.setFont (foundryFont (14.f));
    if (done) g.drawFittedText ("tried " + String (mi->r.tried) + " patches.\n" + mi->r.summary + ".\nFine knobs are back at 0; the pitch correction sits in Forge's Tune knob.", area.toNearestInt(), Justification::topLeft, 7);
}

HostedWindow::HostedWindow (AudioProcessorEditor* ed, const String& name, std::function<void()> cb)
    : DocumentWindow (name, Pal::iron, DocumentWindow::closeButton), closeCb (std::move (cb))
{
    setUsingNativeTitleBar (true); setContentOwned (ed, true); setResizable (false, false);
    centreWithSize (getWidth(), getHeight()); setVisible (true); setAlwaysOnTop (true);
}

// ===========================================================================
//  Editor
// ===========================================================================
static const char* kTabs[] = { "Mold", "Forge" };

CinderEditor::CinderEditor (CinderProcessor& p)
    : AudioProcessorEditor (p), proc (p), keyboard (p.keyboardState, MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    // sand-mould texture: speckle + a few faint scratches
    texture = Image (Image::RGB, 1040, 680, false);
    { Random r (7); Graphics tg (texture); tg.fillAll (Pal::sand);
      for (int i = 0; i < 26000; ++i) { tg.setColour ((r.nextBool() ? Colours::black : Colours::white).withAlpha (r.nextFloat() * 0.05f)); tg.fillRect (r.nextInt (1040), r.nextInt (680), 1 + r.nextInt (2), 1); }
      for (int i = 0; i < 40; ++i) { tg.setColour (Colours::black.withAlpha (0.07f)); const float x = r.nextFloat() * 1040, y = r.nextFloat() * 680;
        tg.drawLine (x, y, x + r.nextFloat() * 90 - 45, y + r.nextFloat() * 6 - 3, 1.f); } }

    // header
    for (auto* b : { &tabMold, &tabForge, &tabMatch }) { b->setClickingTogglesState (true); b->setRadioGroupId (91); addAndMakeVisible (b); }
    tabMold.onClick = [this] { showTab (0); }; tabForge.onClick = [this] { showTab (1); }; tabMatch.onClick = [this] { showTab (2); };
    addAndMakeVisible (presetBtn); addAndMakeVisible (rollBtn);
    presetBtn.onClick = [this]
    {
        PopupMenu m; auto names = CinderProcessor::presetNames();
        m.addSectionHeader ("Foundry");
        for (int i = 0; i < names.size(); ++i)
        { if (i == CinderProcessor::factoryPresetCount()) m.addSectionHeader ("Your casts"); m.addItem (i + 1, names[i]); }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetBtn), [this] (int r) { if (r > 0) { proc.loadPreset (r - 1); showTab (1); } });
    };
    rollBtn.onClick = [this] { proc.randomise(); showTab (1); };
    sourceBox = std::make_unique<Choice> (proc.apvts, "source"); addAndMakeVisible (*sourceBox);

    // ------------------------------------------------------------ Forge page
    pickers.add (new WavePicker (proc.apvts, "o1Wave", false));
    pickers.add (new WavePicker (proc.apvts, "o2Wave", false));
    pickers.add (new WavePicker (proc.apvts, "lfoShape", true));
    for (auto* w : pickers) { forgePage.push_back (w); addAndMakeVisible (w); }
    knob (forgePage, "o1Oct", "Octave"); knob (forgePage, "o1Fine", "Fine", true); knob (forgePage, "o1Lvl", "Level");
    knob (forgePage, "o2Oct", "Octave"); knob (forgePage, "o2Fine", "Fine", true); knob (forgePage, "o2Lvl", "Level");
    knob (forgePage, "subLvl", "Sub"); knob (forgePage, "noiseLvl", "Noise"); knob (forgePage, "fmAmt", "FM"); knob (forgePage, "fold", "Fold"); knob (forgePage, "drive", "Drive");
    knob (forgePage, "uniVoices", "Voices"); knob (forgePage, "uniDetune", "Detune"); knob (forgePage, "uniWidth", "Width"); knob (forgePage, "glide", "Glide"); knob (forgePage, "bendRange", "Bend range");
    toggle (forgePage, "autoSlide", "Auto slide overlapping notes");
    choice (forgePage, "fType");
    knob (forgePage, "cutoff", "Cutoff"); knob (forgePage, "reso", "Resonance"); knob (forgePage, "fEnv", "Env amount", true); knob (forgePage, "keyTrk", "Key track");
    for (auto* c : { "aA", "aD", "aS", "aR" }) knob (forgePage, c, String (c).substring (1) == "A" ? "Attack" : String (c).substring (1) == "D" ? "Decay" : String (c).substring (1) == "S" ? "Sustain" : "Release");
    for (auto* c : { "fA", "fD", "fS", "fR" }) knob (forgePage, c, String (c).substring (1) == "A" ? "Attack" : String (c).substring (1) == "D" ? "Decay" : String (c).substring (1) == "S" ? "Sustain" : "Release");
    knob (forgePage, "lfoRate", "Rate"); knob (forgePage, "lfoDepth", "Depth"); choice (forgePage, "lfoDest");
    knob (forgePage, "dlyMix", "Echo mix"); knob (forgePage, "dlyTime", "Echo time"); knob (forgePage, "dlyFb", "Feedback"); knob (forgePage, "revMix", "Verb mix"); knob (forgePage, "revSize", "Verb size");
    knob (forgePage, "gain", "Master"); knob (forgePage, "tune", "Tune", true);
    for (auto* pre : { "a", "f" }) { envs.add (new EnvView (proc.apvts, pre)); forgePage.push_back (envs.getLast()); addAndMakeVisible (envs.getLast()); }
    gauge = std::make_unique<HeatGauge> (proc); forgePage.push_back (gauge.get()); addAndMakeVisible (*gauge);
    furnace = std::make_unique<Furnace> (proc); forgePage.push_back (furnace.get()); addAndMakeVisible (*furnace);
    keyboard.setAvailableRange (24, 96); keyboard.setScrollButtonsVisible (false); keyboard.setKeyWidth (23.4f); keyboard.setLowestVisibleKey (24);
    keyboard.setColour (MidiKeyboardComponent::whiteNoteColourId, Pal::bone.darker (0.1f));
    keyboard.setColour (MidiKeyboardComponent::blackNoteColourId, Pal::ink);
    keyboard.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Pal::sandDark);
    keyboard.setColour (MidiKeyboardComponent::keyDownOverlayColourId, Pal::ember.withAlpha (0.7f));
    keyboard.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, Pal::molten.withAlpha (0.25f));
    keyboard.setColour (MidiKeyboardComponent::shadowColourId, Colours::transparentBlack);
    forgePage.push_back (&keyboard); addAndMakeVisible (keyboard);

    // ------------------------------------------------------------ Mold page
    roll = std::make_unique<WaveRoll> (proc); moldPage.push_back (roll.get()); addAndMakeVisible (*roll);
    knob (moldPage, "mBpm", "BPM"); knob (moldPage, "mCents", "Master pitch", true); knob (moldPage, "mTranspose", "Transpose", true);
    knob (moldPage, "mQuant", "Quantise"); knob (moldPage, "mKeySnap", "Key snap"); knob (moldPage, "mMinMs", "Shortest");
    knob (moldPage, "mSens", "Sensitivity"); knob (moldPage, "mPoly", "Voices"); knob (moldPage, "mLow", "Lowest"); knob (moldPage, "mHigh", "Highest"); knob (moldPage, "mOffset", "Offset", true);
    choice (moldPage, "mKey"); choice (moldPage, "mScale"); choice (moldPage, "mGrid");
    toggle (moldPage, "mAutoTune", "Detect tuning"); toggle (moldPage, "mMonRef", "Hear original"); toggle (moldPage, "mMonMidi", "Hear MIDI"); toggle (moldPage, "mRefine", "Refine against sound");
    loadBtn = button (moldPage, "Load audio");
    moldBtn = button (moldPage, "Cast MIDI"); moldBtn->getProperties().set ("hot", true);
    playBtn = button (moldPage, "Play"); stopBtn = button (moldPage, "Stop");
    saveMidiBtn = button (moldPage, "Save .mid");
    loadPlugBtn = button (moldPage, "Load plugin..."); openPlugBtn = button (moldPage, "Open its window"); unloadPlugBtn = button (moldPage, "Unload");
    plugLabel.setFont (foundryFont (13.f)); plugLabel.setColour (Label::textColourId, Pal::dim); plugLabel.setJustificationType (Justification::topLeft);
    moldPage.push_back (&plugLabel); addAndMakeVisible (plugLabel);
    midiChip = std::make_unique<DragChip> ("Drag the MIDI into FL", [this]
    {
        auto f = File::getSpecialLocation (File::tempDirectory).getChildFile (proc.getAudioFile().getFileNameWithoutExtension().replaceCharacters (" #", "__") + "_cinder.mid");
        return proc.writeMidiFile (f) ? f : File();
    });
    moldPage.push_back (midiChip.get()); addAndMakeVisible (*midiChip);

    loadBtn->onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Choose audio", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.ogg;*.flac;*.aif;*.aiff");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        { auto f = fc.getResult(); if (f.existsAsFile()) proc.loadAudioFile (f); });
    };
    moldBtn->onClick = [this] { if (proc.isMoldRunning()) proc.cancelMold(); else proc.startMold(); };
    playBtn->onClick = [this] { if (proc.getMold() == nullptr) proc.setStatus ("Cast MIDI first, then play to compare."); else proc.startPreview(); };
    stopBtn->onClick = [this] { proc.stopPreview(); };
    saveMidiBtn->onClick = [this]
    {
        if (proc.getMold() == nullptr) { proc.setStatus ("Nothing to save yet. Cast MIDI first."); return; }
        chooser = std::make_unique<FileChooser> ("Save MIDI", File::getSpecialLocation (File::userMusicDirectory).getChildFile (proc.getAudioFile().getFileNameWithoutExtension() + "_cinder.mid"), "*.mid");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
            [this] (const FileChooser& fc) { auto f = fc.getResult(); if (f != File()) proc.writeMidiFile (f.withFileExtension ("mid")); });
    };
    loadPlugBtn->onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Choose a VST3 instrument", File ("C:\\Program Files\\Common Files\\VST3"), "*.vst3");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectDirectories,
            [this] (const FileChooser& fc)
            {
                auto f = fc.getResult(); if (! f.exists()) return;
                auto err = proc.loadHostedPlugin (f);
                if (err.isNotEmpty()) { proc.setStatus (err); return; }
                if (auto* s = proc.apvts.getParameter ("source")) s->setValueNotifyingHost (1.f);
                proc.setStatus (proc.getHostedName() + " loaded and selected as the sound source.");
            });
    };
    openPlugBtn->onClick = [this] { openHostedWindow(); };
    unloadPlugBtn->onClick = [this] { proc.unloadHostedPlugin(); if (auto* s = proc.apvts.getParameter ("source")) s->setValueNotifyingHost (0.f); };
    // ------------------------------------------------------------ Match page
    matchView = std::make_unique<MatchView> (proc); matchPage.push_back (matchView.get()); addAndMakeVisible (*matchView);
    choice (matchPage, "matchEffort");
    loadSmpBtn = button (matchPage, "Load sample"); matchBtn = button (matchPage, "Match it"); matchBtn->getProperties().set ("hot", true);
    stopMatchBtn = button (matchPage, "Stop");
    hearOrigBtn = button (matchPage, "Hear original"); hearMatchBtn = button (matchPage, "Hear recreation"); hearBothBtn = button (matchPage, "Hear both");
    loadSmpBtn->onClick = [this] { loadBtn->onClick(); };
    matchBtn->onClick = [this] { proc.startMatch(); };
    stopMatchBtn->onClick = [this] { proc.cancelMatch(); proc.stopPreview(); };
    hearOrigBtn->onClick = [this] { proc.playMatch (0); }; hearMatchBtn->onClick = [this] { proc.playMatch (1); }; hearBothBtn->onClick = [this] { proc.playMatch (2); };

    proc.onHostedWillChange = [this] { hostedWin.reset(); };

    setResizable (false, false);
    built = true;
    setSize (1040, 680);          // only now: resized() needs every control to exist
    proc.addChangeListener (this);
    showTab (1);
    changeListenerCallback (nullptr);
    startTimerHz (30);
}

CinderEditor::~CinderEditor()
{
    stopTimer();
    proc.onHostedWillChange = nullptr; hostedWin.reset();
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void CinderEditor::showTab (int t)
{
    tab = t;
    tabMold.setToggleState (t == 0, dontSendNotification); tabForge.setToggleState (t == 1, dontSendNotification);
    for (auto* c : moldPage) c->setVisible (t == 0);
    for (auto* c : forgePage) c->setVisible (t == 1);
    for (auto* c : matchPage) c->setVisible (t == 2);
    tabMatch.setToggleState (t == 2, dontSendNotification);
    repaint();
}

bool CinderEditor::isInterestedInFileDrag (const StringArray& f)
{ return f.size() > 0 && File (f[0]).hasFileExtension ("wav;mp3;ogg;flac;aif;aiff"); }
void CinderEditor::filesDropped (const StringArray& f, int, int) { proc.loadAudioFile (File (f[0])); showTab (0); }

void CinderEditor::openHostedWindow()
{
    if (hostedWin) { hostedWin->toFront (true); return; }
    auto* h = proc.getHosted();
    if (h == nullptr || ! h->hasEditor()) { proc.setStatus ("Load a plugin that has its own window first."); return; }
    SafePointer<CinderEditor> sp (this);
    hostedWin = std::make_unique<HostedWindow> (h->createEditorIfNeeded(), proc.getHostedName(), [sp] { MessageManager::callAsync ([sp] { if (sp != nullptr) sp->hostedWin.reset(); }); });
}

void CinderEditor::changeListenerCallback (ChangeBroadcaster*)
{
    plugLabel.setText (proc.hasHosted() ? proc.getHostedName() : String ("No plugin loaded. The Forge synth is the sound source."), dontSendNotification);
    repaint();
}

void CinderEditor::timerCallback()
{
    // header embers
    heat = heat * 0.9f + proc.level.load() * 0.1f;
    if (rng.nextFloat() < 0.12f + jmin (1.f, heat * 3.f) * 0.7f && embers.size() < 90) embers.push_back ({ 24.f + rng.nextFloat() * 44.f, 56.f, -(0.4f + rng.nextFloat() * 0.8f), (rng.nextFloat() - 0.5f) * 0.5f, 1.f, 1.f + rng.nextFloat() * 1.8f });
    for (auto& e : embers) { e.y += e.vy; e.x += e.vx + std::sin (e.y * 0.2f) * 0.2f; e.life -= 0.022f; }
    embers.erase (std::remove_if (embers.begin(), embers.end(), [] (const Ember& e) { return e.life <= 0.f || e.y < 4.f; }), embers.end());
    repaint (0, 0, 200, 72);

    const bool running = proc.isMoldRunning();
    if (moldBtn->getButtonText() != (running ? "Stop" : "Cast MIDI")) moldBtn->setButtonText (running ? "Stop" : "Cast MIDI");
    if (tab == 0) repaint (16, 592, 700, 48);
    if (tab == 2) { repaint (16, 530, 1000, 60); matchBtn->setEnabled (! proc.isMatchRunning()); }

    // re-fit existing detection when grid / key / tempo settings move
    auto g = [&] (const char* id) { return (double) proc.apvts.getRawParameterValue (id)->load(); };
    const double h = g ("mBpm") * 1.0 + g ("mKey") * 13.1 + g ("mScale") * 7.7 + g ("mTranspose") * 3.3 + g ("mGrid") * 17.9 + g ("mQuant") * 5.1 + g ("mKeySnap") * 9.3 + g ("mOffset") * 0.37;
    if (std::abs (h - fitHash) > 1e-9) { fitHash = h; if (proc.getMold() != nullptr) proc.requantise(); }
}

// ---------------------------------------------------------------------------
void CinderEditor::drawPanel (Graphics& g, Rectangle<int> r, const String& title)
{
    auto f = r.toFloat();
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (f.translated (0, 2), 4.f);
    g.setGradientFill (ColourGradient (Pal::iron.brighter (0.06f), f.getX(), f.getY(), Pal::iron.darker (0.12f), f.getX(), f.getBottom(), false));
    g.fillRoundedRectangle (f, 4.f);
    g.setColour (Pal::ironHi.withAlpha (0.5f)); g.drawLine (f.getX() + 4, f.getY() + 1.5f, f.getRight() - 4, f.getY() + 1.5f);
    g.setColour (Pal::ironLo); g.drawRoundedRectangle (f.reduced (0.5f), 4.f, 1.f);
    for (auto p : { Point<float> (f.getX() + 8, f.getY() + 8), Point<float> (f.getRight() - 8, f.getY() + 8), Point<float> (f.getX() + 8, f.getBottom() - 8), Point<float> (f.getRight() - 8, f.getBottom() - 8) })
    {
        g.setColour (Pal::ink); g.fillEllipse (p.x - 3.f, p.y - 3.f, 6.f, 6.f);
        g.setColour (Pal::brassDim); g.fillEllipse (p.x - 2.4f, p.y - 2.6f, 4.8f, 4.8f);
        g.setColour (Pal::brass.withAlpha (0.8f)); g.fillEllipse (p.x - 1.4f, p.y - 1.8f, 1.8f, 1.8f);
    }
    g.setFont (foundryFont (14.f, true));
    g.setColour (Colours::black.withAlpha (0.6f)); g.drawText (title, r.getX() + 21, r.getY() + 8, r.getWidth() - 30, 16, Justification::centredLeft);
    g.setColour (Pal::brass); g.drawText (title, r.getX() + 20, r.getY() + 7, r.getWidth() - 30, 16, Justification::centredLeft);
}

void CinderEditor::paint (Graphics& g)
{
    g.drawImageAt (texture, 0, 0);
    // header plate
    g.setColour (Pal::sandDark); g.fillRect (0, 0, getWidth(), 72);
    g.setColour (Pal::brassDim); g.fillRect (0, 72, getWidth(), 2);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRect (0, 74, getWidth(), 3);

    // hot ingot mark
    const float ox = 20, oy = 18;
    const float glow = 0.3f + jmin (1.f, heat * 3.f) * 0.7f;   // the ingot brightens with the sound
    g.setGradientFill (ColourGradient (Pal::ember.withAlpha (glow), ox + 24, oy + 30, Colours::transparentBlack, ox + 24, oy + 54 + 10 * glow, true));
    g.fillEllipse (ox - 10, oy + 12, 68, 40);
    Path top; top.addQuadrilateral (ox + 9, oy + 4, ox + 41, oy + 4, ox + 48, oy + 18, ox + 2, oy + 18);
    Path front; front.addQuadrilateral (ox + 2, oy + 18, ox + 48, oy + 18, ox + 43, oy + 34, ox + 7, oy + 34);
    g.setColour (Pal::ember.interpolatedWith (Pal::bone, glow * 0.45f).interpolatedWith (Pal::molten, 0.6f)); g.fillPath (top);
    g.setGradientFill (ColourGradient (Pal::ember, ox, oy + 18, Pal::ember.darker (0.7f), ox, oy + 34, false)); g.fillPath (front);
    g.setColour (Pal::ink); g.strokePath (top, PathStrokeType (1.4f)); g.strokePath (front, PathStrokeType (1.4f));
    for (auto& e : embers) { g.setColour (Pal::molten.withAlpha (e.life * 0.9f)); g.fillEllipse (e.x, e.y, e.size, e.size); }

    g.setFont (foundryFont (30.f, true)); g.setColour (Colours::black.withAlpha (0.6f)); g.drawText ("Cinder Forge", 82, 13, 300, 36, Justification::centredLeft);
    g.setColour (Pal::bone); g.drawText ("Cinder Forge", 81, 12, 300, 36, Justification::centredLeft);
    g.setFont (foundryFont (13.f)); g.setColour (Pal::dim); g.drawText ("sound foundry and MIDI mould", 83, 46, 300, 18, Justification::centredLeft);
    g.drawText ("Sound source", 750, 28, 108, 24, Justification::centredRight);

    if (tab != 2) for (auto& pn : (tab == 0 ? moldPanels : forgePanels)) drawPanel (g, pn.first, pn.second);
}

void CinderEditor::paintOverChildren (Graphics& g)
{
    if (tab == 1) return;
    float prog = -1.f; const auto st = proc.getStatus (prog);
    const int sy = tab == 2 ? 530 : 594;
    g.setFont (foundryFont (14.f)); g.setColour (Pal::bone);
    g.drawFittedText (st, 16, sy, 980, 34, Justification::centredLeft, 2);
    if (prog >= 0.f)
    {
        auto bar = Rectangle<float> (16, (float) (sy + 38), 650, 9);
        g.setColour (Pal::ink); g.fillRoundedRectangle (bar, 3.f);
        g.setGradientFill (ColourGradient (Pal::brassDim, bar.getX(), 0, Pal::molten, bar.getRight(), 0, false));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.f, 1.f, prog)), 3.f);
    }
}

void CinderEditor::resized()
{
    if (! built) return;
    tabForge.setBounds (262, 26, 84, 32); tabMatch.setBounds (350, 26, 84, 32); tabMold.setBounds (438, 26, 84, 32);
    presetBtn.setBounds (546, 26, 86, 32); rollBtn.setBounds (636, 26, 106, 32);
    sourceBox->setBounds (864, 28, 160, 28);

    int ki = 0, ci = 0, si = 0, bi = 0;
    auto knobRow = [&] (int x, int y, int w, int h, int count)
    { const int kw = w / count; for (int i = 0; i < count; ++i) knobs[ki++]->setBounds (x + i * kw, y, kw, h); };

    // ---------------- Forge
    forgePanels.clear();
    const int X = 16, Y = 80;
    const int w1[] { 220, 220, 268, 270 }, w2[] { 280, 186, 186, 326 }, w3[] { 300, 226, 462 };
    int x = X;
    auto panel = [&] (std::vector<std::pair<Rectangle<int>, String>>& v, int px, int py, int pw, int ph, const String& t) { v.push_back ({ { px, py, pw, ph }, t }); };

    // row 1
    const char* t1[] { "Oscillator A", "Oscillator B", "Mix and shaping", "Unison and slide" };
    for (int i = 0; i < 4; ++i) panel (forgePanels, x, Y, w1[i], 150, t1[i]), x += w1[i] + 10;
    x = X;
    pickers[0]->setBounds (x + 10, Y + 30, w1[0] - 20, 26); knobRow (x + 6, Y + 62, w1[0] - 12, 80, 3); x += w1[0] + 10;
    pickers[1]->setBounds (x + 10, Y + 30, w1[1] - 20, 26); knobRow (x + 6, Y + 62, w1[1] - 12, 80, 3); x += w1[1] + 10;
    knobRow (x + 6, Y + 40, w1[2] - 12, 86, 5); x += w1[2] + 10;
    knobRow (x + 4, Y + 36, w1[3] - 8, 84, 5); switches[si++]->setBounds (x + 14, Y + 122, w1[3] - 28, 22);

    // row 2
    const int Y2 = Y + 160; x = X;
    const char* t2[] { "Filter", "Amp envelope", "Filter envelope", "Modulation" };
    for (int i = 0; i < 4; ++i) panel (forgePanels, x, Y2, w2[i], 150, t2[i]), x += w2[i] + 10;
    x = X;
    choices[ci++]->setBounds (x + 10, Y2 + 30, w2[0] - 20, 24); knobRow (x + 6, Y2 + 60, w2[0] - 12, 80, 4); x += w2[0] + 10;
    envs[0]->setBounds (x + 10, Y2 + 28, w2[1] - 20, 38); knobRow (x + 4, Y2 + 70, w2[1] - 8, 76, 4); x += w2[1] + 10;
    envs[1]->setBounds (x + 10, Y2 + 28, w2[2] - 20, 38); knobRow (x + 4, Y2 + 70, w2[2] - 8, 76, 4); x += w2[2] + 10;
    pickers[2]->setBounds (x + 10, Y2 + 30, w2[3] - 20, 26); knobRow (x + 6, Y2 + 62, 140, 80, 2);
    choices[ci++]->setBounds (x + 160, Y2 + 86, w2[3] - 172, 26);

    // row 3
    const int Y3 = Y2 + 160; x = X;
    const char* t3[] { "Echo and reverb", "Output heat", "Furnace" };
    for (int i = 0; i < 3; ++i) panel (forgePanels, x, Y3, w3[i], 190, t3[i]), x += w3[i] + 10;
    x = X;
    knobRow (x + 6, Y3 + 50, w3[0] - 12, 90, 5); x += w3[0] + 10;
    gauge->setBounds (x + 10, Y3 + 32, w3[1] - 20, 28); knobRow (x + 10, Y3 + 82, w3[1] - 20, 96, 2); x += w3[1] + 10;
    furnace->setBounds (x + 10, Y3 + 30, w3[2] - 20, 150);
    keyboard.setBounds (X, Y3 + 200, 1008, 62 - 4);

    // ---------------- Mold
    moldPanels.clear();
    roll->setBounds (X, Y, 1008, 258);
    const int Y4 = Y + 268, w4[] { 200, 280, 230, 268 };
    const char* t4[] { "Sound source", "Track", "Fit to grid", "Detection" };
    x = X;
    for (int i = 0; i < 4; ++i) panel (moldPanels, x, Y4, w4[i], 176, t4[i]), x += w4[i] + 10;
    x = X;
    buttons[bi]->setBounds (0, 0, 0, 0); // placeholder to keep indices explicit below
    const int bMold = bi;                 // first mold button index
    buttons[bMold + 5]->setBounds (x + 10, Y4 + 32, w4[0] - 20, 28);
    buttons[bMold + 6]->setBounds (x + 10, Y4 + 66, w4[0] - 20, 28);
    buttons[bMold + 7]->setBounds (x + 10, Y4 + 100, w4[0] - 20, 28);
    plugLabel.setBounds (x + 12, Y4 + 134, w4[0] - 24, 38);
    x += w4[0] + 10;
    choices[ci++]->setBounds (x + 10, Y4 + 30, 80, 24); choices[ci++]->setBounds (x + 98, Y4 + 30, w4[1] - 108, 24);
    knobRow (x + 6, Y4 + 62, w4[1] - 12, 80, 3);
    switches[si++]->setBounds (x + 12, Y4 + 146, w4[1] - 24, 22);
    x += w4[1] + 10;
    choices[ci++]->setBounds (x + 10, Y4 + 30, w4[2] - 20, 24); knobRow (x + 6, Y4 + 62, w4[2] - 12, 80, 3);
    x += w4[2] + 10;
    knobRow (x + 4, Y4 + 44, w4[3] - 8, 90, 5);

    const int Y5 = Y4 + 186;
    buttons[bMold]->setBounds (X, Y5, 120, 38);         // load audio
    buttons[bMold + 1]->setBounds (X + 128, Y5, 180, 38); // cast midi
    buttons[bMold + 2]->setBounds (X + 316, Y5, 70, 38);  // play
    buttons[bMold + 3]->setBounds (X + 392, Y5, 70, 38);  // stop
    switches[si++]->setBounds (X + 490, Y5, 170, 22);
    switches[si++]->setBounds (X + 490, Y5 + 26, 170, 22);
    switches[si++]->setBounds (X + 668, Y5, 230, 22);
    midiChip->setBounds (X + 668, Y5 + 26, 230, 36);
    buttons[bMold + 4]->setBounds (X + 906, Y5, 102, 38);   // save .mid

    // ---------------- Match
    matchView->setBounds (X, Y, 1008, 380);
    choices[ci++]->setBounds (X + 470, Y + 396, 150, 28);
    buttons[bMold + 8]->setBounds (X, Y + 390, 140, 40);        // load sample
    buttons[bMold + 9]->setBounds (X + 148, Y + 390, 200, 40);  // match it
    buttons[bMold + 10]->setBounds (X + 356, Y + 390, 100, 40); // stop
    buttons[bMold + 11]->setBounds (X + 636, Y + 390, 120, 40);
    buttons[bMold + 12]->setBounds (X + 764, Y + 390, 140, 40);
    buttons[bMold + 13]->setBounds (X + 912, Y + 390, 96, 40);
}
