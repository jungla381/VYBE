#include "GraphEditor.h"
#include "../dsp/ScaleEngine.h"

GraphEditor::GraphEditor (GraphData& d, std::function<uint16_t()> m) : data (d), mask (std::move (m))
{
    setWantsKeyboardFocus (true);
    setTooltip ("Clic: seleccionar (Mayus suma). Arrastrar: mover (Alt = libre). Doble clic: ajustar a la escala.");
}

// Divide la curva detectada en notas/sílabas: corta en silencios y saltos de tono.
void GraphEditor::segment()
{
    notes.clear();
    const int n = data.length.load();
    int start = -1; float sum = 0.0f; int count = 0;
    auto close = [&] (int end)
    {
        if (start >= 0 && end - start >= 6) notes.push_back ({ start, end, sum / (float) count });
        start = -1; sum = 0.0f; count = 0;
    };
    for (int i = 0; i < n; ++i)
    {
        const float v = data.detected[(size_t) i].load();
        if (v < 0.0f) { close (i); continue; }
        if (start >= 0 && std::abs (v - sum / (float) count) > 0.8f) close (i);
        if (start < 0) start = i;
        sum += v; ++count;
    }
    close (n);
}

void GraphEditor::refresh (double seconds)
{
    const bool moved = std::abs (seconds - playhead) > 0.001;
    playhead = seconds;
    if (! isMouseButtonDown())
    {
        const double span = (getWidth() - keys) / pps;
        if (moved && (seconds < viewStart || seconds > viewStart + span * 0.9))
            viewStart = juce::jmax (0.0, seconds - span * 0.1);
        segment();
    }
    repaint();
}

GraphEditor::Snapshot GraphEditor::snapshot() const
{
    Snapshot s ((size_t) data.length.load());
    for (size_t i = 0; i < s.size(); ++i) s[i] = data.edited[i].load();
    return s;
}

void GraphEditor::pushUndo()
{
    undoStack.push_back (snapshot());
    if (undoStack.size() > 50) undoStack.pop_front();
    redoStack.clear();
}

void GraphEditor::restore (const Snapshot& s)
{
    const int n = juce::jmax ((int) s.size(), data.length.load());
    for (int i = 0; i < n; ++i) data.edited[(size_t) i] = i < (int) s.size() ? s[(size_t) i] : -1.0f;
    repaint();
}

void GraphEditor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (snapshot());
    restore (undoStack.back()); undoStack.pop_back();
}

void GraphEditor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (snapshot());
    restore (redoStack.back()); redoStack.pop_back();
}

// Escribe la curva objetivo de una nota: centro nuevo + vibrato original escalado,
// con una transición suave desde la nota anterior.
void GraphEditor::write (const Note& note, float centre)
{
    const int fade = (int) (transition / (float) GraphData::kStep);
    const float before = note.start > 0 ? data.edited[(size_t) note.start - 1].load() : -1.0f;
    for (int i = note.start; i < note.end; ++i)
    {
        const float det = data.detected[(size_t) i].load();
        float v = centre + (det >= 0.0f ? (det - note.mean) * vibrato : 0.0f);
        const int k = i - note.start;
        if (before >= 0.0f && k < fade) v = before + (v - before) * (float) (k + 1) / (float) (fade + 1);
        data.edited[(size_t) i] = v;
    }
}

float GraphEditor::editedCentre (const Note& n) const
{
    const float v = data.edited[(size_t) (n.start + n.end) / 2].load();
    if (v < 0.0f) return n.mean;
    const float det = data.detected[(size_t) (n.start + n.end) / 2].load();
    return v - (det - n.mean) * vibrato;
}

void GraphEditor::reapply()
{
    for (auto& n : notes)
        if (selected.count (n.start) && data.edited[(size_t) (n.start + n.end) / 2].load() >= 0.0f)
            write (n, std::round (editedCentre (n) * 100.0f) / 100.0f);
    repaint();
}

void GraphEditor::correctSelection()
{
    if (selected.empty()) return;
    pushUndo();
    for (auto& n : notes)
        if (selected.count (n.start)) write (n, vybe::ScaleEngine::nearest (n.mean, mask(), -1000.0f, 0.0f));
    repaint();
}

void GraphEditor::resetSelection()
{
    if (selected.empty()) return;
    pushUndo();
    for (auto& n : notes)
        if (selected.count (n.start))
            for (int i = n.start; i < n.end; ++i) data.edited[(size_t) i] = -1.0f;
    repaint();
}

void GraphEditor::selectAll()
{
    selected.clear();
    for (auto& n : notes) selected.insert (n.start);
    repaint();
}

void GraphEditor::zoom (float h, float v)
{
    pps = juce::jlimit (15.0, 900.0, pps * h);
    const float centre = midiAt (getHeight() * 0.5f);
    pxPerSemi = juce::jlimit (6.0f, 60.0f, pxPerSemi * v);
    topMidi = centre + getHeight() * 0.5f / pxPerSemi;
    repaint();
}

juce::Rectangle<float> GraphEditor::boundsOf (const Note& n) const
{
    const float centre = editedCentre (n);
    return { xFor (n.start), yFor (centre) - pxPerSemi * 0.5f, xFor (n.end) - xFor (n.start), pxPerSemi };
}

int GraphEditor::noteAt (juce::Point<float> p) const
{
    for (int i = 0; i < (int) notes.size(); ++i)
        if (boundsOf (notes[(size_t) i]).expanded (0, 3).contains (p)) return i;
    return -1;
}

void GraphEditor::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    lasso = {}; moving = false; lastSlot = -1;
    if (tool != Tool::select) { pushUndo(); mouseDrag (e); return; }
    const int hit = noteAt (e.position);
    if (hit < 0) { if (! e.mods.isShiftDown()) selected.clear(); repaint(); return; }
    const int id = notes[(size_t) hit].start;
    if (e.mods.isShiftDown() && selected.count (id)) { selected.erase (id); repaint(); return; }
    if (! e.mods.isShiftDown() && ! selected.count (id)) selected.clear();
    selected.insert (id);
    moving = true;
    dragStartCentres.clear();
    for (auto& n : notes) dragStartCentres.push_back (editedCentre (n));
    repaint();
}

void GraphEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (tool == Tool::select)
    {
        if (moving)
        {
            if (e.getDistanceFromDragStart() < 3) return;
            if (! e.mouseWasDraggedSinceMouseDown()) return;
            if (lastSlot < 0) { pushUndo(); lastSlot = 0; }
            float delta = -(float) e.getDistanceFromDragStartY() / pxPerSemi;
            for (size_t i = 0; i < notes.size() && i < dragStartCentres.size(); ++i)
                if (selected.count (notes[i].start))
                {
                    float target = dragStartCentres[i] + delta;
                    if (! e.mods.isAltDown()) target = std::round (target);
                    write (notes[i], target);
                }
        }
        else
        {
            lasso = juce::Rectangle<float> (e.getMouseDownPosition().toFloat(), e.position);
            selected.clear();
            for (auto& n : notes) if (lasso.intersects (boundsOf (n))) selected.insert (n.start);
        }
    }
    else
    {
        const int slot = slotAt (e.position.x);
        const float midi = juce::jlimit (24.0f, 96.0f, midiAt (e.position.y));
        const int from = lastSlot < 0 ? slot : lastSlot;
        const float fromMidi = lastSlot < 0 ? midi : lastMidi;
        for (int i = juce::jmin (from, slot); i <= juce::jmax (from, slot); ++i)
        {
            const float a = slot == from ? 1.0f : (float) (i - from) / (float) (slot - from);
            data.edited[(size_t) i] = tool == Tool::erase ? -1.0f : fromMidi + a * (midi - fromMidi);
        }
        if (tool == Tool::draw && juce::jmax (from, slot) >= data.length.load())
            data.length = juce::jmax (from, slot) + 1;
        lastSlot = slot; lastMidi = midi;
    }
    repaint();
}

void GraphEditor::mouseUp (const juce::MouseEvent&) { lasso = {}; moving = false; repaint(); }

void GraphEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int hit = noteAt (e.position);
    if (hit < 0 || tool != Tool::select) return;
    selected = { notes[(size_t) hit].start };
    correctSelection();
}

void GraphEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown())  { zoom (std::pow (2.0f, w.deltaY), 1.0f); return; }
    if (e.mods.isAltDown())      { zoom (1.0f, std::pow (2.0f, w.deltaY)); return; }
    const float horizontal = e.mods.isShiftDown() ? (w.deltaY + w.deltaX) : w.deltaX;
    viewStart = juce::jmax (0.0, viewStart - horizontal * 300.0 / pps);
    if (! e.mods.isShiftDown()) topMidi = juce::jlimit (48.0f, 96.0f, topMidi + w.deltaY * 8.0f);
    repaint();
}

bool GraphEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { undo(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)) { redo(); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { selectAll(); return true; }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { resetSelection(); return true; }
    return false;
}

void GraphEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    const int length = data.length.load();
    for (int m = (int) midiAt ((float) getHeight()) - 1; m <= (int) topMidi + 1; ++m)
    {
        const int pc = ((m % 12) + 12) % 12;
        const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        const juce::Rectangle<float> row (keys, yFor ((float) m + 0.5f), getWidth() - keys, pxPerSemi);
        g.setColour (black ? theme::background : theme::panel);
        g.fillRect (row);
        if ((mask() >> pc) & 1) { g.setColour (theme::violet.withAlpha (0.06f)); g.fillRect (row); }
        g.setColour (theme::line.withAlpha (0.5f));
        g.drawHorizontalLine ((int) row.getBottom(), keys, (float) getWidth());
        g.setColour (black ? juce::Colour (0xff050507) : juce::Colour (0xffcfd2dc));
        g.fillRect (0.0f, row.getY(), keys - 2.0f, pxPerSemi - 1.0f);
        if (pc == 0)
        {
            g.setColour (theme::background);
            g.setFont (theme::font (10.0f, true));
            g.drawText ("C" + juce::String (m / 12 - 1), 2, (int) row.getY(), (int) keys - 6, (int) pxPerSemi, juce::Justification::centredRight);
        }
    }

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion ((int) keys, 0, getWidth() - (int) keys, getHeight());
    g.setFont (theme::font (10.0f));
    for (int s = (int) viewStart; s <= (int) (viewStart + getWidth() / pps) + 1; ++s)
    {
        const float x = xFor ((int) (s / GraphData::kStep));
        g.setColour (theme::line.withAlpha (0.6f));
        g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
        g.setColour (theme::dim);
        g.drawText (juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2), (int) x + 3, 2, 40, 12, juce::Justification::left);
    }

    for (auto& n : notes)
    {
        const auto r = boundsOf (n);
        if (r.getRight() < keys || r.getX() > getWidth()) continue;
        const bool sel = selected.count (n.start) > 0;
        g.setColour ((sel ? theme::violet : theme::turquoise).withAlpha (sel ? 0.55f : 0.2f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (sel ? juce::Colours::white : theme::turquoise.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    auto curve = [&] (const std::vector<std::atomic<float>>& src, juce::Colour colour, float width)
    {
        juce::Path p; bool open = false;
        const int first = slotAt (keys), last = juce::jmin (length, slotAt ((float) getWidth()) + 2);
        for (int i = first; i < last; ++i)
        {
            const float v = src[(size_t) i].load();
            if (v < 0.0f) { open = false; continue; }
            if (open) p.lineTo (xFor (i), yFor (v)); else p.startNewSubPath (xFor (i), yFor (v));
            open = true;
        }
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    curve (data.detected, theme::turquoise, 1.5f);
    curve (data.edited, theme::violet.brighter (0.3f), 2.5f);

    g.setColour (juce::Colours::white.withAlpha (0.7f));
    g.drawVerticalLine ((int) xFor ((int) (playhead / GraphData::kStep)), 0.0f, (float) getHeight());
    if (! lasso.isEmpty()) { g.setColour (theme::violet); g.drawRect (lasso, 1.0f); }
    if (length == 0)
    {
        g.setColour (theme::dim);
        g.setFont (theme::font (15.0f));
        g.drawFittedText ("Pulsa CAPTURAR y reproduce la voz en el DAW.\nDespues edita las notas y vuelve a reproducir para oir el resultado.",
                          getLocalBounds().reduced (60), juce::Justification::centred, 3);
    }
}
