# Ensure JUCE does not build VST2 client code (force disable)
set(JUCE_BUILD_VST2 OFF CACHE BOOL "" FORCE)
set(JUCE_VST2_FORMAT OFF CACHE BOOL "" FORCE)
set(JUCE_VST2SDK_PATH "" CACHE PATH "" FORCE)

cmake_minimum_required(VERSION 3.15)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

project(NovaConsole VERSION 1.1.0)

include(FetchContent)
FetchContent_Declare(
    juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.8
)
FetchContent_MakeAvailable(juce)

# AAX SDK (Avid Pro Tools format) - shared across plugins, same pattern as
# the shared NovaLicense module. Mac/Windows only (JUCE's own AAX SDK path
# function silently no-ops on other platforms).
# AAX builds only when the shared AAX SDK is present (it is not in git, so
# GitHub's automatic builds skip AAX; local builds include it).
set(NOVA_AAX_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../_shared/AAX-SDK")
set(NOVA_AAX_FORMAT "")
if((APPLE OR WIN32) AND EXISTS "${NOVA_AAX_SDK}/Interfaces")
    juce_set_aax_sdk_path("${NOVA_AAX_SDK}")
    set(NOVA_AAX_FORMAT AAX)
endif()

set(PLUGIN_TARGET NovaConsole)
set(NEEDS_WEBVIEW2 FALSE)
set(NEEDS_WEB_BROWSER FALSE)
set(AU_MAIN_TYPE "")
set(LV2_URI "")

if(WIN32)
    set(PLUGIN_FORMATS VST3 ${NOVA_AAX_FORMAT} Standalone)
    set(NEEDS_WEBVIEW2 TRUE)
elseif(APPLE)
    set(PLUGIN_FORMATS VST3 AU ${NOVA_AAX_FORMAT} Standalone)
    set(AU_MAIN_TYPE kAudioUnitType_Effect)
elseif(UNIX)
    set(PLUGIN_FORMATS VST3 Standalone)
    set(NEEDS_WEB_BROWSER TRUE)
    set(LV2_URI "https://github.com/internationalnova-hash/plugins2/NovaConsole")
else()
    message(FATAL_ERROR "Unsupported platform")
endif()

message(STATUS "Nova Console: Building for ${PLUGIN_FORMATS}")

juce_add_binary_data(NovaConsole_WebUI
    NAMESPACE nova_console
    SOURCES
        Source/ui/public/index.html
        Source/ui/public/img/faceplate.jpg
        Source/ui/public/img/desk-knob-red.png
        Source/ui/public/img/black-knob.png
        Source/ui/public/img/vu-face.jpg
        Source/ui/public/console/cap-black.png
        Source/ui/public/console/cap-blue.png
        Source/ui/public/console/cap-brown.png
        Source/ui/public/console/cap-cream.png
        Source/ui/public/console/cap-green.png
        Source/ui/public/console/cap-grey.png
        Source/ui/public/console/cap-orange.png
        Source/ui/public/console/cap-purple.png
        Source/ui/public/console/cap-red.png
        Source/ui/public/console/strip-faceplate.jpg
        Source/ui/public/console/lamp-off.png
        Source/ui/public/console/lamp-on.png
        Source/ui/public/console/rim-black.png
        Source/ui/public/console/rim-blue.png
        Source/ui/public/console/rim-brown.png
        Source/ui/public/console/rim-cream.png
        Source/ui/public/console/rim-green.png
        Source/ui/public/console/rim-grey.png
        Source/ui/public/console/rim-orange.png
        Source/ui/public/console/rim-purple.png
        Source/ui/public/console/rim-red.png
        Source/ui/public/console/rocker-off.png
        Source/ui/public/console/rocker-on.png
        Source/ui/public/console/vu-face.png
        Source/ui/public/console/vu-glass.png
        Source/ui/public/console/vu-glow.png
        Source/ui/public/console/vu-housing.png
)

juce_add_plugin(${PLUGIN_TARGET}
    COMPANY_NAME "International Nova"
    COMPANY_WEBSITE "https://getnovaaudio.com"
    BUNDLE_ID "com.internationalnova.novaconsole"
    PLUGIN_MANUFACTURER_CODE Inov
    PLUGIN_CODE NvCs
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Nova Console"
    NEEDS_WEBVIEW2 ${NEEDS_WEBVIEW2}
    NEEDS_WEB_BROWSER ${NEEDS_WEB_BROWSER}
    VST3_CATEGORIES Fx Channel Strip
    AAX_CATEGORY EQ Dynamics
    AU_MAIN_TYPE ${AU_MAIN_TYPE}
    LV2URI ${LV2_URI}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
)

target_sources(${PLUGIN_TARGET}
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        # The shared console engine the processor delegates to (Phase 4 Final Wiring)
        ${CMAKE_CURRENT_SOURCE_DIR}/../NovaDSP/Console/NovaConsoleDSP.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../NovaDSP/Console/NovaConsoleDSP.h
        ${CMAKE_CURRENT_SOURCE_DIR}/../NovaDSP/Console/NovaConsoleParameters.h
)

target_link_libraries(${PLUGIN_TARGET}
    PRIVATE
        NovaConsole_WebUI
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

target_compile_definitions(${PLUGIN_TARGET}
    PUBLIC
    JUCE_WEB_BROWSER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
)

if(UNIX AND NOT APPLE)
    target_compile_definitions(${PLUGIN_TARGET}
        PUBLIC
            JUCE_USE_CURL=0
            JUCE_JACK=1
    )
endif()

# ── Nova license activation (one-time keys and Nova All Access) ──
include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense/NovaLicense.cmake)
nova_license_enable(NovaConsole)

# Windows: WebView2 (Edge) backend for the WebView UI (no-op on macOS)
include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/cmake/NovaWindows.cmake)
nova_windows_webview2(NovaConsole)

# UI bridge test: real editor + web page, drives controls, checks the engine's parameters
juce_add_console_app(NovaConsoleUIBridgeTest PRODUCT_NAME "NovaConsoleUIBridgeTest")
target_sources(NovaConsoleUIBridgeTest PRIVATE Tests/UIBridgeTest.cpp)
target_compile_features(NovaConsoleUIBridgeTest PRIVATE cxx_std_17)
target_compile_definitions(NovaConsoleUIBridgeTest PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0)
target_link_libraries(NovaConsoleUIBridgeTest PRIVATE NovaConsole juce::juce_recommended_config_flags)
# use the plugin's compiled JUCE (no second copy): borrow its include paths and module settings
target_include_directories(NovaConsoleUIBridgeTest PRIVATE "${juce_SOURCE_DIR}/modules" $<TARGET_PROPERTY:NovaConsole,INCLUDE_DIRECTORIES> ${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense)
target_compile_definitions(NovaConsoleUIBridgeTest PRIVATE $<TARGET_PROPERTY:NovaConsole,COMPILE_DEFINITIONS>)
if(APPLE)
  target_link_libraries(NovaConsoleUIBridgeTest PRIVATE "-framework Cocoa" "-framework WebKit" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMIDI" "-framework Accelerate" "-framework IOKit" "-framework QuartzCore" "-framework Security" "-framework CoreAudioKit" "-framework AudioUnit" "-framework Metal" "-framework UniformTypeIdentifiers")
endif()

# EQ audio test: tones through the real processor, measures each band, the shape switches and filters
juce_add_console_app(NovaConsoleEQAudioTest PRODUCT_NAME "NovaConsoleEQAudioTest")
target_sources(NovaConsoleEQAudioTest PRIVATE Tests/EQAudioTest.cpp)
target_compile_features(NovaConsoleEQAudioTest PRIVATE cxx_std_17)
target_compile_definitions(NovaConsoleEQAudioTest PRIVATE JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 $<TARGET_PROPERTY:NovaConsole,COMPILE_DEFINITIONS>)
target_link_libraries(NovaConsoleEQAudioTest PRIVATE NovaConsole juce::juce_recommended_config_flags)
target_include_directories(NovaConsoleEQAudioTest PRIVATE "${juce_SOURCE_DIR}/modules" $<TARGET_PROPERTY:NovaConsole,INCLUDE_DIRECTORIES> ${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense)
if(APPLE)
  target_link_libraries(NovaConsoleEQAudioTest PRIVATE "-framework Cocoa" "-framework WebKit" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMIDI" "-framework Accelerate" "-framework IOKit" "-framework QuartzCore" "-framework Security" "-framework CoreAudioKit" "-framework AudioUnit" "-framework Metal" "-framework UniformTypeIdentifiers")
endif()
