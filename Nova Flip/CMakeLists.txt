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

# Nova Melody's writer (and the Nova Notes pitch tracker it uses) are shared, not copied
set(NOVA_MELODY_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../Nova Melody/Source")
set(NOVA_NOTES_SRC  "${CMAKE_CURRENT_SOURCE_DIR}/../Nova Notes/Source")
set(FLIP_CORE Source/Transcriber.h Source/NoteCreation.cpp Source/TranscriberCoreML.mm Source/FlipCore.h Source/FlipCore.cpp
              "${NOVA_MELODY_SRC}/MelodyCore.cpp" "${NOVA_NOTES_SRC}/NotesCore.cpp")

# ── Engine check: transcribe a file from the command line ──
juce_add_console_app(NovaFlipTranscribe PRODUCT_NAME "NovaFlipTranscribe")
target_sources(NovaFlipTranscribe PRIVATE Tests/TranscribeCLI.cpp Source/NoteCreation.cpp Source/TranscriberCoreML.mm)
target_include_directories(NovaFlipTranscribe PRIVATE Source)
target_compile_definitions(NovaFlipTranscribe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NovaFlipTranscribe PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_core juce::juce_events juce::juce_gui_basics juce::juce_recommended_config_flags "-framework CoreML" "-framework Foundation")
set_source_files_properties(Source/TranscriberCoreML.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")

# ── Engine tests (real model) ──
juce_add_console_app(NovaFlipCoreTests PRODUCT_NAME "NovaFlipCoreTests")
target_sources(NovaFlipCoreTests PRIVATE Tests/FlipCoreTests.cpp ${FLIP_CORE})
target_include_directories(NovaFlipCoreTests PRIVATE Source "${NOVA_MELODY_SRC}" "${NOVA_NOTES_SRC}")
target_compile_definitions(NovaFlipCoreTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(NovaFlipCoreTests PRIVATE juce::juce_audio_formats juce::juce_audio_basics juce::juce_core juce::juce_dsp juce::juce_events juce::juce_gui_basics juce::juce_recommended_config_flags "-framework CoreML" "-framework Foundation")

# ════════════════════════════════════════════════════════════════════════════
# The plugin
# ════════════════════════════════════════════════════════════════════════════
set(NOVA_AAX_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../_shared/AAX-SDK")
set(NOVA_AAX_FORMAT "")
if((APPLE OR WIN32) AND EXISTS "${NOVA_AAX_SDK}/Interfaces")
    juce_set_aax_sdk_path("${NOVA_AAX_SDK}")
    set(NOVA_AAX_FORMAT AAX)
endif()
set(PLUGIN_FORMATS VST3 AU ${NOVA_AAX_FORMAT} Standalone)

# js/index.js and js/juce/index.js must stay in this order (index_js / index_js2)
juce_add_binary_data(NovaFlip_Data
    SOURCES
        Source/ui/public/index.html
        Source/ui/public/js/index.js
        Source/ui/public/js/juce/index.js
        Source/ui/public/js/juce/check_native_interop.js
        Resources/nmp.mlmodelc.zip
    NAMESPACE nova_flip_BinaryData
)

juce_add_plugin(NovaFlip
    COMPANY_NAME "International Nova"
    COMPANY_WEBSITE "https://getnovaaudio.com"
    BUNDLE_ID "com.internationalnova.novaflip"
    PLUGIN_MANUFACTURER_CODE Inov
    PLUGIN_CODE NvFp
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Nova Flip"
    VST3_CATEGORIES Instrument Generator
    AAX_CATEGORY SWGenerators
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
)
target_sources(NovaFlip PRIVATE ${FLIP_CORE} "${NOVA_MELODY_SRC}/MelodySynth.h"
    Source/PluginProcessor.cpp Source/PluginProcessor.h Source/PluginEditor.cpp Source/PluginEditor.h)
target_include_directories(NovaFlip PRIVATE Source "${NOVA_MELODY_SRC}" "${NOVA_NOTES_SRC}")
target_link_libraries(NovaFlip
    PRIVATE
        NovaFlip_Data
        juce::juce_audio_basics juce::juce_audio_devices juce::juce_audio_formats juce::juce_audio_plugin_client
        juce::juce_audio_processors juce::juce_audio_utils juce::juce_core juce::juce_data_structures juce::juce_dsp
        juce::juce_events juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra
        "-framework CoreML" "-framework Foundation"
    PUBLIC
        juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
target_compile_definitions(NovaFlip PUBLIC JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_USE_FLAC=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0)

include(${CMAKE_CURRENT_SOURCE_DIR}/../_shared/NovaLicense/NovaLicense.cmake)
nova_license_enable(NovaFlip)

# ── Processor test: load a sample, analyse it, write parts, play, save/restore ──
juce_add_console_app(NovaFlipProcessorTests PRODUCT_NAME "NovaFlipProcessorTests")
target_sources(NovaFlipProcessorTests PRIVATE Tests/ProcessorTests.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp ${FLIP_CORE})
target_include_directories(NovaFlipProcessorTests PRIVATE Source "${NOVA_MELODY_SRC}" "${NOVA_NOTES_SRC}")
target_link_libraries(NovaFlipProcessorTests PRIVATE NovaFlip_Data
    juce::juce_audio_basics juce::juce_audio_devices juce::juce_audio_formats juce::juce_audio_processors juce::juce_core
    juce::juce_data_structures juce::juce_dsp juce::juce_events juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags "-framework CoreML" "-framework Foundation")
target_compile_definitions(NovaFlipProcessorTests PRIVATE JucePlugin_Name="NovaFlipProcessorTests" JucePlugin_VersionString="1.0.0"
    JucePlugin_IsSynth=1 JUCE_WEB_BROWSER=1 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_FLAC=1 JUCE_USE_MP3AUDIOFORMAT=1)
nova_license_test_target(NovaFlipProcessorTests)
