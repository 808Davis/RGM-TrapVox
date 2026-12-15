cmake_minimum_required(VERSION 3.22)

# Windows: runtime de C++ enlazado estáticamente, para que el .vst3 funcione
# en cualquier PC sin instalar los "Visual C++ Redistributable".
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")

project(TrapVox VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(TRAPVOX_BUILD_TESTS "Compilar las pruebas offline del DSP (sin JUCE)" OFF)
option(TRAPVOX_BUILD_PLUGIN "Compilar el plugin (descarga JUCE)" ON)

set(TRAPVOX_DSP_SOURCES
    Source/DSP/VocalChain.cpp
    Source/DSP/PitchCorrector.cpp
    Source/DSP/VoiceAligner.cpp)

# ---------------------------------------------------------------------------
# Pruebas del DSP (C++ estándar, sin dependencias)
# ---------------------------------------------------------------------------
if(TRAPVOX_BUILD_TESTS)
    enable_testing()

    add_executable(TrapVoxDspTest Tests/ChainTest.cpp ${TRAPVOX_DSP_SOURCES})
    add_executable(TrapVoxPitchTest Tests/PitchTest.cpp Source/DSP/PitchCorrector.cpp)
    add_executable(TrapVoxAlignTest Tests/AlignTest.cpp Source/DSP/VoiceAligner.cpp)

    # Construir TrapVoxDspTest construye también las otras dos (el workflow no cambia)
    add_dependencies(TrapVoxDspTest TrapVoxPitchTest TrapVoxAlignTest)

    foreach(t TrapVoxDspTest TrapVoxPitchTest TrapVoxAlignTest)
        target_include_directories(${t} PRIVATE Source)
        if(MSVC)
            target_compile_options(${t} PRIVATE /W3 /O2 /utf-8)
        endif()
    endforeach()

    add_test(NAME dsp   COMMAND TrapVoxDspTest)
    add_test(NAME pitch COMMAND TrapVoxPitchTest)
    add_test(NAME align COMMAND TrapVoxAlignTest)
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
        ${TRAPVOX_DSP_SOURCES})

    target_include_directories(TrapVox PRIVATE Source)

    # MSVC: leer el código fuente como UTF-8 (evita caracteres rotos en textos)
    target_compile_options(TrapVox PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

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
