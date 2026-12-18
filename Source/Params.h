#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>

// Alle Parameter-IDs sind identisch mit den Member-Namen in PluginProcessor.h (Refs).
namespace Params
{
    //==========================================================================
    // Zustands-Version (fuer die Migration alter Presets/Projekte)
    //   1 = bis 2.2   2 = (unbenutzt)   3 = 2.3: Attack/Decay/Release in ms, Delay/Stutter mit "Free"
    constexpr int kStateVersion = 3;

    //==========================================================================
    // LFO-Ziele. Neue Ziele werden nur HINTEN angehaengt, damit alte Presets gueltig bleiben.
    enum Dest { DestOff = 0, DestPosition, DestSize, DestDensity, DestPitch, DestSpray,
                DestFilterCut, DestWetMix, DestDistDrive, DestDelayMix, DestReverbMix,
                DestPitchSpray, DestWindow, DestReverse, DestScan, DestWidth,
                DestFilterRes, DestFilter2Cut, DestFilter2Res, DestMaster, DestNoiseLevel, DestFoleyLevel,
                DestDelayFeedback, DestReverbSize, DestPhaserDepth, DestFlangerDepth,
                NumDests };

    struct DestInfo { const char* name; const char* paramId; };
    inline constexpr DestInfo kDests[NumDests] =
    {
        { "Off", nullptr },
        { "Position", "pos" }, { "Grain Size", "size" }, { "Density", "dens" }, { "Pitch", "pitch" }, { "Spray", "spray" },
        { "Filter 1 Cutoff", "f1Cut" }, { "Wet Mix", "mix" }, { "Distortion Drive", "distDrive" },
        { "Delay Mix", "dlMix" }, { "Reverb Mix", "rvMix" },
        { "Pitch Spray", "pspray" }, { "Window", "shape" }, { "Reverse", "rev" }, { "Scan", "scan" }, { "Stereo Width", "width" },
        { "Filter 1 Resonance", "f1Res" }, { "Filter 2 Cutoff", "f2Cut" }, { "Filter 2 Resonance", "f2Res" },
        { "Master", "master" }, { "Noise Level", "noiseLvl" }, { "Foley Level", "foleyLvl" },
        { "Delay Feedback", "dlFb" }, { "Reverb Size", "rvSize" }, { "Phaser Depth", "phDepth" }, { "Flanger Depth", "flDepth" }
    };

    inline juce::StringArray destNames()
    {
        juce::StringArray a;
        for (const auto& d : kDests) a.add (d.name);
        return a;
    }

    // Index des LFO-Ziels fuer eine Parameter-ID (0 = keines)
    inline int destForParam (const juce::String& id)
    {
        for (int i = 1; i < NumDests; ++i)
            if (id == kDests[i].paramId) return i;
        return DestOff;
    }

    inline juce::StringArray lfoShapes() { return { "Sine", "Triangle", "Saw", "Square", "Sample & Hold", "Random" }; }
    inline juce::StringArray syncModes() { return { "Free", "Straight", "Dotted", "Triplet" }; }

    //==========================================================================
    // Notenwerte. Die ersten 6 Eintraege sind unveraendert (alte Presets); neue Werte hinten.
    constexpr int kNumDivs = 9;
    inline juce::StringArray divisions() { return { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "2/1", "4/1" }; }
    inline constexpr float kDivBeats[kNumDivs] = { 4.f, 2.f, 1.f, 0.5f, 0.25f, 0.125f, 0.0625f, 8.f, 16.f };
    // Anzeige-Reihenfolge von lang nach kurz (Index in divisions())
    inline constexpr int kDivOrder[kNumDivs] = { 8, 7, 0, 1, 2, 3, 4, 5, 6 };

    // mode: 1 = Straight, 2 = Dotted, 3 = Triplet
    inline double divisionBeats (int div, int mode)
    {
        const double f = mode == 2 ? 1.5 : (mode == 3 ? (2.0 / 3.0) : 1.0);
        return (double) kDivBeats[juce::jlimit (0, kNumDivs - 1, div)] * f;
    }
    inline double divisionSeconds (int div, int mode, double bpm)
    {
        return divisionBeats (div, mode) * 60.0 / juce::jmax (30.0, bpm);
    }

    //==========================================================================
    // Alle Regler, die sich an das Host-Tempo koppeln lassen (Rechtsklick -> Tempo Sync)
    enum class TimeUnit { Hz, Ms, Sec };

    struct TimeParam
    {
        const char* id;        // der Regler selbst (Frei-Wert)
        const char* name;      // Anzeigename
        const char* syncId;    // Free / Straight / Dotted / Triplet
        const char* divId;     // Notenwert
        TimeUnit unit;
        int defMode, defDiv;
    };

    inline constexpr TimeParam kTimeParams[] =
    {
        { "size",        "Grain Size",    "sizeSync",     "sizeDiv",     TimeUnit::Ms,  0, 3 },
        { "dens",        "Density",       "densSync",     "densDiv",     TimeUnit::Hz,  0, 4 },
        { "att",         "Attack",        "attSync",      "attDiv",      TimeUnit::Ms,  0, 5 },
        { "dec",         "Decay",         "decSync",      "decDiv",      TimeUnit::Ms,  0, 4 },
        { "rel",         "Release",       "relSync",      "relDiv",      TimeUnit::Ms,  0, 3 },
        { "phRate",      "Phaser Rate",   "phSync",       "phDiv",       TimeUnit::Hz,  0, 3 },
        { "flRate",      "Flanger Rate",  "flSync",       "flDiv",       TimeUnit::Hz,  0, 3 },
        { "l1Rate",      "LFO 1 Rate",    "l1Sync",       "l1Div",       TimeUnit::Hz,  0, 2 },
        { "l2Rate",      "LFO 2 Rate",    "l2Sync",       "l2Div",       TimeUnit::Hz,  0, 3 },
        { "l3Rate",      "LFO 3 Rate",    "l3Sync",       "l3Div",       TimeUnit::Hz,  0, 3 },
        { "l4Rate",      "LFO 4 Rate",    "l4Sync",       "l4Div",       TimeUnit::Hz,  0, 3 },
        { "l5Rate",      "LFO 5 Rate",    "l5Sync",       "l5Div",       TimeUnit::Hz,  0, 3 },
        { "l6Rate",      "LFO 6 Rate",    "l6Sync",       "l6Div",       TimeUnit::Hz,  0, 3 },
        { "rvDecay",     "Reverb Decay",  "rvDecaySync",  "rvDecayDiv",  TimeUnit::Sec, 0, 1 },
        { "rvPre",       "Pre-Delay",     "rvPreSync",    "rvPreDiv",    TimeUnit::Ms,  0, 5 },
        { "compRelease", "Comp Release",  "compRelSync",  "compRelDiv",  TimeUnit::Ms,  0, 3 },
        { "dlTime",      "Delay Time",    "dlMode",       "dlDiv",       TimeUnit::Ms,  1, 2 },
        { "stutterTime", "Stutter Time",  "stutterMode",  "stutterDiv",  TimeUnit::Ms,  1, 4 },
    };

    inline const TimeParam* findTimeParam (const juce::String& id)
    {
        for (const auto& t : kTimeParams)
            if (id == t.id) return &t;
        return nullptr;
    }

    //==========================================================================
    // Zahlen-Formatierung: hoechstens 2 Nachkommastellen, ueberfluessige Nullen entfallen
    inline juce::String fmt2 (double v)
    {
        auto s = juce::String (v, 2);
        if (s.containsChar ('.'))
        {
            s = s.trimCharactersAtEnd ("0");
            s = s.trimCharactersAtEnd (".");
        }
        if (s == "-0") s = "0";
        return s;
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout L;

        // pct = Wertebereich 0..1 (bzw. -1..1), Anzeige als Prozent mit max. 2 Nachkommastellen
        auto F = [&] (const String& id, const String& name, float lo, float hi, float def,
                      float skew = 1.0f, const char* unit = "", bool pct = false)
        {
            NormalisableRange<float> range (lo, hi, pct ? 0.0001f : 0.01f, skew);
            auto attrs = AudioParameterFloatAttributes()
                .withLabel (pct ? "%" : unit)
                .withStringFromValueFunction ([pct] (float v, int maxLen)
                {
                    auto s = fmt2 (pct ? (double) v * 100.0 : (double) v);
                    return maxLen > 0 ? s.substring (0, maxLen) : s;
                })
                .withValueFromStringFunction ([pct] (const String& t)
                {
                    const float v = t.replaceCharacter (',', '.').getFloatValue();
                    return pct ? v / 100.0f : v;
                });
            L.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def, attrs));
        };
        auto P = [&] (const String& id, const String& name, float lo, float hi, float def)
        {
            F (id, name, lo, hi, def, 1.0f, "%", true);
        };
        auto C = [&] (const String& id, const String& name, StringArray choices, int def = 0)
        {
            L.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, choices, def));
        };
        auto B = [&] (const String& id, const String& name, bool def)
        {
            L.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
        };
        auto I = [&] (const String& id, const String& name, int lo, int hi, int def)
        {
            L.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def));
        };
        // Zeit-Regler + zugehoerige Sync-/Notenwert-Parameter (Rechtsklick-Menue)
        auto FT = [&] (const char* id, float lo, float hi, float def, float skew, const char* unit)
        {
            const auto* t = findTimeParam (id);
            jassert (t != nullptr);
            F (id, t->name, lo, hi, def, skew, unit);
            C (t->syncId, String (t->name) + " Sync", syncModes(), t->defMode);
            C (t->divId, String (t->name) + " Division", divisions(), t->defDiv);
        };

        // ---------------- Sample / Granular ----------------
        C ("mode",   "Mode", { "Granular", "Chop" });
        F ("mix",    "Wet Mix", 0.f, 100.f, 60.f, 1.f, "%");
        P ("pos",    "Position", 0.f, 1.f, 0.5f);
        FT ("size", 5.f, 1000.f, 120.f, 0.4f, "ms");
        FT ("dens", 0.5f, 200.f, 20.f, 0.4f, "Hz");
        P ("spray",  "Spray", 0.f, 1.f, 0.1f);
        F ("pitch",  "Pitch", -24.f, 24.f, 0.f, 1.f, "st");
        F ("pspray", "Pitch Spray", 0.f, 12.f, 0.f, 1.f, "st");
        P ("shape",  "Window", 0.f, 1.f, 0.5f);
        F ("rev",    "Reverse", 0.f, 100.f, 0.f, 1.f, "%");
        P ("scan",   "Scan", -1.f, 1.f, 0.f);
        P ("width",  "Stereo Width", 0.f, 1.f, 0.5f);
        I ("chops",  "Chops", 2, 64, 8);
        B ("autoChop", "Autochop", false);
        C ("autoChopMode", "Autochop Mode", { "Beat", "Dotted Beat", "Triplet Beat", "Transient" }, 0);
        C ("autoChopAmount", "Autochop Amount", { "Low", "Medium", "High" }, 1);
        FT ("att", 1.f, 2000.f, 5.f, 0.4f, "ms");
        FT ("dec", 1.f, 5000.f, 120.f, 0.4f, "ms");
        P ("sus",    "Sustain", 0.f, 1.f, 0.8f);
        FT ("rel", 5.f, 5000.f, 200.f, 0.4f, "ms");
        I ("rootNote", "Root Note (MIDI)", 0, 127, 60);
        B ("keyTrack", "Sample Keytracking", true);
        F ("sampleBpm", "Sample BPM", 30.f, 300.f, 120.f, 1.f, "BPM");
        F ("stretch", "Granular Scan Rate", 0.25f, 4.f, 1.f, 0.4f, "x");
        B ("oneshot","One-Shot", false);

        // ---------------- Misc ----------------
        F ("master", "Master", -24.f, 6.f, 0.f, 1.f, "dB");
        P ("vel",    "Velocity Sens", 0.f, 1.f, 0.7f);

        // ---------------- Texture ----------------
        C ("noiseType", "Noise Type", { "Off", "White", "Pink", "Brown", "Vinyl Crackle", "Rain", "Wind" });
        P ("noiseLvl",  "Noise Level", 0.f, 1.f, 0.2f);
        F ("noiseTone", "Noise Tone", 200.f, 20000.f, 12000.f, 0.3f, "Hz");
        P ("foleyLvl",  "Foley Level", 0.f, 1.f, 0.5f);
        F ("foleyPitch","Foley Pitch", -24.f, 24.f, 0.f, 1.f, "st");
        B ("foleyKey",  "Foley Keytrack", false);
        P ("foleyStart","Foley Start", 0.f, 1.f, 0.f);

        // ---------------- Filter ----------------
        const StringArray ft { "Lowpass", "Highpass", "Bandpass" };
        B ("f1On",   "Filter 1 On", false);
        C ("f1Type", "Filter 1 Type", ft);
        F ("f1Cut",  "Filter 1 Cutoff", 20.f, 20000.f, 8000.f, 0.3f, "Hz");
        F ("f1Res",  "Filter 1 Resonance", 0.5f, 12.f, 0.7f, 0.5f);
        B ("f2On",   "Filter 2 On", false);
        C ("f2Type", "Filter 2 Type", ft, 1);
        F ("f2Cut",  "Filter 2 Cutoff", 20.f, 20000.f, 200.f, 0.3f, "Hz");
        F ("f2Res",  "Filter 2 Resonance", 0.5f, 12.f, 0.7f, 0.5f);
        C ("fRoute", "Routing", { "Serial", "Parallel" });

        // ---------------- FX: Distortion ----------------
        B ("distOn",   "Distortion On", false);
        C ("distType", "Type", { "Soft", "Hard", "Tube", "Fold" });
        F ("distDrive","Drive", 0.f, 40.f, 12.f, 1.f, "dB");
        F ("distTone", "Tone", 500.f, 20000.f, 12000.f, 0.3f, "Hz");
        F ("distOut",  "Output", -24.f, 6.f, -6.f, 1.f, "dB");
        F ("distMix",  "Mix", 0.f, 100.f, 100.f, 1.f, "%");
        F ("distGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Bitcrusher ----------------
        B ("crushOn",    "Bitcrusher On", false);
        F ("crushBits",  "Bit Depth", 1.f, 16.f, 8.f, 1.f, "bit");
        F ("crushRate",  "Bit Rate", 1000.f, 48000.f, 12000.f, 0.4f, "Hz");
        P ("crushLossy", "Lossy (MP3)", 0.f, 1.f, 0.f);
        F ("crushMix",   "Mix", 0.f, 100.f, 100.f, 1.f, "%");
        F ("crushGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Spectral ----------------
        B ("specOn",     "Spectral On", false);
        F ("specGate",   "Gate Threshold", -90.f, 0.f, -50.f, 1.f, "dB");
        P ("specReduce", "Gate Reduction", 0.f, 1.f, 1.f);
        P ("specSmear",  "Smear", 0.f, 1.f, 0.f);
        F ("specShift",  "Bin Shift", -32.f, 32.f, 0.f, 1.f, "bins");
        F ("specMix",    "Mix", 0.f, 100.f, 100.f, 1.f, "%");
        F ("specGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Phaser ----------------
        B ("phOn",     "Phaser On", false);
        FT ("phRate", 0.05f, 10.f, 0.5f, 0.4f, "Hz");
        P ("phDepth",  "Depth", 0.f, 1.f, 0.6f);
        F ("phCentre", "Centre", 100.f, 8000.f, 1200.f, 0.3f, "Hz");
        P ("phFb",     "Feedback", -0.95f, 0.95f, 0.4f);
        F ("phMix",    "Mix", 0.f, 100.f, 50.f, 1.f, "%");
        F ("phGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Flanger ----------------
        B ("flOn",    "Flanger On", false);
        FT ("flRate", 0.05f, 5.f, 0.25f, 0.4f, "Hz");
        P ("flDepth", "Depth", 0.f, 1.f, 0.6f);
        F ("flDelay", "Delay", 0.1f, 10.f, 2.f, 0.5f, "ms");
        P ("flFb",    "Feedback", -0.95f, 0.95f, 0.5f);
        F ("flMix",   "Mix", 0.f, 100.f, 50.f, 1.f, "%");
        F ("flGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Delay ----------------
        B ("dlOn",      "Delay On", false);
        FT ("dlTime", 1.f, 4000.f, 350.f, 0.4f, "ms");
        P ("dlFb",      "Feedback", 0.f, 0.95f, 0.45f);
        B ("dlPing",    "Ping-Pong", true);
        F ("dlPitch",   "Pitch", 0.f, 24.f, 0.f, 1.f, "st");
        F ("dlFormant", "Formant", 0.f, 24.f, 0.f, 1.f, "st");
        F ("dlMix",     "Mix", 0.f, 100.f, 35.f, 1.f, "%");
        F ("dlGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Reverb ----------------
        B ("rvOn",    "Reverb On", false);
        C ("rvRoom",  "Room", { "Small Room", "Studio", "Hall", "Cathedral", "Plate", "Cave" }, 2);
        P ("rvSize",  "Size", 0.f, 1.f, 0.5f);
        FT ("rvDecay", 0.2f, 20.f, 3.f, 0.4f, "s");
        P ("rvDamp",  "Damping", 0.f, 1.f, 0.5f);
        FT ("rvPre", 0.f, 200.f, 10.f, 1.f, "ms");
        F ("rvMix",   "Mix", 0.f, 100.f, 30.f, 1.f, "%");
        F ("rvGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");

        // ---------------- FX: Dynamics / EQ / Time ----------------
        B ("compOn", "Compressor On", false);
        C ("compMode", "Compressor Mode", { "Standard", "OTT-inspired (broadband)" });
        F ("compThreshold", "Threshold", -60.f, 0.f, -18.f, 1.f, "dB");
        F ("compRatio", "Ratio", 1.f, 20.f, 4.f, 1.f, ":1");
        F ("compAttack", "Attack", 0.1f, 100.f, 10.f, 0.4f, "ms");
        FT ("compRelease", 5.f, 500.f, 100.f, 0.4f, "ms");
        F ("compMakeup", "Makeup", -12.f, 24.f, 0.f, 1.f, "dB");
        F ("compGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");
        B ("eqOn", "EQ On", false);
        F ("eqLow", "Low", -18.f, 18.f, 0.f, 1.f, "dB");
        F ("eqMid", "Mid", -18.f, 18.f, 0.f, 1.f, "dB");
        F ("eqHigh", "High", -18.f, 18.f, 0.f, 1.f, "dB");
        F ("eqGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");
        B ("stutterOn", "Stutter On", false);
        FT ("stutterTime", 10.f, 2000.f, 250.f, 0.4f, "ms");
        F ("stutterMix", "Stutter Mix", 0.f, 100.f, 0.f, 1.f, "%");
        F ("stutterGain", "Effect Gain", -24.f, 12.f, 0.f, 1.f, "dB");
        B ("stretchOn", "Time Stretch On", false);

        // ---------------- LFOs ----------------
        for (int i = 1; i <= 6; ++i)
        {
            const String n = "LFO " + String (i);
            const String prefix = "l" + String (i);
            const int shapeDef = i == 1 ? 0 : (i == 2 ? 1 : (i + 1) % 5);
            const float rateDef = i == 1 ? 1.0f : (i == 2 ? 0.3f : 0.2f * (float) i);
            const int destDef = i == 1 ? DestPosition : (i == 2 ? DestFilterCut : (i == 3 ? DestSize : DestOff));
            C (prefix + "Shape", n + " Shape", lfoShapes(), shapeDef);
            FT ((prefix + "Rate").toRawUTF8(), 0.02f, 40.f, rateDef, 0.4f, "Hz");
            P (prefix + "Amt", n + " Amount", -1.f, 1.f, 0.f);
            C (prefix + "Dest", n + " Target", destNames(), destDef);
        }

        return L;
    }
}
