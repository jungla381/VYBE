#!/bin/bash
# Compila VYBE (VST3 + AU, universal) y lo instala en tu carpeta de plugins.
set -e
cd "$(dirname "$0")/.."
command -v cmake >/dev/null || { echo "Falta CMake. Instalalo desde https://cmake.org/download/ (o: brew install cmake)"; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Faltan las herramientas de Apple. Ejecuta: xcode-select --install"; exit 1; }
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
AU_DIR="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3_DIR" "$AU_DIR"
# ditto sobrescribe los archivos de una instalacion anterior.
ditto build/VYBE_artefacts/Release/VST3/VYBE.vst3 "$VST3_DIR/VYBE.vst3"
ditto build/VYBE_artefacts/Release/AU/VYBE.component "$AU_DIR/VYBE.component"
codesign --force --deep -s - "$VST3_DIR/VYBE.vst3"
codesign --force --deep -s - "$AU_DIR/VYBE.component"
echo "LISTO. Abre FL Studio y busca plugins nuevos."
