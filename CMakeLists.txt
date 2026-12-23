cmake_minimum_required(VERSION 3.22)
# macOS: binario universal (Intel + Apple Silicon). Debe definirse antes de project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Arquitecturas macOS")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "macOS minimo")
project(VYBE VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(VYBE_BUILD_TESTS "Compilar las pruebas" ON)

# Motor DSP independiente de JUCE
add_library(vybe_dsp STATIC
  Source/dsp/PitchDetector.cpp
  Source/dsp/PitchCorrector.cpp
  Source/dsp/PitchShifter.cpp
  Source/dsp/ScaleEngine.cpp
  Source/dsp/HarmonyEngine.cpp
  Source/dsp/VybeEngine.cpp)

if(VYBE_BUILD_TESTS)
  enable_testing()
  add_executable(vybe_dsp_tests Tests/DspTests.cpp)
  target_link_libraries(vybe_dsp_tests PRIVATE vybe_dsp)
  add_test(NAME dsp COMMAND vybe_dsp_tests)
endif()

option(VYBE_BUILD_PLUGIN "Compilar el plugin (necesita JUCE)" ON)
if(NOT VYBE_BUILD_PLUGIN)
  return()
endif()

set(JUCE_PATH "" CACHE PATH "Carpeta local de JUCE (opcional)")
if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

set(VYBE_FORMATS VST3)
if(APPLE)
  list(APPEND VYBE_FORMATS AU)
endif()

juce_add_plugin(VYBE
  COMPANY_NAME "NEXUS STUDIO"
  BUNDLE_ID com.nexusstudio.vybesmooth
  PLUGIN_MANUFACTURER_CODE Nxst
  PLUGIN_CODE Vysm
  FORMATS ${VYBE_FORMATS}
  PRODUCT_NAME "VYBE Smooth"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  AU_MAIN_TYPE kAudioUnitType_MusicEffect
  VST3_CATEGORIES Fx "Pitch Shift"
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(VYBE PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/PresetManager.cpp
  Source/gui/CustomLookAndFeel.cpp
  Source/gui/GraphEditor.cpp)

target_compile_definitions(VYBE PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
if(VYBE_BUILD_TESTS)
  target_compile_definitions(VYBE PUBLIC JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
if(UNIX AND NOT APPLE)
  target_compile_definitions(VYBE PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
endif()

target_link_libraries(VYBE
  PRIVATE vybe_dsp juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags
         juce::juce_recommended_warning_flags)

if(VYBE_BUILD_TESTS)
  # Carga el VST3 compilado como lo haria un DAW.
  juce_add_console_app(vybe_host_test)
  target_sources(vybe_host_test PRIVATE Tests/HostTest.cpp)
  target_compile_definitions(vybe_host_test PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
  target_link_libraries(vybe_host_test PRIVATE juce::juce_audio_processors)
endif()

if(VYBE_BUILD_TESTS)
  # Procesador + editor + modo GRAPH (necesita pantalla en Linux: xvfb-run).
  add_executable(vybe_integration_test Tests/IntegrationTest.cpp)
  target_link_libraries(vybe_integration_test PRIVATE VYBE vybe_dsp)
  target_compile_definitions(vybe_integration_test PRIVATE
    $<TARGET_PROPERTY:VYBE,COMPILE_DEFINITIONS> JUCE_MODAL_LOOPS_PERMITTED=1)
  target_include_directories(vybe_integration_test PRIVATE $<TARGET_PROPERTY:VYBE,INCLUDE_DIRECTORIES>)
endif()
