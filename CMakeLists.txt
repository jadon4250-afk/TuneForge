cmake_minimum_required(VERSION 3.22)
project(Tuneforge VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
option(TUNEFORGE_COPY_AFTER_BUILD "Copy plugins into ~/Library after building" ON)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Tuneforge
    COMPANY_NAME "Tuneforge"
    PLUGIN_MANUFACTURER_CODE Tnfg
    PLUGIN_CODE Tfg1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "Tuneforge"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD ${TUNEFORGE_COPY_AFTER_BUILD})

target_sources(Tuneforge PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Tuneforge PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Tuneforge
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
