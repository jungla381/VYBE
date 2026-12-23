# VYBE — NEXUS STUDIO (versión 0.1)

Plugin de corrección de afinación vocal en C++17 + JUCE. Formatos VST3 y Audio Unit.
Algoritmos propios: McLeod Pitch Method (detección) y TD-PSOLA (cambio de tono).

![Modo AUTO](Docs/interfaz-auto.png)

## Obtener el plugin

El paquete contiene el **código fuente**: hay que compilarlo para tu sistema.

### Mac (Intel y Apple Silicon)
1. Instala las herramientas de Apple: `xcode-select --install`
2. Instala CMake: https://cmake.org/download/ (o `brew install cmake`). Git viene con las herramientas de Apple.
3. Abre Terminal, escribe `bash ` (con espacio), arrastra `scripts/compilar_mac.command` y pulsa Intro.

Descarga JUCE, compila, prueba e instala en `~/Library/Audio/Plug-Ins/`.

### Windows 64 bits
Instala Visual Studio 2022 (carga "Desarrollo para escritorio con C++"), CMake y Git.
Ejecuta `scripts\compilar_windows.bat`.

### Sin compilar en tu equipo (GitHub Actions)
Sube esta carpeta (incluida `.github`) a un repositorio de GitHub, abre **Actions → Compilar VYBE → Run workflow**
y descarga `VYBE-macOS` o `VYBE-Windows`. En Mac, tras copiar los archivos:

    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/VYBE.vst3

### Comandos manuales

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release --output-on-failure

Con JUCE ya descargado: añade `-DJUCE_PATH=/ruta/JUCE`. Solo el motor y sus pruebas: `-DVYBE_BUILD_PLUGIN=OFF`.

## Instalación en FL Studio
1. Mac: `~/Library/Audio/Plug-Ins/VST3/VYBE.vst3` · Windows: `C:\Program Files\Common Files\VST3\VYBE.vst3`
2. FL Studio → **Options → Manage plugins → Find installed plugins**.
3. Marca VYBE como favorito e insértalo en un slot de efecto de la pista de voz del **Mixer**.
4. Para notas objetivo por MIDI: en el wrapper del plugin (icono de ajustes) asigna un **puerto MIDI de entrada**,
   usa el mismo número de puerto en un canal **MIDI Out** y activa el botón MIDI de VYBE.

## Dependencias y licencias
- JUCE 8.0.4 (se descarga solo). Licencia **AGPLv3 o comercial de JUCE**: si vas a distribuir o vender VYBE
  sin publicar el código, revisa https://juce.com/get-juce/ .
- SDK VST3 incluido en JUCE (licencia de Steinberg). El motor DSP no usa librerías externas.

## Estado real de las funciones

| Función | Estado |
|---|---|
| Detección, corrección, escalas, modos, notas personalizadas, MIDI | Implementada y probada |
| Retune, Amount, Formant, Transpose, Mix | Implementada y probada |
| Humanize, Flex, Tracking, Detune, vibrato generado | Implementada, sin prueba específica |
| Armonías (4 voces), presets, A/B, estado, latencia | Implementada y probada |
| Detección de tonalidad con confianza | Implementada; probada con secuencias de notas, no con canciones |
| GRAPH: captura, seleccionar todo, ajustar, deshacer, guardar | Implementada y probada |
| GRAPH: arrastrar, dibujar, borrar, zoom, vibrato y transición | Implementada, falta probarla a mano |
| **Cambiar duración o posición temporal de notas** | **No implementado** |
| **ARA2** | **No implementado** |

## Verificación realizada (en Linux)
- `Tests/DspTests.cpp`: 47 comprobaciones a 44,1 / 48 / 88,2 / 96 / 192 kHz.
- `Tests/HostTest.cpp`: carga el VST3 como un DAW.
- `Tests/IntegrationTest.cpp`: modo GRAPH, MIDI, A/B, presets (`xvfb-run build/vybe_integration_test carpeta`).
- pluginval 1.0.4, nivel 8: superado.

**Pendiente:** compilar y validar en macOS y Windows, probar en FL Studio, Logic (`auval -v aumf Vybe Nxst`),
Ableton y Cubase, y afinar de oído con grabaciones de voz reales (las pruebas usan señales sintéticas).

## Latencia
Aproximadamente 31 ms en Natural/Creativo y 16 ms en Baja latencia. El plugin la comunica al DAW.
Para grabar monitorizando, usa Baja latencia (detecta voces a partir de unos 140 Hz).

## Estructura
    Source/dsp/   PitchDetector, PitchCorrector, PitchShifter, FormantProcessor,
                  ScaleEngine, VibratoEngine, HarmonyEngine, VybeEngine
    Source/       PluginProcessor, PluginEditor, PresetManager, Parameters, GraphData
    Source/gui/   CustomLookAndFeel, GraphEditor
    Tests/        pruebas        Presets/  presets exportados
    Docs/         manual         scripts/  compilación
La interfaz y el logotipo se dibujan con vectores en el código; no hay imágenes externas.

## VYBE Smooth 0.2 — versión de prueba independiente
La identidad VST3/AU es distinta para poder comparar con VYBE 0.1 sin sustituirlo.
La versión Smooth prioriza la continuidad de las transiciones: espera al análisis
centrado antes de colocar marcas, mantiene el reloj de síntesis sin realineaciones
bruscas, normaliza el solapamiento y aplica una transición mínima de 3 ms incluso
con Retune en cero. La vista AUTO destaca Retune Speed, Flex Tune y Humanize.
Latencia natural: 60 ms (compensada por el DAW); baja latencia: 30 ms, no recomendada
para voces graves. Las transposiciones extremas conservan el tratamiento anterior.
Incluye una regresión de continuidad en frases sintéticas con cambios de nota.
No equivale a una validación auditiva sobre voces reales ni a una certificación
comercial. Antes de vender, probar voces reales de distintas tesituras y anfitriones.
