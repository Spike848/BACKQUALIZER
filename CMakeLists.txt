cmake_minimum_required(VERSION 3.22)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Backqualizer VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: usa la cartella JUCE/ se presente, altrimenti la scarica (versione 9.0.6)
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(Backqualizer
    PRODUCT_NAME "BACKQUALIZER"
    COMPANY_NAME "BACKQUALIZER"
    VERSION 1.0.1
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

juce_add_binary_data(BackqualizerData SOURCES Resources/logo.png Resources/tray.png)

juce_generate_juce_header(Backqualizer)

target_sources(Backqualizer PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp)

# Header VST2 open-source (FST, GPLv3) per ospitare plugin VST2
target_include_directories(Backqualizer PRIVATE ThirdParty/FST)

target_compile_definitions(Backqualizer PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Backqualizer,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Backqualizer,JUCE_VERSION>"
    JUCE_PLUGINHOST_VST=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LV2=0
    JUCE_ASIO=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_CAMERA=0
    JUCE_USE_CDBURNER=0
    JUCE_USE_CDREADER=0
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1
    JUCE_VST3_HOST_CROSS_PLATFORM_UID=1)

target_link_libraries(Backqualizer PRIVATE
    BackqualizerData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
