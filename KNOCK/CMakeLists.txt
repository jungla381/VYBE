cmake_minimum_required(VERSION 3.22)
if(CMAKE_HOST_APPLE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS")
endif()
project(KNOCK VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
enable_testing()
add_executable(knock_dsp_tests Tests/CompressorTests.cpp)
target_include_directories(knock_dsp_tests PRIVATE Source)
add_test(NAME knock_dsp COMMAND knock_dsp_tests)
option(KNOCK_BUILD_PLUGIN "Build JUCE plugins" ON)
if(NOT KNOCK_BUILD_PLUGIN)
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
juce_add_plugin(KNOCK
  COMPANY_NAME "NEXUS STUDIO"
  BUNDLE_ID com.nexusstudio.knock
  PLUGIN_MANUFACTURER_CODE Nxst
  PLUGIN_CODE Knok
  FORMATS ${formats}
  PRODUCT_NAME KNOCK
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  VST3_CATEGORIES Fx Dynamics
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(KNOCK PRIVATE Source/Plugin.cpp)
target_compile_definitions(KNOCK PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(KNOCK PRIVATE juce::juce_audio_processors juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Minimal independent VST3 host for CI validation of the compiled binary.
juce_add_console_app(nexus_host_test)
target_sources(nexus_host_test PRIVATE Tests/HostSmoke.cpp)
target_compile_definitions(nexus_host_test PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(nexus_host_test PRIVATE juce::juce_audio_processors)
