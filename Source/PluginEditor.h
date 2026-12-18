#pragma once
#include "PluginProcessor.h"

//==============================================================================
// Bedienfeld, das seine Regler automatisch aus Parameter-IDs aufbaut
class ParamPanel : public juce::Component
{
public:
    ParamPanel (juce::AudioProcessorValueTreeState& state, const juce::String& title, std::vector<juce::String> ids);
    int heightForWidth (int w) { return layoutFor (w, false); }
    void paint (juce::Graphics&) override;
    void resized() override { layoutFor (getWidth(), true); }

private:
    struct Item { int kind = 0; std::unique_ptr<juce::Component> comp; std::unique_ptr<juce::Label> label; };
    int layoutFor (int width, bool apply);

    juce::String title;
    std::vector<Item> items;
    std::vector<std::shared_ptr<void>> attachments;   // vor den Komponenten zerstoert (Reihenfolge!)
};

//==============================================================================
// Waveform-Anzeige mit Drag&Drop fuer Samples / One-Shots / Foley
class WaveView : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    WaveView (GrainForgeProcessor& p, bool foley);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

private:
    void timerCallback() override;
    void rebuildPeaks();

    GrainForgeProcessor& proc;
    bool isFoley, dragOver = false;
    juce::TextButton loadBtn { "Load..." };
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<const SampleData> data;
    std::vector<float> mn, mx;
    int cachedW = 0;
    std::array<float, 10> lastKey {};
    const SampleData* lastData = nullptr;
    bool lastLoading = false;
};

//==============================================================================
class StackTab : public juce::Component
{
public:
    void addPanel (ParamPanel* p) { owned.add (p); addAndMakeVisible (p); entries.push_back ({ p, p, 0 }); }
    void addFixed (juce::Component* c, int h) { owned.add (c); addAndMakeVisible (c); entries.push_back ({ c, nullptr, h }); }
    int layoutFor (int w)
    {
        int y = 8;
        for (auto& e : entries)
        {
            const int h = e.panel != nullptr ? e.panel->heightForWidth (w - 16) : e.h;
            e.c->setBounds (8, y, w - 16, h);
            y += h + 8;
        }
        return y;
    }
private:
    struct Entry { juce::Component* c; ParamPanel* panel; int h; };
    juce::OwnedArray<juce::Component> owned;
    std::vector<Entry> entries;
};

//==============================================================================
class GrainForgeEditor : public juce::AudioProcessorEditor
{
public:
    explicit GrainForgeEditor (GrainForgeProcessor&);
    ~GrainForgeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    GrainForgeProcessor& proc;
    juce::LookAndFeel_V4 laf;
    class EngineTabs final : public juce::TabbedComponent
    {
    public:
        EngineTabs() : juce::TabbedComponent (juce::TabbedButtonBar::TabsAtTop) {}
        std::function<void (int)> onTabChanged;
    private:
        void currentTabChanged (int index, const juce::String&) override
        {
            if (onTabChanged) onTabChanged (index);
        }
    };
    EngineTabs tabs;
    juce::TextButton savePresetButton { "Save Preset" }, loadPresetButton { "Load Preset" };
    std::unique_ptr<juce::FileChooser> presetChooser;
    StackTab grainTab, chopTab, effectsTab, textureTab, modTab, filterTab;
    juce::Viewport vp[6];
    StackTab* stacks[6] { &grainTab, &chopTab, &effectsTab, &textureTab, &modTab, &filterTab };
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;   // haelt Tab (Grain/Chop) und Mode-Parameter synchron

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainForgeEditor)
};
