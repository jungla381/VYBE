#pragma once
#include "PluginProcessor.h"
#include "gui/CustomLookAndFeel.h"
#include "gui/GraphEditor.h"

// Curvas en directo: original (turquesa) y corregida (violeta).
class PitchScope : public juce::Component, public juce::SettableTooltipClient
{
public:
    void push (const vybe::Frame& f);
    void paint (juce::Graphics&) override;
private:
    static constexpr int kPoints = 600;
    std::array<float, kPoints> in {}, out {};
    int head = 0, filled = 0;
    float centre = 60.0f;
};

// Selector de las 12 notas con forma de teclado.
class NoteSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit NoteSelector (VybeAudioProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int activeNote = -1;
private:
    juce::Rectangle<float> keyBounds (int pc) const;
    VybeAudioProcessor& processor;
};

struct Knob : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title,
          const juce::String& tip, const juce::String& suffix);
    void resized() override;
    juce::Label label;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Todo el contenido se diseña a 1120 x 720 y se escala de forma vectorial.
class MainView : public juce::Component, private juce::Timer
{
public:
    static constexpr int kWidth = 1120, kHeight = 720;
    explicit MainView (VybeAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void showTab (int);
private:
    void timerCallback() override;
    juce::ComboBox& combo (juce::ComboBox&, const juce::String& id, const juce::String& tip);
    void toggle (juce::Button&, const juce::String& id, const juce::String& tip);
    void button (juce::Button&, const juce::String& tip, std::function<void()>);

    VybeAudioProcessor& processor;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboLinks;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonLinks;

    juce::ComboBox presetBox, modeBox, keyBox, scaleBox;
    juce::TextButton a { "A" }, b { "B" }, copy { "A>B" }, listen { "ORIGINAL" }, save { "GUARDAR" }, load { "ABRIR" };
    std::array<juce::TextButton, 4> tabs;
    juce::TextButton detect { "DETECTAR TONO" }, apply { "APLICAR" }, midi { "MIDI" }, preserve { "FORMANTES" };
    juce::Label keyResult;
    PitchScope scope;
    NoteSelector noteSelector;
    juce::OwnedArray<Knob> autoKnobs, vibratoKnobs, harmonyKnobs;
    std::array<juce::TextButton, 4> voiceOn;

    GraphEditor graph;
    juce::TextButton capture { "CAPTURAR" }, selectTool { "SELECCIONAR" }, drawTool { "DIBUJAR" }, eraseTool { "BORRAR" },
        undo { "DESHACER" }, redo { "REHACER" }, correct { "CORREGIR" }, revert { "RESTAURAR" }, graphOn { "ACTIVO" },
        zoomIn { "+" }, zoomOut { "-" }, clear { "VACIAR" };
    juce::Slider vibratoEdit, transitionEdit;
    juce::Label vibratoLabel, transitionLabel;

    std::unique_ptr<juce::FileChooser> chooser;
    int tab = 0;
    float inLevel = 0, outLevel = 0, note = -1, cents = 0;
};

class VybeAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit VybeAudioProcessorEditor (VybeAudioProcessor&);
    ~VybeAudioProcessorEditor() override;
    void resized() override;
    MainView& getView() { return *view; }
private:
    CustomLookAndFeel look;
    std::unique_ptr<MainView> view;
    std::unique_ptr<juce::TooltipWindow> tooltips;
};
