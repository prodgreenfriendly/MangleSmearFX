cmake_minimum_required(VERSION 3.22)
project(MangleSmear VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET 10.13 CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                     GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MangleSmear
    PRODUCT_NAME "Mangle Smear FX"
    COMPANY_NAME "Lagui"
    PLUGIN_MANUFACTURER_CODE Lagu
    PLUGIN_CODE Mgsm
    FORMATS VST3 AU Standalone
    VST3_CATEGORIES Fx)

target_sources(MangleSmear PRIVATE Source/Plugin.cpp)
target_compile_definitions(MangleSmear PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(MangleSmear PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
