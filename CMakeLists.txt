cmake_minimum_required(VERSION 3.22)
project(Tura VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TURA_BUILD_PLUGIN "Build the Tura plugin (VST3, optionally Standalone)" ON)
option(TURA_BUILD_STANDALONE "Build Standalone app alongside VST3 for quick local testing" ON)
option(TURA_BUILD_TESTS "Build the Tura unit tests (engine-level, no GUI or audio hardware needed)" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# Shared between the plugin and the unit tests.
set(TURA_ENGINE_SOURCES
    Source/Engine/StyleLibrary.cpp
    Source/Engine/Generator.cpp)

if(TURA_BUILD_PLUGIN)
    # Every file in Styles/ is baked into the plugin as binary data.
    file(GLOB STYLE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Styles/*.json)
    juce_add_binary_data(TuraData
        HEADER_NAME "StyleData.h"
        NAMESPACE StyleData
        SOURCES ${STYLE_FILES})

    set(TURA_FORMATS VST3)
    if(TURA_BUILD_STANDALONE)
        list(APPEND TURA_FORMATS Standalone)
    endif()

    juce_add_plugin(Tura
        COMPANY_NAME "YourCompany"
        PLUGIN_MANUFACTURER_CODE Yrco
        PLUGIN_CODE Tura
        FORMATS ${TURA_FORMATS}
        PRODUCT_NAME "Tura"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        VST3_CATEGORIES Instrument)

    target_sources(Tura PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${TURA_ENGINE_SOURCES})

    target_include_directories(Tura PRIVATE Source)

    target_compile_definitions(Tura PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(Tura
        PRIVATE
            TuraData
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# Unit tests
#
# A console app that links only juce_core, so it builds and runs anywhere —
# no display server, audio driver or plugin host required. It also configures
# without the plugin target, which keeps the feedback loop short:
#
#   cmake -B build -DTURA_BUILD_PLUGIN=OFF -DTURA_BUILD_TESTS=ON
#   cmake --build build && ctest --test-dir build --output-on-failure
if(TURA_BUILD_TESTS)
    enable_testing()

    juce_add_console_app(TuraTests PRODUCT_NAME "TuraTests")

    target_sources(TuraTests PRIVATE
        Tests/Main.cpp
        Tests/TestClipSnapshot.cpp
        Tests/TestGenerator.cpp
        Tests/TestParseNumeral.cpp
        Tests/TestStyleLibrary.cpp
        ${TURA_ENGINE_SOURCES})

    target_include_directories(TuraTests PRIVATE Source Tests)

    target_compile_definitions(TuraTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STANDALONE_APPLICATION=1
        JUCE_UNIT_TESTS=0
        TURA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

    target_link_libraries(TuraTests PRIVATE
        juce::juce_core
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

    add_test(NAME TuraUnitTests COMMAND TuraTests)
endif()
