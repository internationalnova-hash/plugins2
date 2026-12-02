cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

project(NovaFlip VERSION 1.0.0 LANGUAGES C CXX OBJCXX)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8)
FetchContent_MakeAvailable(juce)

# ── Engine check: transcribe a file from the command line ──
juce_add_console_app(NovaFlipTranscribe PRODUCT_NAME "NovaFlipTranscribe")
target_sources(NovaFlipTranscribe PRIVATE Tests/TranscribeCLI.cpp Source/NoteCreation.cpp Source/TranscriberCoreML.mm)
target_include_directories(NovaFlipTranscribe PRIVATE Source)
target_compile_definitions(NovaFlipTranscribe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NovaFlipTranscribe PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_core juce::juce_events juce::juce_gui_basics juce::juce_recommended_config_flags "-framework CoreML" "-framework Foundation")
set_source_files_properties(Source/TranscriberCoreML.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
