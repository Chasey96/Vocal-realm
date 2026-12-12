cmake_minimum_required(VERSION 3.22)

# Build universal (Apple Silicon + Intel) binaries on macOS
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()

# Version and update source are set by the release build (see .github/workflows/build-mac.yml)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" VR_VERSION_FILE LIMIT_COUNT 1)
set(VR_VERSION "${VR_VERSION_FILE}" CACHE STRING "Vocal Realm version")
set(VR_UPDATE_REPO "" CACHE STRING "GitHub owner/repo the plugin checks for updates")

project(VocalRealm VERSION ${VR_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local JUCE checkout if present, otherwise download it
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.18-security
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(VR_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND VR_FORMATS AU)
endif()

juce_add_plugin(VocalRealm
    COMPANY_NAME "Chasey Ent"
    COMPANY_WEBSITE "https://instagram.com/yngchasey"
    BUNDLE_ID "com.chaseyent.vocalrealm"
    PLUGIN_MANUFACTURER_CODE Chsy
    PLUGIN_CODE VRlm
    FORMATS ${VR_FORMATS}
    PRODUCT_NAME "Vocal Realm"
    DESCRIPTION "Automatic vocal throws, stutters and reverse reverb swells"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Delay Reverb
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(VocalRealm)

# Inter font (SIL Open Font License) embedded for the UI
juce_add_binary_data(VocalRealmData SOURCES
    Resources/Fonts/Inter_400Regular.ttf
    Resources/Fonts/Inter_600SemiBold.ttf
    Resources/Fonts/Inter_700Bold.ttf)
set_target_properties(VocalRealmData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(VR_CORE_SOURCES
    Source/VocalAnalyzer.cpp
    Source/FxRenderer.cpp
    Source/HostedSlot.cpp)

target_sources(VocalRealm PRIVATE
    ${VR_CORE_SOURCES}
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SectionEditor.cpp
    Source/WaveformView.cpp)

target_compile_definitions(VocalRealm PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1
    $<$<PLATFORM_ID:Darwin>:JUCE_PLUGINHOST_AU=1>
    JUCE_MODAL_LOOPS_PERMITTED=0
    VR_VERSION_STRING="${PROJECT_VERSION}"
    VR_UPDATE_REPO="${VR_UPDATE_REPO}")

target_link_libraries(VocalRealm
    PRIVATE
        VocalRealmData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Optional offline test harness (used to verify the DSP during development)
option(VR_BUILD_TESTS "Build the offline test harness" OFF)
if(VR_BUILD_TESTS)
    juce_add_console_app(VocalRealmTests PRODUCT_NAME "VocalRealmTests")
    juce_generate_juce_header(VocalRealmTests)
    target_sources(VocalRealmTests PRIVATE Tests/TestMain.cpp ${VR_CORE_SOURCES})
    target_include_directories(VocalRealmTests PRIVATE Source)
    target_compile_definitions(VocalRealmTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=0)
    target_link_libraries(VocalRealmTests PRIVATE
        juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
        juce::juce_recommended_config_flags)


    # Loads the built plugin like a DAW and plays a song through it
    juce_add_console_app(VocalRealmHostTest PRODUCT_NAME "VocalRealmHostTest")
    juce_generate_juce_header(VocalRealmHostTest)
    target_sources(VocalRealmHostTest PRIVATE Tests/HostTest.cpp)
    target_compile_definitions(VocalRealmHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(VocalRealmHostTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_recommended_config_flags)

    # Renders the editor to PNG to check the layout
    juce_add_console_app(VocalRealmUiShot PRODUCT_NAME "VocalRealmUiShot")
    juce_generate_juce_header(VocalRealmUiShot)
    target_sources(VocalRealmUiShot PRIVATE Tests/UiShot.cpp ${VR_CORE_SOURCES}
        Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/SectionEditor.cpp Source/WaveformView.cpp)
    target_include_directories(VocalRealmUiShot PRIVATE Source)
    target_compile_definitions(VocalRealmUiShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
        JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(VocalRealmUiShot PRIVATE VocalRealmData juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp
        juce::juce_recommended_config_flags)

    # A tiny tempo-synced delay plugin used to test hosting of third-party plugins
    juce_add_plugin(TestEcho
        COMPANY_NAME "Test" PLUGIN_MANUFACTURER_CODE Tst1 PLUGIN_CODE TEch
        FORMATS VST3 PRODUCT_NAME "TestEcho" IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE)
    juce_generate_juce_header(TestEcho)
    target_sources(TestEcho PRIVATE Tests/TestEcho.cpp)
    target_compile_definitions(TestEcho PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(TestEcho PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
endif()
