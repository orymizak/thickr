cmake_minimum_required(VERSION 3.22)
project(Thickr VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(libs/JUCE)

if(APPLE)
    set(THICKR_FORMATS VST3 AU Standalone)
else()
    set(THICKR_FORMATS VST3 Standalone)
endif()

juce_add_plugin(Thickr
    COMPANY_NAME "Thickr Audio"
    PLUGIN_MANUFACTURER_CODE Thka
    PLUGIN_CODE Thk1
    FORMATS ${THICKR_FORMATS}
    PRODUCT_NAME "Thickr"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Modulation
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${APPLE})

juce_generate_juce_header(Thickr)

target_sources(Thickr PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp)

target_include_directories(Thickr PRIVATE src)

target_compile_definitions(Thickr PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Thickr
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- Pruebas offline / benchmark (solo escritorio, no se distribuye)
option(THICKR_BUILD_TESTS "Compilar ThickrBench" ON)
if(THICKR_BUILD_TESTS)
    juce_add_console_app(ThickrBench PRODUCT_NAME "ThickrBench")
    juce_generate_juce_header(ThickrBench)
    target_sources(ThickrBench PRIVATE tests/Bench.cpp)
    target_compile_definitions(ThickrBench PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(ThickrBench PRIVATE
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
