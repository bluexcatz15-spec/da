cmake_minimum_required(VERSION 3.22)
project(CinderForge VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(CINDER_STANDALONE "Also build a standalone app (handy for testing without a DAW)" OFF)
set(CINDER_LOCAL_JUCE "" CACHE PATH "Path to a local JUCE checkout (skips download)")

if(CINDER_LOCAL_JUCE)
  add_subdirectory(${CINDER_LOCAL_JUCE} juce_build)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(CF_FORMATS VST3)
if(CINDER_STANDALONE)
  list(APPEND CF_FORMATS Standalone)
endif()

juce_add_plugin(CinderForge
  COMPANY_NAME "Cinder Audio"
  PLUGIN_MANUFACTURER_CODE Cndr
  PLUGIN_CODE Cfrg
  FORMATS ${CF_FORMATS}
  PRODUCT_NAME "Cinder Forge"
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Synth
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(CinderForge PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp
  Source/MoldAnalyzer.cpp
  Source/Matcher.cpp)

target_compile_definitions(CinderForge PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_USE_OGGVORBIS=1
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0)

target_link_libraries(CinderForge
  PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
  PUBLIC
    juce::juce_recommended_config_flags
    )

option(CINDER_TESTS "Build the analyzer test harness" OFF)
if(CINDER_TESTS)
  juce_add_console_app(MoldTest PRODUCT_NAME "MoldTest")
  target_sources(MoldTest PRIVATE Tests/MoldTest.cpp Source/MoldAnalyzer.cpp Source/Matcher.cpp)
  target_compile_definitions(MoldTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
  target_link_libraries(MoldTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()

option(CINDER_STATETEST "Build processor smoke test" OFF)
if(CINDER_STATETEST)
  add_executable(StateTest Tests/StateTest.cpp)
  target_link_libraries(StateTest PRIVATE CinderForge juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
