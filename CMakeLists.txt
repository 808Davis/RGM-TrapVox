cmake_minimum_required(VERSION 3.22)

# Windows: runtime de C++ enlazado estáticamente, para que el .vst3 funcione
# en cualquier PC sin instalar los "Visual C++ Redistributable".
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")

project(TrapVox VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(TRAPVOX_BUILD_TESTS "Compilar las pruebas offline del DSP (sin JUCE)" OFF)
option(TRAPVOX_BUILD_PLUGIN "Compilar el plugin (descarga JUCE)" ON)

# ---------------------------------------------------------------------------
# Pruebas del DSP (C++ estándar, sin dependencias)
# ---------------------------------------------------------------------------
if(TRAPVOX_BUILD_TESTS)
    enable_testing()
    add_executable(TrapVoxDspTest
        Tests/ChainTest.cpp
        Source/DSP/VocalChain.cpp)
    target_include_directories(TrapVoxDspTest PRIVATE Source)
    if(MSVC)
        target_compile_options(TrapVoxDspTest PRIVATE /W3 /O2)
    endif()
    add_test(NAME dsp COMMAND TrapVoxDspTest)
endif()

# ---------------------------------------------------------------------------
# Plugin (JUCE)
# ---------------------------------------------------------------------------
if(TRAPVOX_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.12
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)

    juce_add_plugin(TrapVox
        COMPANY_NAME                "TrapVox Audio"
        PLUGIN_MANUFACTURER_CODE    Tvox
        PLUGIN_CODE                 Tvx1
        FORMATS                     VST3 Standalone
        PRODUCT_NAME                "TrapVox"
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        IS_MIDI_EFFECT              FALSE
        VST3_CATEGORIES             Fx
        COPY_PLUGIN_AFTER_BUILD     FALSE)

    target_sources(TrapVox PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/DSP/VocalChain.cpp)

    target_include_directories(TrapVox PRIVATE Source)

    target_compile_definitions(TrapVox PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(TrapVox
        PRIVATE
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
