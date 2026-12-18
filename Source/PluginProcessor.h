#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Params.h"
#include "Effects.h"

//==============================================================================
struct SampleData
{
    juce::AudioBuffer<float> buf;
    double sr = 44100.0;
    juce::String name;
    std::vector<int> transientPositions;
};

// Thread-sicherer Austausch eines Samples: Message-Thread setzt, Audio-Thread holt per try-lock.
// Alte Samples bleiben in einem kleinen Ring am Leben, damit sie nie im Audio-Thread freigegeben werden.
struct SampleSlot
{
    void set (std::shared_ptr<const SampleData> d)
    {
        std::shared_ptr<const SampleData> dropped;
        {
            const juce::SpinLock::ScopedLockType l (lock);
            dropped = std::move (retired[retiredIdx]);
            retired[retiredIdx] = std::move (data);
            retiredIdx = (retiredIdx + 1) % (int) retired.size();
            data = std::move (d);
        }
        // "dropped" wird hier (ausserhalb des Locks, im Message/Loader-Thread) freigegeben
    }
    bool tryGet (std::shared_ptr<const SampleData>& out) const
    {
        const juce::SpinLock::ScopedTryLockType l (lock);
        if (! l.isLocked()) return false;
        if (out != data) out = data;
        return true;
    }
    std::shared_ptr<const SampleData> get() const
    {
        const juce::SpinLock::ScopedLockType l (lock);
        return data;
    }
private:
    mutable juce::SpinLock lock;
    std::shared_ptr<const SampleData> data;
    std::array<std::shared_ptr<const SampleData>, 4> retired;
    int retiredIdx = 0;
};

// Zugriff auf einen Parameter (Rohwert + Normalisierungs-Bereich fuer Modulation)
struct PRef
{
    std::atomic<float>* a = nullptr;
    juce::NormalisableRange<float> r;
    float operator() () const { return a->load(); }
    int   i() const { return (int) std::lround (a->load()); }
    bool  b() const { return a->load() > 0.5f; }
    float mod (float m) const { return modded (a->load(), m); }
    float modded (float v, float m) const
    {
        if (m == 0.0f) return v;
        return r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, r.convertTo0to1 (v) + m));
    }
};

// Zeit-/Raten-Parameter mit optionaler Tempo-Kopplung (Free / Straight / Dotted / Triplet + Notenwert).
// Liefert den Wert in der Einheit des Reglers (Hz, ms oder s).
struct TRef
{
    PRef v, sync, div;
    Params::TimeUnit unit = Params::TimeUnit::Hz;

    bool isSynced() const { return sync.i() > 0; }
    float operator() (double bpm) const
    {
        const int mode = sync.i();
        if (mode <= 0) return v();
        const double secs = Params::divisionSeconds (div.i(), mode, bpm);
        switch (unit)
        {
            case Params::TimeUnit::Hz:  return (float) (1.0 / secs);
            case Params::TimeUnit::Ms:  return (float) (secs * 1000.0);
            default:                    return (float) secs;
        }
    }
    float mod (double bpm, float m) const { return v.modded ((*this) (bpm), m); }
};

//==============================================================================
class GrainForgeProcessor : public juce::AudioProcessor
{
public:
    GrainForgeProcessor();
    ~GrainForgeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GrainForge"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Samples laden: das Dekodieren laeuft in einem Hintergrund-Thread (die Oberflaeche friert nicht ein).
    void loadFileAsync (const juce::File& f, bool foley, std::function<void (bool)> onDone = {});
    bool isLoading() const { return pendingLoads.load() > 0; }
    bool savePreset (const juce::File& file);
    bool loadPreset (const juce::File& file);

    juce::String getSamplePath() const { const juce::ScopedLock l (pathLock); return samplePath; }
    juce::String getFoleyPath() const  { const juce::ScopedLock l (pathLock); return foleyPath; }

    // Slice-Grenzen (0..1) fuer die Chop-Anzeige, aus den aktuellen Parametern
    void getSliceBoundaries (std::vector<float>& out) const;

    // Aktuelles Host-Tempo (fuer die Oberflaeche)
    std::atomic<double> uiBpm { 120.0 };

    juce::AudioProcessorValueTreeState apvts;
    SampleSlot sampleSlot, foleySlot;

private:
    // ---- Parameter-Referenzen (Name == Parameter-ID) ----
    struct Refs
    {
        PRef mode, mix, pos, spray, pitch, pspray, shape, rev, scan, width, chops, autoChop, autoChopMode, autoChopAmount, oneshot,
             master, vel, sus, rootNote, keyTrack, sampleBpm, stretch,
             noiseType, noiseLvl, noiseTone, foleyLvl, foleyPitch, foleyKey, foleyStart,
             f1On, f1Type, f1Cut, f1Res, f2On, f2Type, f2Cut, f2Res, fRoute,
             distOn, distType, distDrive, distTone, distOut, distMix, distGain,
             crushOn, crushBits, crushRate, crushLossy, crushMix, crushGain,
             specOn, specGate, specReduce, specSmear, specShift, specMix, specGain,
             phOn, phDepth, phCentre, phFb, phMix, phGain,
             flOn, flDepth, flDelay, flFb, flMix, flGain,
             dlOn, dlFb, dlPing, dlPitch, dlFormant, dlMix, dlGain,
             rvOn, rvRoom, rvSize, rvDamp, rvMix, rvGain,
             compOn, compMode, compThreshold, compRatio, compAttack, compMakeup, compGain,
             eqOn, eqLow, eqMid, eqHigh, eqGain, stutterOn, stutterMix, stutterGain, stretchOn;
        TRef size, dens, att, dec, rel, phRate, flRate, dlTime, rvDecay, rvPre, compRelease, stutterTime;
        TRef lRate[6];
        PRef lShape[6], lAmt[6], lDest[6];
    } p;
    PRef bind (const juce::String& id);
    TRef bindTime (const juce::String& id);

    // ---- Stimmen ----
    static constexpr int kMaxGrains = 48;
    struct Grain { bool on = false; double pos = 0, inc = 1; int age = 0, len = 1; float gl = 1, gr = 1, amp = 1; };
    struct Voice
    {
        bool active = false, releasing = false, chop = false, stolen = false, sustained = false;
        int note = 60; float vel = 1.0f; uint32_t age = 0;
        juce::ADSR adsr;
        double dryPos = 0, dryInc = 1, regStart = 0, regEnd = 0, noteRatio = 1.0, scan = 0, spawnTimer = 0, foleyPos = 0;
        std::array<Grain, kMaxGrains> grains;
        fx::NoiseGen nL, nR;
    };
    static constexpr int kVoices = 8;      // Polyphonie
    static constexpr int kSlots = 14;      // + Platz fuer ausfadende (gestohlene) Stimmen
    static constexpr int kChunk = 32;
    std::array<Voice, kSlots> voices;
    uint32_t voiceCounter = 0;
    bool sustainDown = false;

    struct Lfo { float phase = 0.f, sh = 0.f, prev = 0.f; } lfo[6];
    juce::Random rnd;

    std::shared_ptr<const SampleData> curSample, curFoley;
    const SampleData* lastSample = nullptr;

    std::vector<float> fadeTable;
    double sr = 44100.0;
    double bpm = 120.0;
    bool hostPlaying = false;

    // ---- Effekte (nur Wet-Pfad) ----
    static constexpr int kNumStages = 11;
    juce::AudioBuffer<float> dryBuf, wetBuf, tmpBuf;
    juce::dsp::StateVariableTPTFilter<float> filt1, filt2;
    juce::dsp::Phaser<float> phaser;
    fx::DistortionFx dist;
    fx::BitcrusherFx crush;
    fx::SpectralFx spec;
    fx::FlangerFx flanger;
    fx::DelayFx delay;
    fx::ReverbFx reverb;
    fx::DynamicsFx dynamics;
    fx::SimpleEqFx equalizer;
    fx::StutterFx stutter;
    float stageAmt[kNumStages] {};          // Ein-/Ausblend-Zustand je Effekt (kein Klicken beim Schalten)
    fx::Ramp gainR[kNumStages], mixRamp, masterRamp;

    juce::AudioFormatManager formats;
    juce::CriticalSection pathLock;
    juce::String samplePath, foleyPath;
    std::atomic<int> pendingLoads { 0 };

    void handleMidi (const juce::MidiMessage&);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void releaseVoice (Voice& v);
    void releaseAllVoices();
    void renderChunk (juce::AudioBuffer<float>& out, int start, int len, double chunkPpq);
    void processWet (int len, const float* mods, double chunkPpq);
    void killAllVoices();
    std::shared_ptr<SampleData> readSampleFile (const juce::File& f);
    void applyState (juce::ValueTree state);
    static void migrateState (juce::ValueTree& state);
    void applyGainRamp (int stage, float* left, float* right, int numSamples, float gainDb);

    // Slice-Berechnung (gemeinsam fuer Audio und Anzeige)
    struct SliceCfg { int chops; bool autoChop; int mode; int amount; double bpm; };
    static int  sliceCount (const SampleData&, const SliceCfg&);
    static void sliceRange (const SampleData&, const SliceCfg&, int index, double& start, double& end);
    SliceCfg currentSliceCfg() const;

    // muss als Letztes deklariert sein: wird zuerst zerstoert
    juce::ThreadPool loader { juce::ThreadPoolOptions{}.withNumberOfThreads (1).withThreadName ("GrainForge Loader") };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainForgeProcessor)
};
