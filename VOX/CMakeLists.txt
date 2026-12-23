cmake_minimum_required(VERSION 3.22)
if(CMAKE_HOST_APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS")
endif()
project(VOX VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
enable_testing()
add_executable(vox_dsp_tests Tests/Dsp.cpp)
target_include_directories(vox_dsp_tests PRIVATE Source)
add_test(NAME vox_dsp COMMAND vox_dsp_tests)
option(VOX_BUILD_PLUGIN "Build JUCE plugins" ON)
if(NOT VOX_BUILD_PLUGIN)
  return()
endif()
set(JUCE_PATH "" CACHE PATH "Optional JUCE source path")
if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()
set(formats VST3)
if(APPLE)
  list(APPEND formats AU)
endif()
juce_add_plugin(VOX
  COMPANY_NAME "NEXUS STUDIO"
  BUNDLE_ID com.nexusstudio.vox
  PLUGIN_MANUFACTURER_CODE Nxst
  PLUGIN_CODE Nvox
  FORMATS ${formats}
  PRODUCT_NAME VOX
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  VST3_CATEGORIES Fx Dynamics
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(VOX PRIVATE Source/Plugin.cpp Source/dsp/PitchDetector.cpp Source/dsp/PitchCorrector.cpp Source/dsp/PitchShifter.cpp Source/dsp/ScaleEngine.cpp Source/dsp/HarmonyEngine.cpp Source/dsp/VybeEngine.cpp)
target_compile_definitions(VOX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(VOX PRIVATE juce::juce_audio_processors juce::juce_gui_basics juce::juce_dsp PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Minimal independent VST3 host for CI validation of the compiled binary.
juce_add_console_app(nexus_host_test)
target_sources(nexus_host_test PRIVATE Tests/HostSmoke.cpp)
target_compile_definitions(nexus_host_test PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(nexus_host_test PRIVATE juce::juce_audio_processors)
