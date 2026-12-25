cmake_minimum_required(VERSION 3.22)
project(Nero VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(Nero PRODUCT_NAME "Nero" COMPANY_NAME "NeroAudio"
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE FORMATS VST3
  PLUGIN_MANUFACTURER_CODE Nero PLUGIN_CODE Nro1)
target_sources(Nero PRIVATE Nero.cpp)
target_compile_definitions(Nero PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Nero PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
