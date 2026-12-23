#pragma once
#include "CustomLookAndFeel.h"
#include "../GraphData.h"
#include <deque>
#include <set>

// Piano roll de afinación manual sobre el audio analizado.
class GraphEditor : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Tool { select, draw, erase };

    GraphEditor (GraphData& data, std::function<uint16_t()> scaleMask);
    void setTool (Tool t) { tool = t; }
    void undo();
    void redo();
    void correctSelection();                  // lleva las notas elegidas a la escala
    void resetSelection();                    // borra la edición de las notas elegidas
    void selectAll();
    void setVibrato (float amount)     { vibrato = amount; reapply(); }
    void setTransition (float seconds) { transition = seconds; reapply(); }
    void zoom (float horizontal, float vertical);
    void refresh (double playheadSeconds);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Note { int start, end; float mean; };
    using Snapshot = std::vector<float>;

    void segment();
    void pushUndo();
    void restore (const Snapshot&);
    Snapshot snapshot() const;
    void write (const Note&, float targetCentre);
    float editedCentre (const Note&) const;
    void reapply();
    int noteAt (juce::Point<float>) const;
    juce::Rectangle<float> boundsOf (const Note&) const;
    float xFor (int slot) const   { return keys + (float) ((slot * GraphData::kStep - viewStart) * pps); }
    float yFor (float midi) const { return (topMidi - midi) * pxPerSemi; }
    int slotAt (float x) const    { return juce::jlimit (0, GraphData::kSlots - 1, (int) ((viewStart + (x - keys) / pps) / GraphData::kStep)); }
    float midiAt (float y) const  { return topMidi - y / pxPerSemi; }

    GraphData& data;
    std::function<uint16_t()> mask;
    Tool tool = Tool::select;
    std::vector<Note> notes;
    std::set<int> selected;                   // identificadas por su primer punto
    std::deque<Snapshot> undoStack, redoStack;
    std::vector<float> dragStartCentres;
    juce::Rectangle<float> lasso;
    bool moving = false;
    int lastSlot = -1;
    float lastMidi = 0.0f;
    double viewStart = 0.0, pps = 120.0, playhead = 0.0;
    float topMidi = 76.0f, pxPerSemi = 14.0f, vibrato = 1.0f;
    float transition = 0.04f;
    static constexpr float keys = 44.0f;
};
