cmake_minimum_required(VERSION 3.24)
project(RedShift VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 3af3ce009f6a02f6fa651008fffb5b41743a9fab)
FetchContent_Declare(signalsmith-linear
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
    GIT_TAG 7bb1c8f36794d6980080ce817c91f8da8fe56a66)
FetchContent_Declare(signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG 88061fd4eda56a2353c5d65c74aa3f4ccf76f9da)
FetchContent_MakeAvailable(JUCE signalsmith-linear signalsmith-stretch)

# KobDSP: shared header-only DSP (the Low Cut and High Cut). Uses -DKOBDSP_DIR=..., else a KobDSP
# checkout next to this one (../KobDSP), else fetches it from GitHub.
set(KOBDSP_DIR "" CACHE PATH "Local KobDSP checkout (optional)")
if(NOT KOBDSP_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP/CMakeLists.txt")
    set(KOBDSP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../KobDSP")
endif()
if(KOBDSP_DIR)
    add_subdirectory(${KOBDSP_DIR} KobDSP)
else()
    FetchContent_Declare(KobDSP GIT_REPOSITORY https://github.com/kevinoneill571-ux/KobDSP.git GIT_TAG main GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(KobDSP)
endif()

set(plugin_formats VST3)
if(APPLE)
    list(APPEND plugin_formats AU)
endif()

juce_add_plugin(RedShift
    COMPANY_NAME "Red-Shift Audio"
    BUNDLE_ID "audio.redshift.pitchshift"
    PLUGIN_MANUFACTURER_CODE Rdsf
    PLUGIN_CODE Rds1
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx "Pitch Shift"
    FORMATS ${plugin_formats}
    PRODUCT_NAME "Red-Shift"
    DESCRIPTION "Tempo-preserving pitch shifter")

target_sources(RedShift PRIVATE Source/Processor.cpp Source/Editor.cpp)
target_compile_definitions(RedShift PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(RedShift PRIVATE
    juce::juce_audio_processors signalsmith-stretch kobdsp::kobdsp
    PUBLIC juce::juce_recommended_config_flags)

include(CTest)
if(BUILD_TESTING)
    add_executable(RedShiftDSPTests Tests/PitchTests.cpp)
    target_include_directories(RedShiftDSPTests PRIVATE Source)
    target_link_libraries(RedShiftDSPTests PRIVATE signalsmith-stretch)
    add_test(NAME RedShiftDSP COMMAND RedShiftDSPTests)
    add_executable(RedShiftCutTests Tests/CutTests.cpp)
    target_include_directories(RedShiftCutTests PRIVATE Source)
    target_link_libraries(RedShiftCutTests PRIVATE kobdsp::kobdsp)
    add_test(NAME RedShiftCuts COMMAND RedShiftCutTests)
endif()
