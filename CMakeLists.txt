cmake_minimum_required(VERSION 3.22)
project(Brisa VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Brisa
    PRODUCT_NAME "Brisa"
    COMPANY_NAME "MiEstudio"
    PLUGIN_MANUFACTURER_CODE Mies
    PLUGIN_CODE Bris
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx EQ)

target_sources(Brisa PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Brisa PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Brisa PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
