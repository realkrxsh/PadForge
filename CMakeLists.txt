cmake_minimum_required(VERSION 3.22)
project(PadForge VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(PADFORGE_SOURCES
    Source/Gamepad.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

juce_add_plugin(PadForge
    COMPANY_NAME "PadForge"
    PLUGIN_MANUFACTURER_CODE Pdfg
    PLUGIN_CODE Pfg1
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    FORMATS VST3 Standalone
    VST3_CATEGORIES Instrument Synth
    PRODUCT_NAME "PadForge")

target_sources(PadForge PRIVATE ${PADFORGE_SOURCES})

target_compile_definitions(PadForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(PadForge
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(WIN32)
    target_link_libraries(PadForge PRIVATE xinput winmm)
endif()

# Headless engine test (not built by default):  cmake -DPADFORGE_BUILD_TESTS=ON
option(PADFORGE_BUILD_TESTS "Build the engine test" OFF)
if(PADFORGE_BUILD_TESTS)
    juce_add_console_app(PadTest PRODUCT_NAME "PadTest")
    target_sources(PadTest PRIVATE ${PADFORGE_SOURCES} Tests/test_engine.cpp)
    target_compile_definitions(PadTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(PadTest PRIVATE juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(WIN32)
        target_link_libraries(PadTest PRIVATE xinput winmm)
    endif()
endif()
