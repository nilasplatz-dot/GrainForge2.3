#include "PluginEditor.h"

namespace
{
    const juce::Colour kBg     { 0xff101713 };
    const juce::Colour kPanel  { 0xff30291f };
    const juce::Colour kAccent { 0xff9fbd83 };
    const juce::Colour kText   { 0xfff1eee4 };
    const juce::Colour kSync   { 0xffe0b45a };   // Regler im Tempo-Sync-Modus
    const juce::Colour kLfoTag { 0xff7fd0c4 };   // Regler ist mit einem LFO verbunden

    int indexOf (juce::RangedAudioParameter* par)
    {
        return par != nullptr ? (int) std::lround (par->convertFrom0to1 (par->getValue())) : 0;
    }

    void setNormalised (juce::RangedAudioParameter* par, float normalised)
    {
        if (par == nullptr) return;
        par->beginChangeGesture();
        par->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, normalised));
        par->endChangeGesture();
    }

    void setPlain (juce::RangedAudioParameter* par, float plain)
    {
        if (par != nullptr) setNormalised (par, par->convertTo0to1 (plain));
    }

    // Rechtsklick-Menue fuer Schalter und Auswahlfelder: Reset
    void showResetMenu (juce::RangedAudioParameter* par)
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Reset to default");
        menu.showMenuAsync (juce::PopupMenu::Options(), [par] (int result)
        {
            if (result == 1) setNormalised (par, par->getDefaultValue());
        });
    }

    //==========================================================================
    // Drehregler mit Rechtsklick-Menue: Reset / Tempo Sync (Free, Straight, Dotted, Triplet) / LFO-Zuweisung
    class ParamSlider final : public juce::Slider,
                              private juce::AudioProcessorParameter::Listener,
                              private juce::AsyncUpdater
    {
    public:
        ParamSlider (juce::AudioProcessorValueTreeState& s, const juce::String& id)
            : state (s), ranged (s.getParameter (id))
        {
            jassert (ranged != nullptr);
            setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
            setMouseDragSensitivity (220);

            timeInfo = Params::findTimeParam (id);
            destIndex = Params::destForParam (id);

            if (timeInfo != nullptr)
            {
                syncParam = s.getParameter (timeInfo->syncId);
                divParam  = s.getParameter (timeInfo->divId);
                watch (syncParam); watch (divParam);
            }
            if (destIndex != Params::DestOff)
                for (int k = 0; k < 6; ++k)
                {
                    lfoDest[k] = s.getParameter ("l" + juce::String (k + 1) + "Dest");
                    watch (lfoDest[k]);
                }

            attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, *this);

            // Anzeige: max. 2 Nachkommastellen + Einheit; im Sync-Modus der Notenwert
            textFromValueFunction = [this] (double v)
            {
                if (isSynced()) return syncText();
                const auto unit = ranged->getLabel();
                return ranged->getText (ranged->convertTo0to1 ((float) v), 0) + (unit.isEmpty() ? juce::String() : " " + unit);
            };
            valueFromTextFunction = [this] (const juce::String& t)
            {
                if (isSynced()) setPlain (syncParam, 0.0f);     // eine eingetippte Zahl heisst: zurueck auf "Free"
                return (double) ranged->convertFrom0to1 (ranged->getValueForText (t));
            };
            refreshLook();
            updateText();
        }

        ~ParamSlider() override
        {
            cancelPendingUpdate();
            for (auto* par : watched) par->removeListener (this);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { rightDown = true; showMenu(); return; }
            rightDown = false;
            if (isSynced())
            {
                syncDragging = true;
                dragStartPos = divisionPosition();
                return;
            }
            juce::Slider::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (rightDown) return;
            if (syncDragging)
            {
                const int steps = (int) std::floor ((float) (-e.getDistanceFromDragStartY() + e.getDistanceFromDragStartX()) / 14.0f);
                setDivisionPosition (dragStartPos + steps);
                return;
            }
            juce::Slider::mouseDrag (e);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (rightDown)    { rightDown = false; return; }
            if (syncDragging) { syncDragging = false; return; }
            juce::Slider::mouseUp (e);
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (isSynced()) { resetAll(); return; }
            juce::Slider::mouseDoubleClick (e);
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (isSynced())
            {
                if (w.deltaY != 0.0f) setDivisionPosition (divisionPosition() + (w.deltaY > 0.0f ? 1 : -1));
                return;
            }
            juce::Slider::mouseWheelMove (e, w);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            juce::String tag;
            for (int k = 0; k < 6; ++k)
                if (lfoDest[k] != nullptr && indexOf (lfoDest[k]) == destIndex)
                    tag << (tag.isEmpty() ? "" : " ") << "L" << (k + 1);
            if (tag.isEmpty()) return;
            g.setColour (kLfoTag);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText (tag, getLocalBounds().removeFromTop (12), juce::Justification::centredRight);
        }

    private:
        void watch (juce::RangedAudioParameter* par)
        {
            if (par == nullptr) return;
            par->addListener (this);
            watched.push_back (par);
        }
        void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override { refreshLook(); updateText(); repaint(); }

        bool isSynced() const { return syncParam != nullptr && indexOf (syncParam) > 0; }
        int divisionPosition() const
        {
            const int div = indexOf (divParam);
            for (int p = 0; p < Params::kNumDivs; ++p) if (Params::kDivOrder[p] == div) return p;
            return 0;
        }
        void setDivisionPosition (int pos)
        {
            pos = juce::jlimit (0, Params::kNumDivs - 1, pos);
            const float div = (float) Params::kDivOrder[pos];
            if (indexOf (divParam) != (int) div) setPlain (divParam, div);
        }
        juce::String syncText() const
        {
            const int mode = indexOf (syncParam);
            return Params::divisions()[juce::jlimit (0, Params::kNumDivs - 1, indexOf (divParam))]
                   + (mode == 2 ? " dot" : mode == 3 ? " trip" : "");
        }
        void refreshLook()
        {
            setColour (juce::Slider::rotarySliderFillColourId, isSynced() ? kSync : kAccent);
        }
        void resetAll()
        {
            setNormalised (ranged, ranged->getDefaultValue());
            if (timeInfo != nullptr)
            {
                setNormalised (syncParam, syncParam->getDefaultValue());
                setNormalised (divParam, divParam->getDefaultValue());
            }
        }

        void showMenu()
        {
            juce::PopupMenu menu;
            menu.addItem (1, "Reset to default");

            if (timeInfo != nullptr)
            {
                const int mode = indexOf (syncParam), div = indexOf (divParam);
                const auto names = Params::divisions();
                const auto unit = ranged->getLabel();
                juce::PopupMenu sync;
                sync.addItem (2000, "Free (" + unit + ")", true, mode == 0);
                const char* modeNames[] = { "Straight (on beat)", "Dotted", "Triplet" };
                for (int m = 1; m <= 3; ++m)
                {
                    juce::PopupMenu sub;
                    for (int pos = 0; pos < Params::kNumDivs; ++pos)
                    {
                        const int d = Params::kDivOrder[pos];
                        sub.addItem (2000 + m * 100 + d, names[d], true, mode == m && div == d);
                    }
                    sync.addSubMenu (modeNames[m - 1], sub, true, nullptr, mode == m);
                }
                menu.addSubMenu ("Tempo Sync", sync);
            }

            if (destIndex != Params::DestOff)
            {
                juce::PopupMenu connect;
                for (int k = 0; k < 6; ++k)
                    connect.addItem (3001 + k, "LFO " + juce::String (k + 1), true, indexOf (lfoDest[k]) == destIndex);
                menu.addSubMenu ("Connect to LFO", connect);
            }

            juce::Component::SafePointer<ParamSlider> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options(), [safe] (int result)
            {
                if (safe != nullptr && result != 0) safe->handleMenu (result);
            });
        }

        void handleMenu (int result)
        {
            if (result == 1) { resetAll(); return; }
            if (timeInfo != nullptr && result >= 2000 && result < 2400)
            {
                if (result == 2000) { setPlain (syncParam, 0.0f); return; }
                setPlain (syncParam, (float) ((result - 2000) / 100));
                setPlain (divParam, (float) ((result - 2000) % 100));
                return;
            }
            if (destIndex != Params::DestOff && result >= 3001 && result <= 3006)
            {
                auto* d = lfoDest[result - 3001];
                setPlain (d, indexOf (d) == destIndex ? 0.0f : (float) destIndex);   // nochmal waehlen = trennen
            }
        }

        juce::AudioProcessorValueTreeState& state;
        juce::RangedAudioParameter* ranged = nullptr;
        juce::RangedAudioParameter* syncParam = nullptr;
        juce::RangedAudioParameter* divParam = nullptr;
        juce::RangedAudioParameter* lfoDest[6] {};
        std::vector<juce::RangedAudioParameter*> watched;
        const Params::TimeParam* timeInfo = nullptr;
        int destIndex = 0;
        bool rightDown = false, syncDragging = false;
        int dragStartPos = 0;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    // Schalter / Auswahlfeld: Rechtsklick = Reset (und ein Rechtsklick schaltet nicht mehr um)
    class ResetToggle final : public juce::ToggleButton
    {
    public:
        ResetToggle (juce::RangedAudioParameter* p, const juce::String& name) : juce::ToggleButton (name), par (p) {}
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { swallow = true; showResetMenu (par); return; }
            swallow = false; juce::ToggleButton::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (! swallow) juce::ToggleButton::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (swallow) { swallow = false; return; }
            juce::ToggleButton::mouseUp (e);
        }
    private:
        juce::RangedAudioParameter* par;
        bool swallow = false;
    };

    class ResetCombo final : public juce::ComboBox
    {
    public:
        explicit ResetCombo (juce::RangedAudioParameter* p) : par (p) {}
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { swallow = true; showResetMenu (par); return; }
            swallow = false; juce::ComboBox::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (! swallow) juce::ComboBox::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (swallow) { swallow = false; return; }
            juce::ComboBox::mouseUp (e);
        }
    private:
        juce::RangedAudioParameter* par;
        bool swallow = false;
    };
}

//==============================================================================
ParamPanel::ParamPanel (juce::AudioProcessorValueTreeState& s, const juce::String& t, std::vector<juce::String> ids)
    : title (t)
{
    using A = juce::AudioProcessorValueTreeState;
    items.reserve (ids.size());

    for (auto& id : ids)
    {
        auto* par = s.getParameter (id);
        jassert (par != nullptr);
        if (par == nullptr) continue;

        Item it;
        if (dynamic_cast<juce::AudioParameterBool*> (par) != nullptr)
        {
            it.kind = 2;
            auto b = std::make_unique<ResetToggle> (par, par->getName (40));
            b->setColour (juce::ToggleButton::tickColourId, kAccent);
            b->setColour (juce::ToggleButton::textColourId, kText);
            attachments.push_back (std::make_shared<A::ButtonAttachment> (s, id, *b));
            it.comp = std::move (b);
        }
        else if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (par))
        {
            it.kind = 1;
            auto c = std::make_unique<ResetCombo> (par);
            c->addItemList (ch->choices, 1);
            attachments.push_back (std::make_shared<A::ComboBoxAttachment> (s, id, *c));
            it.comp = std::move (c);
        }
        else
        {
            it.kind = 0;
            it.comp = std::make_unique<ParamSlider> (s, id);
        }

        if (it.kind != 2)
        {
            it.label = std::make_unique<juce::Label>();
            it.label->setText (par->getName (40), juce::dontSendNotification);
            it.label->setJustificationType (juce::Justification::centred);
            it.label->setFont (juce::FontOptions (12.0f));
            it.label->setColour (juce::Label::textColourId, kText.withAlpha (0.8f));
            it.label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*it.label);
        }
        addAndMakeVisible (*it.comp);
        items.push_back (std::move (it));
    }
}

int ParamPanel::layoutFor (int width, bool apply)
{
    const int pad = 10, top = 28;
    int x = pad, y = top, rowH = 0;

    for (auto& it : items)
    {
        const int w = it.kind == 0 ? 84 : 130;
        const int h = it.kind == 0 ? 106 : 54;
        if (x + w > width - pad && x > pad) { x = pad; y += rowH; rowH = 0; }

        if (apply)
        {
            if (it.kind == 0)      { it.comp->setBounds (x, y, 84, 88);       it.label->setBounds (x, y + 88, 84, 16); }
            else if (it.kind == 1) { it.label->setBounds (x, y, w - 6, 16);   it.comp->setBounds (x, y + 18, w - 6, 26); }
            else                   { it.comp->setBounds (x, y + 14, w - 6, 26); }
        }
        x += w;
        rowH = juce::jmax (rowH, h);
    }
    return y + rowH + pad;
}

void ParamPanel::paint (juce::Graphics& g)
{
    g.setColour (kPanel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
    g.setColour (kAccent);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (title, 12, 4, getWidth() - 24, 20, juce::Justification::left);
}

//==============================================================================
WaveView::WaveView (GrainForgeProcessor& p, bool foley) : proc (p), isFoley (foley)
{
    addAndMakeVisible (loadBtn);
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (isFoley ? "Foley laden" : "Sample laden", juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        juce::Component::SafePointer<WaveView> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();
                                  if (safe != nullptr && f.existsAsFile())
                                      safe->proc.loadFileAsync (f, safe->isFoley, [safe] (bool) { if (safe != nullptr) safe->repaint(); });
                              });
    };
    startTimerHz (20);
}

void WaveView::resized() { loadBtn.setBounds (getWidth() - 76, 6, 70, 22); }

// Zeichnet nur neu, wenn sich etwas Sichtbares geaendert hat (spart CPU im Host)
void WaveView::timerCallback()
{
    if (! isShowing()) return;
    auto prm = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const std::array<float, 10> key { prm ("mode"), prm ("pos"), prm ("spray"), prm ("chops"), prm ("foleyStart"),
                                      prm ("autoChop"), prm ("autoChopMode"), prm ("autoChopAmount"),
                                      (float) proc.uiBpm.load(), dragOver ? 1.0f : 0.0f };
    const auto* d = (isFoley ? proc.foleySlot : proc.sampleSlot).get().get();
    const bool loading = proc.isLoading();
    if (key != lastKey || d != lastData || loading != lastLoading)
    {
        lastKey = key; lastData = d; lastLoading = loading;
        repaint();
    }
}

bool WaveView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg") return true;
    }
    return false;
}

void WaveView::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
    {
        const auto ext = juce::File (f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext == ".ogg")
        {
            juce::Component::SafePointer<WaveView> safe (this);
            proc.loadFileAsync (juce::File (f), isFoley, [safe] (bool) { if (safe != nullptr) safe->repaint(); });
            break;
        }
    }
    repaint();
}

void WaveView::rebuildPeaks()
{
    cachedW = getWidth();
    mn.assign ((size_t) juce::jmax (1, cachedW), 0.f);
    mx = mn;
    if (data == nullptr) return;
    const int n = data->buf.getNumSamples();
    const float* L = data->buf.getReadPointer (0);
    for (int x = 0; x < cachedW; ++x)
    {
        const int a = (int) ((int64_t) n * x / cachedW), b = juce::jmax (a + 1, (int) ((int64_t) n * (x + 1) / cachedW));
        const int step = juce::jmax (1, (b - a) / 256);
        float lo = 0.f, hi = 0.f;
        for (int i = a; i < b && i < n; i += step) { lo = juce::jmin (lo, L[i]); hi = juce::jmax (hi, L[i]); }
        mn[(size_t) x] = lo; mx[(size_t) x] = hi;
    }
}

void WaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff17231b));
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (dragOver ? kAccent : juce::Colour (0xff76644a));
    g.drawRoundedRectangle (b.reduced (1.0f), 8.0f, dragOver ? 2.0f : 1.0f);

    auto cur = (isFoley ? proc.foleySlot : proc.sampleSlot).get();
    if (cur != data) { data = cur; cachedW = 0; }

    if (data == nullptr)
    {
        g.setColour (kText.withAlpha (0.55f));
        g.setFont (juce::FontOptions (15.0f));
        g.drawText (proc.isLoading() ? "Lade ..."
                  : isFoley ? "Foley-Sound hierher ziehen (WAV, AIFF, FLAC, MP3, OGG)"
                            : "Sample oder One-Shot hierher ziehen (WAV, AIFF, FLAC, MP3, OGG)",
                    getLocalBounds(), juce::Justification::centred);
        return;
    }
    if (cachedW != getWidth()) rebuildPeaks();

    const float mid = b.getCentreY(), amp = b.getHeight() * 0.42f;
    g.setColour (kAccent.withAlpha (0.85f));
    for (int x = 0; x < cachedW; ++x)
        g.drawVerticalLine (x, mid - mx[(size_t) x] * amp - 0.5f, mid - mn[(size_t) x] * amp + 0.5f);

    auto prm = [this] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
    const float w = (float) getWidth();

    if (isFoley)
    {
        const float x = prm ("foleyStart") * w;
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawVerticalLine ((int) x, b.getY() + 4, b.getBottom() - 4);
    }
    else if (prm ("mode") > 0.5f)   // Chop-Modus: die tatsaechlichen Slices anzeigen (auch bei Autochop)
    {
        std::vector<float> bounds;
        proc.getSliceBoundaries (bounds);
        g.setFont (juce::FontOptions (11.0f));
        for (size_t i = 0; i < bounds.size(); ++i)
        {
            const float x = w * bounds[i];
            g.setColour (juce::Colours::white.withAlpha (0.45f));
            g.drawVerticalLine ((int) x, b.getY() + 4, b.getBottom() - 4);
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.drawText (juce::String ((int) i + 1), (int) x + 3, (int) b.getBottom() - 18, 24, 14, juce::Justification::left);
        }
    }
    else                            // Granular: Position + Spray-Bereich
    {
        const float pos = prm ("pos"), spray = prm ("spray");
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        const float a = juce::jmax (0.0f, pos - spray * 0.5f) * w, c = juce::jmin (1.0f, pos + spray * 0.5f) * w;
        g.fillRect (a, b.getY() + 2, c - a, b.getHeight() - 4);
        g.setColour (juce::Colours::white);
        g.drawVerticalLine ((int) (pos * w), b.getY() + 4, b.getBottom() - 4);
    }

    g.setColour (kText.withAlpha (0.7f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (data->name, 10, 6, getWidth() - 100, 18, juce::Justification::left);
}

//==============================================================================
GrainForgeEditor::GrainForgeEditor (GrainForgeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    auto& s = p.apvts;

    laf.setColour (juce::ResizableWindow::backgroundColourId, kBg);
    laf.setColour (juce::Slider::rotarySliderFillColourId, kAccent);
    laf.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff76644a));
    laf.setColour (juce::Slider::thumbColourId, juce::Colours::white);
    laf.setColour (juce::Slider::textBoxTextColourId, kText);
    laf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    laf.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff3b3428));
    laf.setColour (juce::ComboBox::textColourId, kText);
    laf.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff76644a));
    laf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3b3428));
    laf.setColour (juce::TextButton::textColourOffId, kText);
    laf.setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff292a20));
    laf.setColour (juce::PopupMenu::textColourId, kText);
    setLookAndFeel (&laf);

    // ---- Sample ----
    grainTab.addFixed (new WaveView (p, false), 210);
    grainTab.addPanel (new ParamPanel (s, "Grain Engine", { "mix", "pos", "size", "dens", "spray", "pitch", "pspray", "shape", "rev", "scan", "width" }));
    chopTab.addFixed (new WaveView (p, false), 210);
    chopTab.addPanel (new ParamPanel (s, "Chop Engine", { "chops", "autoChop", "autoChopMode", "autoChopAmount", "att", "dec", "sus", "rel", "oneshot", "rootNote", "keyTrack", "sampleBpm" }));
    grainTab.addPanel (new ParamPanel (s, "Sample Pitch / Timing", { "rootNote", "keyTrack", "sampleBpm", "stretchOn", "stretch", "att", "dec", "sus", "rel" }));

    // ---- Effects (wirken nur auf das Wet-Signal) ----
    effectsTab.addPanel (new ParamPanel (s, "Compressor / OTT Style", { "compOn", "compMode", "compThreshold", "compRatio", "compAttack", "compRelease", "compMakeup", "compGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Simple EQ", { "eqOn", "eqLow", "eqMid", "eqHigh", "eqGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Stutter", { "stutterOn", "stutterTime", "stutterMix", "stutterGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Distortion / Saturation", { "distOn", "distType", "distDrive", "distTone", "distOut", "distMix", "distGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Bitcrusher", { "crushOn", "crushBits", "crushRate", "crushLossy", "crushMix", "crushGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Spectral", { "specOn", "specGate", "specReduce", "specSmear", "specShift", "specMix", "specGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Phaser", { "phOn", "phRate", "phDepth", "phCentre", "phFb", "phMix", "phGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Flanger", { "flOn", "flRate", "flDepth", "flDelay", "flFb", "flMix", "flGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Delay", { "dlOn", "dlTime", "dlFb", "dlPing", "dlPitch", "dlFormant", "dlMix", "dlGain" }));
    effectsTab.addPanel (new ParamPanel (s, "Reverb", { "rvOn", "rvRoom", "rvSize", "rvDecay", "rvDamp", "rvPre", "rvMix", "rvGain" }));

    // ---- Texture ----
    textureTab.addFixed (new WaveView (p, true), 150);
    textureTab.addPanel (new ParamPanel (s, "Foley", { "foleyLvl", "foleyPitch", "foleyKey", "foleyStart", "att", "dec", "sus", "rel", "rootNote", "keyTrack", "sampleBpm" }));
    textureTab.addPanel (new ParamPanel (s, "Noise", { "noiseType", "noiseLvl", "noiseTone" }));

    // ---- Mod / Misc ----
    modTab.addPanel (new ParamPanel (s, "LFO 1", { "l1Shape", "l1Rate", "l1Amt", "l1Dest" }));
    modTab.addPanel (new ParamPanel (s, "LFO 2", { "l2Shape", "l2Rate", "l2Amt", "l2Dest" }));
    modTab.addPanel (new ParamPanel (s, "LFO 3", { "l3Shape", "l3Rate", "l3Amt", "l3Dest" }));
    modTab.addPanel (new ParamPanel (s, "LFO 4", { "l4Shape", "l4Rate", "l4Amt", "l4Dest" }));
    modTab.addPanel (new ParamPanel (s, "LFO 5", { "l5Shape", "l5Rate", "l5Amt", "l5Dest" }));
    modTab.addPanel (new ParamPanel (s, "LFO 6", { "l6Shape", "l6Rate", "l6Amt", "l6Dest" }));
    modTab.addPanel (new ParamPanel (s, "Misc", { "master", "vel" }));

    // ---- Filter ----
    filterTab.addPanel (new ParamPanel (s, "Filter 1", { "f1On", "f1Type", "f1Cut", "f1Res" }));
    filterTab.addPanel (new ParamPanel (s, "Filter 2", { "f2On", "f2Type", "f2Cut", "f2Res" }));
    filterTab.addPanel (new ParamPanel (s, "Routing", { "fRoute" }));

    const char* names[6] = { "Grain", "Chop", "Effects", "Texture", "LFOs / Misc", "Filter" };
    for (int i = 0; i < 6; ++i)
    {
        vp[i].setViewedComponent (stacks[i], false);
        vp[i].setScrollBarsShown (true, false);
        tabs.addTab (names[i], kBg, &vp[i], false);
    }
    tabs.setTabBarDepth (34);
    addAndMakeVisible (tabs);

    // Nur die Tabs "Grain" und "Chop" schalten die Engine um - alle anderen Tabs lassen den Modus unveraendert
    modeAttachment = std::make_unique<juce::ParameterAttachment> (*s.getParameter ("mode"), [this] (float v)
    {
        if (tabs.getCurrentTabIndex() <= 1)
            tabs.setCurrentTabIndex (v > 0.5f ? 1 : 0, false);
    });
    tabs.onTabChanged = [this] (int index)
    {
        if (index <= 1 && modeAttachment != nullptr)
            modeAttachment->setValueAsCompleteGesture (index == 1 ? 1.0f : 0.0f);
    };
    tabs.setCurrentTabIndex (p.apvts.getRawParameterValue ("mode")->load() > 0.5f ? 1 : 0, false);

    addAndMakeVisible (savePresetButton);
    addAndMakeVisible (loadPresetButton);

    auto presetDir = []
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("GrainForge").getChildFile ("Presets");
        dir.createDirectory();
        return dir;
    };
    savePresetButton.onClick = [this, presetDir]
    {
        presetChooser = std::make_unique<juce::FileChooser> ("Save GrainForge Preset", presetDir(), "*.gfpreset");
        juce::Component::SafePointer<GrainForgeEditor> safe (this);
        presetChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (safe != nullptr && file != juce::File())
                {
                    if (file.getFileExtension().isEmpty()) file = file.withFileExtension ("gfpreset");
                    safe->proc.savePreset (file);
                }
            });
    };
    loadPresetButton.onClick = [this, presetDir]
    {
        presetChooser = std::make_unique<juce::FileChooser> ("Load GrainForge Preset", presetDir(), "*.gfpreset");
        juce::Component::SafePointer<GrainForgeEditor> safe (this);
        presetChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (safe != nullptr && file.existsAsFile()) safe->proc.loadPreset (file);
            });
    };

    setResizeLimits (760, 480, 1500, 1100);
    setResizable (true, true);
    setSize (1040, 720);
}

GrainForgeEditor::~GrainForgeEditor() { setLookAndFeel (nullptr); }

void GrainForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kAccent);
    g.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    g.drawText ("GrainForge", 16, 6, 200, 28, juce::Justification::left);
    g.setColour (kText.withAlpha (0.45f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("v2.3", 130, 12, 50, 18, juce::Justification::left);
}

void GrainForgeEditor::resized()
{
    savePresetButton.setBounds (getWidth() - 230, 6, 105, 26);
    loadPresetButton.setBounds (getWidth() - 118, 6, 105, 26);
    tabs.setBounds (0, 40, getWidth(), getHeight() - 40);
    const int w = getWidth() - 12 - vp[0].getScrollBarThickness();
    for (auto* st : stacks)
        st->setSize (w, st->layoutFor (w));
}
