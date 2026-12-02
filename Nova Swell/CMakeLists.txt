# Ensure JUCE does not build VST2 client code (force disable)
set(JUCE_BUILD_VST2 OFF CACHE BOOL "" FORCE)
set(JUCE_VST2_FORMAT OFF CACHE BOOL "" FORCE)
set(JUCE_VST2SDK_PATH "" CACHE PATH "" FORCE)

cmake_minimum_required(VERSION 3.15)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

project(NovaSwell VERSION 1.0.0)

include(FetchContent)
FetchContent_Declare(
    juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.8
)
FetchContent_MakeAvailable(juce)

# AAX is built when the shared AAX SDK is present (not committed to git).
set(NOVA_AAX_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../_shared/AAX-SDK")
set(NOVA_AAX_FORMAT "")
if((APPLE OR WIN32) AND EXISTS "${NOVA_AAX_SDK}/Interfaces")
    juce_set_aax_sdk_path("${NOVA_AAX_SDK}")
    set(NOVA_AAX_FORMAT AAX)
endif()

if(WIN32)
    set(PLUGIN_FORMATS VST3 ${NOVA_AAX_FORMAT} Standalone)
elseif(APPLE)
    set(PLUGIN_FORMATS VST3 AU ${NOVA_AAX_FORMAT} Standalone)
else()
    set(PLUGIN_FORMATS VST3 LV2 Standalone)
endif()

juce_add_binary_data(NovaSwell_WebUI
    SOURCES
        Source/ui/public/index.html
        Source/ui/public/js/index.js
        Source/ui/public/js/juce/index.js
        Source/ui/public/js/juce/check_native_interop.js
        Source/ui/public/n_logo.png
    NAMESPACE nova_swell_BinaryData
)

juce_add_plugin(NovaSwell
    COMPANY_NAME "International Nova"
    COMPANY_WEBSITE "https://getnovaaudio.com"
    PRODUCT_NAME "Nova Swell"
    BUNDLE_ID "com.internationalnova.novaswell"
    PLUGIN_MANUFACTURER_CODE Inov
    PLUGIN_CODE NvSw
    FORMATS ${PLUGIN_FORMATS}
    LV2URI "https://getnovaaudio.com/plugins/nova-swell"
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 FALSE
    VST3_CAN_REPLACE_VST2 FALSE
    VST3_CATEGORIES Fx Reverb
    AAX_CATEGORY Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE   # license key field
)

target_sources(NovaSwell
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/SwellEngine.cpp
        Source/SwellEngine.h
)

target_include_directories(NovaSwell PRIVATE Source)

target_link_libraries(NovaSwell
    PRIVATE
        NovaSwell_WebUI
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

target_compile_definitions(NovaSwell
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
)

if(WIN32)
    target_compile_definitions(NovaSwell PUBLIC JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1 _USE_MATH_DEFINES=1)
elseif(APPLE)
    target_compile_definitions(NovaSwell PUBLIC JUCE_USE_CURL=0)
else()
    target_compile_definitions(NovaSwell PUBLIC JUCE_USE_CURL=0 JUCE_JACK=1)
endif()

if(TARGET NovaSwell_VST3)
    target_compile_definitions(NovaSwell_VST3 PRIVATE JUCE_VST3_CAN_REPLACE_VST2=0)
endif()

# ── Engine tests ─────────────────────────────────────────────────────────────
#   cmake --build "Nova Swell/build" --target NovaSwellTests && "Nova Swell/build/NovaSwellTests_artefacts/Release/NovaSwellTests"
juce_add_console_app(NovaSwellTests PRODUCT_NAME "NovaSwellTests")
target_sources(NovaSwellTests PRIVATE Tests/SwellTests.cpp Source/SwellEngine.cpp)
target_include_directories(NovaSwellTests PRIVATE Source)
target_compile_definitions(NovaSwellTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NovaSwellTests
    PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# ── Nova license activation (one-time keys and Nova All Access) ──
include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense/NovaLicense.cmake)
nova_license_enable(NovaSwell)

# Windows: WebView2 (Edge) backend for the WebView UI (no-op on macOS)
include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/cmake/NovaWindows.cmake)
nova_windows_webview2(NovaSwell)

# ── Plugin harness: the real processor driven like a DAW (no UI, licensing off) ─────────
#   cmake --build "Nova Swell/build" --target NovaSwellHarness && "Nova Swell/build/NovaSwellHarness_artefacts/Release/NovaSwellHarness"
juce_add_console_app(NovaSwellHarness PRODUCT_NAME "NovaSwellHarness")
target_sources(NovaSwellHarness PRIVATE Tests/PluginHarness.cpp Source/PluginProcessor.cpp Source/SwellEngine.cpp)
target_include_directories(NovaSwellHarness PRIVATE Source)
target_compile_definitions(NovaSwellHarness PRIVATE NOVA_SWELL_HARNESS=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NovaSwellHarness
    PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense/NovaLicense.cmake)
nova_license_test_target(NovaSwellHarness)
