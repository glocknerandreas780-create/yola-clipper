cmake_minimum_required(VERSION 3.22)
project(YolaClipper VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(YolaClipper
    PRODUCT_NAME "Yola Clipper"
    COMPANY_NAME "Yola"
    PLUGIN_MANUFACTURER_CODE Yola
    PLUGIN_CODE Ycl1
    FORMATS VST3 AU
    COPY_PLUGIN_AFTER_BUILD TRUE)

juce_add_binary_data(YolaData SOURCES Assets/bg.png Assets/knob.png)
target_sources(YolaClipper PRIVATE Source/Plugin.cpp)
target_compile_definitions(YolaClipper PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(YolaClipper PRIVATE YolaData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
