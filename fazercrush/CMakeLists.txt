cmake_minimum_required(VERSION 3.22)

# These two must be set before project(): project() creates empty cache entries for them,
# and a later set(... CACHE) would then be ignored (building for this Mac's chip only).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary (Apple Silicon + Intel)")

project(Fazercrush VERSION 0.7.9)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: use a local checkout in ./JUCE if present, otherwise fetch it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(FAZERCRUSH_FORMATS AU VST3)
else()
    set(FAZERCRUSH_FORMATS VST3)
endif()

juce_add_plugin(Fazercrush
    COMPANY_NAME "AS.AUDIO"
    BUNDLE_ID "com.asaudio.fazercrush"
    PLUGIN_MANUFACTURER_CODE Asau
    PLUGIN_CODE Fzcr
    FORMATS ${FAZERCRUSH_FORMATS}
    PRODUCT_NAME "Fazercrush"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Distortion Dynamics)

juce_add_binary_data(FazercrushData SOURCES
    Resources/SedgwickAve-Regular.ttf
    Resources/Poppins-Light.ttf
    Resources/Poppins-Regular.ttf
    Resources/Fazercrush.png
    Resources/Background.jpg)

target_sources(Fazercrush PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Fazercrush PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Fazercrush
    PRIVATE FazercrushData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Optional: renders the editor to a PNG without a DAW (used for previews).
option(FAZERCRUSH_SNAPSHOT "Build the editor snapshot tool" OFF)
if(FAZERCRUSH_SNAPSHOT)
    juce_add_console_app(FazercrushSnapshot PRODUCT_NAME "FazercrushSnapshot")
    target_sources(FazercrushSnapshot PRIVATE tests/Snapshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(FazercrushSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 FAZERCRUSH_SNAPSHOT=1
        JucePlugin_Name="Fazercrush" JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_IsSynth=0 JucePlugin_WantsMidiInput=0 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
    target_link_libraries(FazercrushSnapshot PRIVATE FazercrushData juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags)
    if(UNIX AND NOT APPLE)
        target_link_libraries(FazercrushSnapshot PRIVATE asound freetype fontconfig)
    endif()
endif()
