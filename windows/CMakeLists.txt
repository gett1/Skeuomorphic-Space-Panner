cmake_minimum_required(VERSION 3.22)
project(SkeuomorphicSpacePanner VERSION 1.2.0 LANGUAGES C CXX RC)

# RC8: use the native MSVC/Windows SDK toolchain for distributable Windows builds.
if(NOT WIN32 OR NOT MSVC OR CMAKE_CROSSCOMPILING OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "RC8 Windows release requires a native Windows x64 MSVC build.")
endif()
if(CMAKE_GENERATOR MATCHES "Visual Studio" AND NOT CMAKE_VS_PLATFORM_NAME STREQUAL "x64")
    message(FATAL_ERROR "Select Visual Studio x64 with -A x64.")
endif()
if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    message(FATAL_ERROR "RC8 release builds require the Microsoft C++ compiler, not a cross-toolchain.")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(GETT1_JUCE_PATH "D:/JUCE" CACHE PATH "JUCE source directory")
if(NOT EXISTS "${GETT1_JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "Set GETT1_JUCE_PATH to your JUCE source directory")
endif()

add_subdirectory("${GETT1_JUCE_PATH}" juce)

# The automatic JUCE helper runs a host executable. Cross builds stage moduleinfo.json separately.
set(GETT1_AUTO_VST3_MANIFEST TRUE)
if(CMAKE_CROSSCOMPILING)
    set(GETT1_AUTO_VST3_MANIFEST FALSE)
endif()

juce_add_plugin(GettoneSpacePanner
    COMPANY_NAME "gett1"
    BUNDLE_ID "com.gett1.GettoneSpacePanner_Hardware"
    PLUGIN_MANUFACTURER_CODE Manu
    PLUGIN_CODE Aqip
    PRODUCT_NAME "Skeuomorphic Space Panner"
    PLUGIN_NAME "Skeuomorphic Space Panner"
    DESCRIPTION "GettoneSpacePanner_Hardware"
    FORMATS VST3
    VST3_AUTO_MANIFEST ${GETT1_AUTO_VST3_MANIFEST}
    VST3_CATEGORIES Fx Spatial Tools
    IS_SYNTH FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(GettoneSpacePanner PRIVATE
    Source/PluginEditor.cpp
    ../shared/editor/PadEdit.cpp
    Source/PluginProcessor.cpp
)
if(MSVC)
    target_compile_options(GettoneSpacePanner PRIVATE /utf-8)
endif()
target_compile_definitions(GettoneSpacePanner PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

set(TEXTURES "immagini Skeuomorphic Panner")
juce_add_binary_data(PannerAssets SOURCES
    ../docs/Manual.pdf
        Assets/PixelifySans.ttf
    "${TEXTURES}/anime.png"
    "${TEXTURES}/beach.png"
    "${TEXTURES}/cosmic.png"
    "${TEXTURES}/graffiti.png"
    "${TEXTURES}/screw.png"
    "${TEXTURES}/tree.png"
    "${TEXTURES}/wood_beach.jpg"
    "${TEXTURES}/wood_cosmic.jpg"
    "${TEXTURES}/wood_garage.jpg"
    "${TEXTURES}/wood_kawaii.jpg"
    "${TEXTURES}/wood_vintage.jpg"
)

# Explicit PE resource, independently of linker-generated manifest support.
# /MANIFEST:NO prevents a second auto-generated RT_MANIFEST with the same ID.
target_sources(GettoneSpacePanner_VST3 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Windows/loader/CommonControls.rc")
target_include_directories(GettoneSpacePanner_VST3 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Windows/loader")
target_link_options(GettoneSpacePanner_VST3 PRIVATE /MANIFEST:NO)

juce_generate_juce_header(GettoneSpacePanner)
target_link_libraries(GettoneSpacePanner PRIVATE
    PannerAssets
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
)

include(../shared/update/UpdateChecker.cmake)
gett1_add_update_checker(GettoneSpacePanner)
