#include "PluginEditor.h"
#include "Parameters.h"

void PitchScope::push (const vybe::Frame& f)
{
    in[(size_t) head] = f.inputMidi;
    out[(size_t) head] = f.outputMidi;
    head = (head + 1) % kPoints;
    filled = juce::jmin (filled + 1, kPoints);
    if (f.inputMidi >= 0.0f) centre += 0.02f * (f.inputMidi - centre);
}

void PitchScope::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (theme::background);
    g.fillRoundedRectangle (r, 10.0f);
    const float semi = r.getHeight() / 9.0f;
    auto y = [&] (float m) { return r.getCentreY() - (m - centre) * semi; };
    g.setFont (theme::font (11.0f));
    for (int m = (int) centre - 5; m <= (int) centre + 5; ++m)
    {
        if (y ((float) m) < 6 || y ((float) m) > r.getBottom() - 6) continue;
        g.setColour (theme::line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) y ((float) m), 34.0f, r.getRight() - 4);
        g.setColour (theme::dim);
        g.drawText (noteNames()[((m % 12) + 12) % 12] + juce::String (m / 12 - 1), 6, (int) y ((float) m) - 7, 30, 14, juce::Justification::left);
    }
    auto curve = [&] (const std::array<float, kPoints>& data, juce::Colour c)
    {
        juce::Path p; bool open = false;
        for (int i = 0; i < filled; ++i)
        {
            const float v = data[(size_t) ((head - filled + i + kPoints) % kPoints)];
            const float x = 36.0f + (r.getWidth() - 40.0f) * (float) (i + kPoints - filled) / (float) (kPoints - 1);
            const float py = y (v);
            if (v < 0.0f || py < 2 || py > r.getBottom() - 2) { open = false; continue; }
            if (open) p.lineTo (x, py); else p.startNewSubPath (x, py);
            open = true;
        }
        g.setColour (c.withAlpha (0.18f));
        g.strokePath (p, juce::PathStrokeType (7.0f));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    };
    curve (in, theme::turquoise);
    curve (out, theme::violet);
    g.setFont (theme::font (11.0f, true));
    g.setColour (theme::turquoise); g.drawText ("ORIGINAL", getWidth() - 180, 8, 80, 14, juce::Justification::right);
    g.setColour (theme::violet);    g.drawText ("CORREGIDA", getWidth() - 95, 8, 80, 14, juce::Justification::right);
    g.setColour (theme::line);
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
}

juce::Rectangle<float> NoteSelector::keyBounds (int pc) const
{
    static const int whites[] = { 0, 2, 4, 5, 7, 9, 11 };
    const float w = (float) getWidth() / 7.0f;
    for (int i = 0; i < 7; ++i)
        if (whites[i] == pc) return { i * w + 1, 0, w - 2, (float) getHeight() };
    for (int i = 0; i < 7; ++i)
        if (whites[i] == pc - 1) return { (i + 1) * w - w * 0.3f, 0, w * 0.6f, getHeight() * 0.6f };
    return {};
}

void NoteSelector::paint (juce::Graphics& g)
{
    const auto mask = processor.currentScaleMask();
    for (bool black : { false, true })
        for (int pc = 0; pc < 12; ++pc)
        {
            const bool isBlack = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            if (isBlack != black) continue;
            auto r = keyBounds (pc);
            const bool on = (mask >> pc) & 1;
            auto colour = on ? (black ? theme::violet.darker (0.3f) : theme::violet)
                             : (black ? juce::Colour (0xff08080b) : theme::panelHi);
            if (pc == activeNote) colour = theme::turquoise;
            g.setColour (colour);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (theme::background);
            g.drawRoundedRectangle (r, 4.0f, 1.5f);
            g.setColour (pc == activeNote ? theme::background : on ? juce::Colours::white : theme::dim);
            g.setFont (theme::font (11.0f, true));
            g.drawText (noteNames()[pc], r.removeFromBottom (18.0f), juce::Justification::centred);
        }
}

void NoteSelector::mouseDown (const juce::MouseEvent& e)
{
    for (int pc : { 1, 3, 6, 8, 10, 0, 2, 4, 5, 7, 9, 11 })     // negras primero: están encima
        if (keyBounds (pc).contains (e.position)) { processor.toggleNote (pc); repaint(); return; }
}

Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& id, const juce::String& title,
            const juce::String& tip, const juce::String& suffix)
{
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (theme::font (11.0f, true));
    label.setColour (juce::Label::textColourId, theme::dim);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
    slider.setTooltip (tip);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    slider.textFromValueFunction = [suffix] (double v)
    { return juce::String (v, std::abs (v - std::round (v)) < 0.05 ? 0 : 1) + suffix; };
    slider.updateText();
    addAndMakeVisible (label);
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (16));
    slider.setBounds (r);
}

juce::ComboBox& MainView::combo (juce::ComboBox& box, const juce::String& id, const juce::String& tip)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (id)))
        box.addItemList (p->choices, 1);
    box.setTooltip (tip);
    comboLinks.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (processor.apvts, id, box));
    addAndMakeVisible (box);
    return box;
}

void MainView::toggle (juce::Button& btn, const juce::String& id, const juce::String& tip)
{
    btn.setClickingTogglesState (true);
    btn.setTooltip (tip);
    buttonLinks.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (processor.apvts, id, btn));
    addAndMakeVisible (btn);
}

void MainView::button (juce::Button& btn, const juce::String& tip, std::function<void()> action)
{
    btn.setTooltip (tip);
    btn.onClick = std::move (action);
    addAndMakeVisible (btn);
}

MainView::MainView (VybeAudioProcessor& p)
    : processor (p), noteSelector (p), graph (p.graph, [&p] { return p.currentScaleMask(); })
{
    presetBox.addItemList (PresetManager::factoryNames(), 1);
    presetBox.setSelectedItemIndex (processor.presets.getCurrent(), juce::dontSendNotification);
    presetBox.setTooltip ("Presets de fabrica. No cambian la tonalidad ni la escala.");
    presetBox.onChange = [this] { processor.presets.applyFactory (presetBox.getSelectedItemIndex()); };
    addAndMakeVisible (presetBox);

    button (a, "Configuracion A", [this] { processor.selectAB (0); });
    button (b, "Configuracion B", [this] { processor.selectAB (1); });
    button (copy, "Copia la configuracion actual en la otra ranura", [this] { processor.copyToOtherSlot(); });
    toggle (listen, "listen", "Escuchar la senal original, sincronizada con la procesada");
    button (save, "Guardar un preset propio", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Guardar preset", juce::File(), "*.vybepreset");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& c)
                              { if (c.getResult() != juce::File()) processor.presets.saveToFile (c.getResult().withFileExtension ("vybepreset")); });
    });
    button (load, "Abrir un preset propio", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Abrir preset", juce::File(), "*.vybepreset");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c)
                              { if (c.getResult().existsAsFile()) processor.presets.loadFromFile (c.getResult()); });
    });

    const char* names[] = { "AUTO", "GRAPH", "ARMONIAS", "VIBRATO" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        button (tabs[(size_t) i], "Vista " + juce::String (names[i]), [this, i] { showTab (i); });
    }
    combo (modeBox, "mode", "Natural, Creativo o Baja latencia (voces desde 140 Hz). Cambiar en pausa.");
    combo (keyBox, "key", "Tonalidad");
    combo (scaleBox, "scale", "Escala o modo");

    button (detect, "Analiza la voz para estimar la tonalidad. Reproduce al menos 10 segundos.", [this]
    {
        if (processor.detectingKey) processor.detectingKey = false; else processor.startKeyDetection();
    });
    button (apply, "Usa la tonalidad detectada", [this] { if (processor.keyConfidence > 0.0f) processor.applyDetectedKey(); });
    toggle (midi, "midi", "Las notas MIDI mantenidas marcan las notas objetivo");
    toggle (preserve, "preserve", "Conserva el timbre al cambiar el tono");
    keyResult.setFont (theme::font (13.0f));
    addAndMakeVisible (keyResult);
    scope.setTooltip ("Afinacion en directo: original y corregida");
    noteSelector.setTooltip ("Activa o desactiva notas (pasa a escala personalizada). En turquesa, la nota actual.");
    addAndMakeVisible (scope);
    addAndMakeVisible (noteSelector);

    struct K { const char* id, * title, * tip, * suffix; };
    const K knobs[] = {
        { "retune", "RETUNE SPEED", "Tiempo de correccion. 0 ms = efecto robotico", " ms" },
        { "humanize", "HUMANIZE", "Suaviza la correccion en notas largas", " %" },
        { "flex", "FLEX TUNE", "Respeta las desviaciones expresivas amplias", " %" },
        { "amount", "AMOUNT", "Intensidad de la correccion", " %" },
        { "tracking", "TRACKING", "Sensibilidad del detector. Bajalo si hay ruido", " %" },
        { "formant", "FORMANT", "Desplaza el timbre sin cambiar la nota", " st" },
        { "transpose", "TRANSPOSE", "Transposicion en semitonos", " st" },
        { "natvib", "NAT. VIBRATO", "Cuanto vibrato original se conserva (con Retune lento)", " %" },
        { "detune", "DETUNE", "Calibracion de la referencia respecto a La = 440 Hz", " c" },
        { "mix", "MIX", "Mezcla original / procesada, compensada en latencia", " %" } };
    for (auto& k : knobs)
        addAndMakeVisible (autoKnobs.add (new Knob (processor.apvts, k.id, k.title, k.tip, k.suffix)));

    const K vib[] = { { "vibRate", "VELOCIDAD", "Frecuencia del vibrato generado", " Hz" },
                      { "vibDepth", "PROFUNDIDAD", "Amplitud del vibrato generado", " c" },
                      { "vibDelay", "RETARDO", "Tiempo desde el inicio de la nota", " ms" } };
    for (auto& k : vib)
        addChildComponent (vibratoKnobs.add (new Knob (processor.apvts, k.id, k.title, k.tip, k.suffix)));

    for (int v = 0; v < 4; ++v)
    {
        voiceOn[(size_t) v].setButtonText ("VOZ " + juce::String (v + 1));
        toggle (voiceOn[(size_t) v], ids::harmony (v, "on"), "Activa esta voz");
        const K h[] = { { "int", "INTERVALO", "Grados de la escala: 2 = 3a arriba, 4 = 5a, -7 = octava abajo (en escalas de 7 notas)", "" },
                        { "cents", "AFINACION", "Ajuste fino de la voz", " c" },
                        { "gain", "VOLUMEN", "Nivel de la voz", " dB" },
                        { "pan", "PAN", "Izquierda (-) / derecha (+)", "" } };
        for (auto& k : h)
            addChildComponent (harmonyKnobs.add (new Knob (processor.apvts, ids::harmony (v, k.id), k.title, k.tip, k.suffix)));
    }

    addChildComponent (graph);
    button (capture, "Graba la afinacion detectada mientras el DAW reproduce", [this] { processor.capturing = ! processor.capturing.load(); });
    button (selectTool, "Seleccionar y mover notas", [this] { graph.setTool (GraphEditor::Tool::select); selectTool.setToggleState (true, juce::dontSendNotification); });
    button (drawTool, "Dibujar la curva de afinacion", [this] { graph.setTool (GraphEditor::Tool::draw); drawTool.setToggleState (true, juce::dontSendNotification); });
    button (eraseTool, "Borrar la curva editada", [this] { graph.setTool (GraphEditor::Tool::erase); eraseTool.setToggleState (true, juce::dontSendNotification); });
    for (auto* t : { &selectTool, &drawTool, &eraseTool }) { t->setRadioGroupId (1); t->setClickingTogglesState (true); }
    selectTool.setToggleState (true, juce::dontSendNotification);
    button (undo, "Deshacer (Cmd/Ctrl+Z)", [this] { graph.undo(); });
    button (redo, "Rehacer (Cmd/Ctrl+Mayus+Z)", [this] { graph.redo(); });
    button (correct, "Lleva la seleccion a la nota de la escala", [this] { graph.correctSelection(); });
    button (revert, "Quita la edicion de la seleccion", [this] { graph.resetSelection(); });
    toggle (graphOn, "graph", "Aplica las ediciones durante la reproduccion");
    button (zoomIn, "Acercar", [this] { graph.zoom (1.4f, 1.15f); });
    button (zoomOut, "Alejar", [this] { graph.zoom (1.0f / 1.4f, 1.0f / 1.15f); });
    button (clear, "Borra la captura y todas las ediciones", [this] { processor.graph.clear(); });

    auto slider = [this] (juce::Slider& s, juce::Label& l, const juce::String& title, double max, double value,
                          const juce::String& suffix, const juce::String& tip)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 18);
        s.setRange (0.0, max, 1.0);
        s.setValue (value, juce::dontSendNotification);
        s.setTextValueSuffix (suffix);
        s.setTooltip (tip);
        l.setText (title, juce::dontSendNotification);
        l.setFont (theme::font (11.0f, true));
        addChildComponent (s);
        addChildComponent (l);
    };
    slider (vibratoEdit, vibratoLabel, "VIBRATO DE NOTA", 200.0, 100.0, " %", "Vibrato de las notas seleccionadas ya editadas");
    slider (transitionEdit, transitionLabel, "TRANSICION", 300.0, 40.0, " ms", "Enlace con la nota anterior");
    vibratoEdit.onValueChange = [this] { graph.setVibrato ((float) vibratoEdit.getValue() / 100.0f); };
    transitionEdit.onValueChange = [this] { graph.setTransition ((float) transitionEdit.getValue() / 1000.0f); };

    setSize (kWidth, kHeight);
    showTab (0);
    startTimerHz (30);
}

void MainView::showTab (int t)
{
    tab = t;
    for (int i = 0; i < 4; ++i) tabs[(size_t) i].setToggleState (i == t, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &keyBox, &scaleBox, &detect, &apply, &midi, &preserve, &keyResult, &scope, &noteSelector })
        c->setVisible (t == 0);
    for (int i=0;i<autoKnobs.size();++i) autoKnobs[i]->setVisible(t==0 && i<3);
    for (auto* c : std::initializer_list<juce::Component*> { &graph, &capture, &selectTool, &drawTool, &eraseTool, &undo, &redo, &correct,
                                                             &revert, &graphOn, &zoomIn, &zoomOut, &clear, &vibratoEdit, &transitionEdit,
                                                             &vibratoLabel, &transitionLabel })
        c->setVisible (t == 1);
    for (auto* k : harmonyKnobs) k->setVisible (t == 2);
    for (auto& v : voiceOn) v.setVisible (t == 2);
    for (auto* k : vibratoKnobs) k->setVisible (t == 3);
    repaint();
}

void MainView::resized()
{
    presetBox.setBounds (330, 18, 220, 30);
    save.setBounds (558, 18, 78, 30); load.setBounds (640, 18, 64, 30);
    a.setBounds (740, 18, 36, 30); b.setBounds (780, 18, 36, 30); copy.setBounds (820, 18, 48, 30);
    copy.setButtonText (processor.getABSlot() == 0 ? "A>B" : "B>A");
    listen.setBounds (980, 18, 120, 30);
    for (int i = 0; i < 4; ++i) tabs[(size_t) i].setBounds (20 + i * 124, 72, 118, 30);
    modeBox.setBounds (940, 72, 160, 30);

    keyBox.setBounds (20, 118, 80, 30); scaleBox.setBounds (108, 118, 180, 30);
    detect.setBounds (300, 118, 140, 30); keyResult.setBounds (448, 118, 250, 30); apply.setBounds (700, 118, 90, 30);
    midi.setBounds (900, 118, 70, 30); preserve.setBounds (980, 118, 120, 30);
    scope.setBounds (20, 158, 850, 230);
    noteSelector.setBounds (20, 398, 850, 86);
    // Retune destacado; el resto en dos filas.
    autoKnobs[0]->setBounds(160, 495, 220, 160);
    autoKnobs[2]->setBounds(450, 495, 220, 160);
    autoKnobs[1]->setBounds(740, 495, 220, 160);

    int x = 20;
    auto place = [&x] (juce::Component& c, int w) { c.setBounds (x, 114, w, 28); x += w + 6; };
    place (capture, 100); x += 8; place (selectTool, 108); place (drawTool, 82); place (eraseTool, 78); x += 8;
    place (undo, 90); place (redo, 82); x += 8; place (correct, 92); place (revert, 100); x += 8;
    place (graphOn, 70); place (zoomOut, 30); place (zoomIn, 30);
    graph.setBounds (20, 150, 1080, 456);
    vibratoLabel.setBounds (20, 616, 120, 26); vibratoEdit.setBounds (140, 616, 300, 26);
    transitionLabel.setBounds (470, 616, 90, 26); transitionEdit.setBounds (560, 616, 300, 26);
    clear.setBounds (1010, 615, 90, 28);

    for (int v = 0; v < 4; ++v)
    {
        const int left = 20 + v * 274;
        voiceOn[(size_t) v].setBounds (left + 60, 135, 140, 34);
        for (int k = 0; k < 4; ++k)
            harmonyKnobs[v * 4 + k]->setBounds (left + 10 + (k % 2) * 125, 200 + (k / 2) * 190, 115, 150);
    }
    for (int i = 0; i < 3; ++i) vibratoKnobs[i]->setBounds (160 + i * 300, 240, 200, 230);
}

void MainView::timerCallback()
{
    auto scopeRead = processor.fifo.read (processor.fifo.getNumReady());
    auto handle = [this] (int start, int size)
    {
        for (int i = start; i < start + size; ++i)
        {
            const auto& f = processor.fifoData[(size_t) i];
            scope.push (f);
            note = f.inputMidi;
            if (f.inputMidi >= 0.0f) cents = (f.inputMidi - std::round (f.inputMidi)) * 100.0f;
        }
    };
    handle (scopeRead.startIndex1, scopeRead.blockSize1);
    handle (scopeRead.startIndex2, scopeRead.blockSize2);

    inLevel = juce::jmax (processor.inPeak.exchange (0.0f), inLevel * 0.85f);
    outLevel = juce::jmax (processor.outPeak.exchange (0.0f), outLevel * 0.85f);
    noteSelector.activeNote = note >= 0 ? ((int) std::lround (note) % 12) : -1;
    a.setToggleState (processor.getABSlot() == 0, juce::dontSendNotification);
    b.setToggleState (processor.getABSlot() == 1, juce::dontSendNotification);
    copy.setButtonText (processor.getABSlot() == 0 ? "A>B" : "B>A");
    capture.setToggleState (processor.capturing, juce::dontSendNotification);
    detect.setToggleState (processor.detectingKey, juce::dontSendNotification);
    if (processor.keyConfidence > 0.0f)
        keyResult.setText (noteNames()[processor.detectedKey.load()] + (processor.detectedMinor ? " menor" : " mayor")
                           + "  -  confianza " + juce::String (juce::roundToInt (processor.keyConfidence * 100.0f)) + " %",
                           juce::dontSendNotification);
    else
        keyResult.setText (processor.detectingKey ? "Escuchando..." : "", juce::dontSendNotification);

    if (tab == 0) { scope.repaint(); noteSelector.repaint(); }
    if (tab == 1) graph.refresh (processor.playheadSeconds);
    repaint (0, 660, kWidth, 60);
    if (tab == 0) repaint (880, 158, 220, 330);
}

void MainView::paint (juce::Graphics& g)
{
    using namespace theme;
    g.fillAll (background);
    g.setGradientFill ({ violet.withAlpha (0.16f), 0, 0, juce::Colours::transparentBlack, 420, 200, true });
    g.fillRect (0, 0, kWidth, 260);

    g.setGradientFill ({ violet.brighter (0.4f), 20, 10, turquoise, 160, 50, false });
    g.setFont (font (42.0f, true));
    g.drawText ("VYBE", 20, 8, 140, 50, juce::Justification::left);
    // Logotipo NEXUS STUDIO: hexágono con N.
    juce::Path hex;
    hex.addPolygon ({ 176.0f, 33.0f }, 6, 15.0f);
    g.setColour (turquoise);
    g.strokePath (hex, juce::PathStrokeType (1.6f));
    g.setFont (font (15.0f, true));
    g.drawText ("N", 161, 24, 30, 18, juce::Justification::centred);
    g.setColour (text);
    g.setFont (font (13.0f, true));
    g.drawText ("NEXUS STUDIO", 198, 22, 120, 14, juce::Justification::left);
    g.setColour (dim);
    g.setFont (font (10.0f));
    g.drawText ("VOCAL TUNING", 198, 36, 120, 12, juce::Justification::left);
    g.setColour (line);
    g.drawHorizontalLine (64, 0.0f, (float) kWidth);

    if (tab == 0)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (880, 158, 220, 326, 10);
        g.setColour (dim);
        g.setFont (font (11.0f, true));
        g.drawText ("NOTA DETECTADA", 880, 172, 220, 16, juce::Justification::centred);
        const int n = note >= 0 ? (int) std::lround (note) : -1;
        g.setColour (n >= 0 ? text : dim);
        g.setFont (font (76.0f, true));
        g.drawText (n >= 0 ? noteNames()[n % 12] + juce::String (n / 12 - 1) : juce::String ("--"), 880, 215, 220, 90, juce::Justification::centred);
        const float cx = 990, y = 370;
        g.setColour (line);
        g.fillRoundedRectangle (cx - 90, y, 180, 8, 4);
        g.setColour (std::abs (cents) < 10 ? turquoise : violet);
        if (n >= 0) g.fillEllipse (cx + cents / 50.0f * 90.0f - 8, y - 4, 16, 16);
        g.setColour (text);
        g.fillRect (cx - 1, y - 8, 2.0f, 24.0f);
        g.setFont (font (20.0f, true));
        g.drawText (n >= 0 ? juce::String (cents > 0 ? "+" : "") + juce::String (juce::roundToInt (cents)) + " cents" : juce::String ("-- cents"),
                    880, 396, 220, 26, juce::Justification::centred);
    }
    if (tab == 2)
        for (int v = 0; v < 4; ++v)
        {
            g.setColour (panel);
            g.fillRoundedRectangle (20.0f + v * 274.0f, 118, 258, 480, 12);
        }
    if (tab == 3)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (100, 170, 920, 360, 14);
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawText ("Vibrato anadido a la voz principal. Profundidad 0 = desactivado.", 100, 195, 920, 20, juce::Justification::centred);
    }

    g.setColour (panel);
    g.fillRect (0, 660, kWidth, 60);
    auto meter = [&] (const char* label, float level, float y)
    {
        g.setColour (dim);
        g.setFont (font (10.0f, true));
        g.drawText (label, 20, (int) y - 3, 30, 14, juce::Justification::left);
        g.setColour (background);
        g.fillRoundedRectangle (52, y, 260, 8, 3);
        const float norm = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (level, -60.0f) + 60.0f) / 60.0f);
        g.setGradientFill ({ turquoise, 52, 0, violet, 312, 0, false });
        g.fillRoundedRectangle (52, y, 260 * norm, 8, 3);
    };
    meter ("IN", inLevel, 674);
    meter ("OUT", outLevel, 694);
    const int latency = processor.getLatencySamples();
    const double sr = processor.getSampleRate();
    g.setColour (text);
    g.setFont (font (13.0f));
    g.drawText ("Latencia: " + juce::String (latency) + " muestras" + (sr > 0 ? " (" + juce::String (1000.0 * latency / sr, 1) + " ms)" : juce::String()),
                340, 680, 280, 20, juce::Justification::left);
    const int n = note >= 0 ? (int) std::lround (note) : -1;
    g.drawText ("Nota: " + (n >= 0 ? noteNames()[n % 12] + juce::String (n / 12 - 1) : juce::String ("--"))
                + "    Desviacion: " + (n >= 0 ? juce::String (juce::roundToInt (cents)) + " cents" : juce::String ("--")),
                640, 680, 300, 20, juce::Justification::left);
    g.setColour (dim);
    g.drawText ("VYBE 0.2 SMOOTH", 1000, 680, 100, 20, juce::Justification::right);
}

VybeAudioProcessorEditor::VybeAudioProcessorEditor (VybeAudioProcessor& p) : AudioProcessorEditor (p)
{
    setLookAndFeel (&look);
    view = std::make_unique<MainView> (p);
    addAndMakeVisible (*view);
    tooltips = std::make_unique<juce::TooltipWindow> (this, 600);
    setResizable (true, true);
    setResizeLimits (840, 540, 2240, 1440);
    getConstrainer()->setFixedAspectRatio ((double) MainView::kWidth / MainView::kHeight);
    setSize (MainView::kWidth, MainView::kHeight);
}

VybeAudioProcessorEditor::~VybeAudioProcessorEditor() { setLookAndFeel (nullptr); }

void VybeAudioProcessorEditor::resized()
{
    view->setTransform (juce::AffineTransform::scale ((float) getWidth() / MainView::kWidth));
}
