#include "../Source/PluginEditor.h"
#include <cstdio>
int main()
{
    ScopedJuceInitialiser_GUI init;
    std::printf ("construct\n"); fflush (stdout);
    CinderProcessor a;
    MemoryBlock mb; a.getStateInformation (mb);
    std::printf ("state bytes %d\n", (int) mb.getSize()); fflush (stdout);
    { CinderProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); std::printf ("setState (unprepared) ok\n"); fflush (stdout); }
    { CinderProcessor b; b.setStateInformation (nullptr, 0); b.setStateInformation ("garbage", 7); std::printf ("empty/garbage ok\n"); fflush (stdout); }
    CinderProcessor c; c.setRateAndBufferSizeDetails (44100, 512); c.prepareToPlay (44100, 512);
    c.setStateInformation (mb.getData(), (int) mb.getSize());
    AudioBuffer<float> buf (2, 512); MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
    for (int i = 0; i < 20; ++i) { c.processBlock (buf, m); m.clear(); }
    std::printf ("process ok peak %.3f\n", buf.getMagnitude (0, 512));
    for (int i = 0; i < CinderProcessor::presetNames().size(); ++i) { c.loadPreset (i); m.addEvent (MidiMessage::noteOn (1, 48, (uint8) 100), 0); c.processBlock (buf, m); m.clear(); if (! std::isfinite (buf.getMagnitude (0, 512))) std::printf ("preset %d NaN\n", i); }
    c.randomise(); c.processBlock (buf, m); std::printf ("presets ok\n"); fflush (stdout);
    {   // ---- Match end to end: a synthetic pluck (A3, 17 cents sharp) written to wav, loaded and matched
        CP::ForgeParams tp; tp.o1Wave = 2; tp.o2Wave = 3; tp.o2Lvl = 0.2f; tp.cutoff = 900; tp.fEnv = 0.7f; tp.fD = 0.15f; tp.fS = 0; tp.aD = 0.25f; tp.aS = 0.f; tp.aR = 0.2f; tp.tuneCents = 17.f;
        ForgeEngine fe; fe.prepare (44100); fe.setParams (tp); AudioBuffer<float> fb (2, 512), all (2, 512 * 90); MidiBuffer fm; fm.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0);
        for (int i = 0; i < 90; ++i) { fe.process (fb, fm); fm.clear(); for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, i * 512, fb, ch, 0, 512); }
        File wav ("/tmp/pluck_test.wav"); wav.deleteFile(); { WavAudioFormat wf; std::unique_ptr<FileOutputStream> os (wav.createOutputStream()); std::unique_ptr<AudioFormatWriter> w (wf.createWriterFor (os.get(), 44100, 2, 16, {}, 0)); os.release(); w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples()); }
        c.loadAudioFile (wav);
        if (auto* pe = c.apvts.getParameter ("matchEffort")) pe->setValueNotifyingHost (0.f);
        c.startMatch(); while (c.isMatchRunning()) Thread::sleep (100);
        auto mi = c.getMatch();
        if (mi && mi->done) { std::printf ("MATCH %s %+.1f cents, %.1f%%, %d tried, source param %.0f\n", CP::noteName (mi->r.pitch.note).toRawUTF8(), mi->r.pitch.cents, mi->r.score, mi->r.tried, 0.f); c.applyMatch (mi->r);
            std::printf ("applied: tune %.1f, o1Fine %.1f, o2Fine %.1f, o1Wave %d\n", c.apvts.getRawParameterValue ("tune")->load(), c.apvts.getRawParameterValue ("o1Fine")->load(), c.apvts.getRawParameterValue ("o2Fine")->load(), (int) c.apvts.getRawParameterValue ("o1Wave")->load());
            c.playMatch (2); for (int i = 0; i < 6; ++i) c.processBlock (buf, m); c.stopPreview(); }
        else std::printf ("MATCH FAILED\n");
        fflush (stdout);
    }
    std::printf ("editor...\n"); fflush (stdout);
    std::unique_ptr<AudioProcessorEditor> ed (c.createEditor());
    std::printf ("editor created %dx%d\n", ed->getWidth(), ed->getHeight()); fflush (stdout);
    ed->setVisible (true);
    c.loadPreset (13 - 8 + 3);            // 'Heavy lead' from the user presets, to put real sound on screen
    { MidiBuffer nb; nb.addEvent (MidiMessage::noteOn (1, 45, (uint8) 110), 0); nb.addEvent (MidiMessage::noteOn (1, 52, (uint8) 110), 0);
      for (int i = 0; i < 30; ++i) { c.processBlock (buf, nb); nb.clear(); } }
    for (int k = 0; k < 8; ++k) { c.processBlock (buf, m); for (auto* ch : ed->getChildren()) { if (auto* f = dynamic_cast<Furnace*> (ch)) f->timerCallback(); if (auto* h = dynamic_cast<HeatGauge*> (ch)) h->timerCallback(); } }
    for (int t = 0; t < 2; ++t)
    {
        if (t == 1) if (auto* ce = dynamic_cast<AudioProcessorEditor*> (ed.get())) { for (auto* ch : ce->getChildren()) if (auto* tb = dynamic_cast<TextButton*> (ch)) if (tb->getButtonText() == "Match") tb->setToggleState (true, sendNotificationSync); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        File f ("/tmp/ui_" + String (t) + ".png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (img, o);
    }
    std::printf ("snapshots ok\n");
    ed.reset();
    return 0;
}
