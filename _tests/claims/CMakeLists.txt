cmake_minimum_required(VERSION 3.22)
project(NovaClaims VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/juce-8.0.8 juce)

juce_add_console_app(NovaClaims PRODUCT_NAME "NovaClaims")
file(GLOB SPEC_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Source/specs/*.cpp)
target_sources(NovaClaims PRIVATE Source/Main.cpp Source/Host.cpp ${SPEC_SOURCES})
target_compile_definitions(NovaClaims PRIVATE
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NovaClaims PRIVATE
    juce::juce_audio_processors juce::juce_audio_formats juce::juce_dsp juce::juce_audio_utils
    juce::juce_recommended_config_flags)
