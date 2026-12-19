#pragma once
#include "Forge.h"
#include "MoldAnalyzer.h"
#include "Matcher.h"

struct SeqEv { double t; MidiMessage m; };

struct MatchInfo
{
    Matcher::Result r;                 // final result once finished
    bool running = false, done = false;
    float progress = 0, liveScore = 0;
    std::vector<float> hist;           // score graph while searching
};

struct MoldSnapshot
{
    std::vector<DetectedNote> notes;
    double bpm = 120, offsetSec = 0, duration = 0, tuning = 0;
    int transpose = 0;
};

class CinderProcessor : public AudioProcessor, public ChangeBroadcaster
{
public:
    CinderProcessor();
    ~CinderProcessor() override;

    // --- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == AudioChannelSet::stereo(); }
    void processBlock (AudioBuffer<float>&, MidiBuffer&) override;
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "Cinder Forge"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- shared state
    AudioProcessorValueTreeState apvts;
    MidiKeyboardState keyboardState;
    float fftRing[2048] {}; std::atomic<int> fftPos { 0 };   // raw output history for the Furnace viewer
    std::atomic<float> level { 0.f };                        // smoothed output peak for the heat gauge

    // --- Forge helpers
    void loadPreset (int index);
    static StringArray presetNames();
    static int factoryPresetCount() { return 8; }
    void randomise();

    // --- hosted plugin
    String loadHostedPlugin (const File& f);                                 // returns error text or {}
    void unloadHostedPlugin();
    String getHostedName() const { return hostedName; }
    bool hasHosted() const { return hosted != nullptr; }
    AudioPluginInstance* getHosted() { return hosted.get(); }
    std::function<void()> onHostedWillChange;

    // --- Match (sample recreator)
    void startMatch();
    void cancelMatch();
    bool isMatchRunning() const { return matchThread != nullptr && matchThread->isThreadRunning(); }
    std::shared_ptr<const MatchInfo> getMatch() const { return std::atomic_load (&matchInfo); }
    void playMatch (int mode);   // 0 original, 1 recreation, 2 both
    void applyMatch (const Matcher::Result&);

    // --- Mold
    void loadAudioFile (const File& f);
    File getAudioFile() const { return audioFile; }
    void startMold();
    void cancelMold();
    bool isMoldRunning() const { return moldThread != nullptr && moldThread->isThreadRunning(); }
    void requantise();                                                       // re-fit existing detection to new grid/key/bpm
    bool writeMidiFile (const File& f);
    std::shared_ptr<const MoldSnapshot> getMold() const { return std::atomic_load (&mold); }
    std::shared_ptr<const std::vector<float>> getWave() const { return std::atomic_load (&waveform); }
    double getRefDuration() const { return refDuration.load(); }
    void startPreview() { previewStart = true; previewing = true; }
    void stopPreview() { previewing = false; }
    bool isPreviewing() const { return previewing.load(); }
    double getPreviewSec() const { return previewSec.load(); }
    String getStatus (float& progress) const { ScopedLock sl (statusLock); progress = statusProgress; return statusText; }
    void setStatus (const String& s, float p = -1.f) { { ScopedLock sl (statusLock); statusText = s; statusProgress = p; } sendChangeMessage(); }
    MoldSettings readMoldSettings() const;

private:
    friend class MoldThread;
    AudioBuffer<float> renderOffline (std::vector<SeqEv> evs, double totalSec, bool useHosted, const std::function<bool()>& cancel, double* srOut = nullptr);
    void refineVelocities (std::vector<DetectedNote>& notes, const std::vector<float>& ref, double refSr, double tuning, bool useHosted, const std::function<bool()>& cancel);
    void publishMold (const std::vector<DetectedNote>& raw, const MoldSettings& s, double tuning, double duration);
    void rebuildPreviewEvents();
    void setParamPlain (const String& id, float plain);

    ForgeEngine forge;
    double currentSr = 0; int currentBlock = 512;

    // hosted plugin
    std::unique_ptr<AudioPluginInstance> hosted;
    CriticalSection hostLock;
    String hostedName, hostedPath;
    double hostSr = 44100; int hostBlock = 512, hostCh = 2;
    AudioBuffer<float> hostScratch;

    // mold data
    File audioFile;
    std::shared_ptr<AudioBuffer<float>> refBuf; double refSr = 44100;
    std::atomic<double> refDuration { 0.0 };
    std::vector<DetectedNote> rawNotes; double rawTuning = 0, rawDuration = 0;
    CriticalSection rawLock;
    std::shared_ptr<const MoldSnapshot> mold;
    std::shared_ptr<const std::vector<float>> waveform;
    struct PEv { double sec; MidiMessage m; };
    std::shared_ptr<const std::vector<PEv>> previewEvents;
    std::atomic<bool> previewing { false }, previewStart { false };
    std::atomic<double> previewSec { 0.0 };
    int64 previewPos = 0; size_t previewIdx = 0;
    mutable CriticalSection statusLock; String statusText { "Drop an audio file on the window to begin." }; float statusProgress = -1.f;

    std::unique_ptr<Thread> moldThread, matchThread;
    std::shared_ptr<const MatchInfo> matchInfo;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    friend class MatchThread;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CinderProcessor)
};
