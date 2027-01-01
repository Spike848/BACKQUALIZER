cmake_minimum_required(VERSION 3.22)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Backqualizer VERSION 1.3.0 LANGUAGES C CXX)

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
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

juce_add_binary_data(BackqualizerData SOURCES Resources/logo.png Resources/tray.png Resources/cuore.png)

juce_generate_juce_header(Backqualizer)

target_sources(Backqualizer PRIVATE
    Source/Main.cpp
    Source/MainComponent.cpp
    Source/DarkTitleBar.cpp
    Source/WinUtil.cpp
    Source/Scheda.cpp)

# Header VST2 open-source (FST, GPLv3) per ospitare plugin VST2
target_include_directories(Backqualizer PRIVATE ThirdParty/FST Source/Scheda)

target_compile_definitions(Backqualizer PRIVATE
    D3D11CreateDevice=schedaCrea   # Source/Scheda.cpp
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
    JUCE_DISABLE_CAUTIOUS_PARAMETER_ID_CHECKING=1)

# Build di sviluppo: -DBQ_DEV=ON salta la LTO (link molto piu' veloce, exe un po' piu' lento).
# Usare una cartella di build separata, es.:  cmake -B build-dev -DBQ_DEV=ON
option(BQ_DEV "Build di sviluppo senza LTO (compilazione incrementale piu' rapida)" OFF)

target_link_libraries(Backqualizer PRIVATE
    BackqualizerData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
if (NOT BQ_DEV)
    target_link_libraries(Backqualizer PRIVATE juce::juce_recommended_lto_flags)
endif()

# Sangue dell'interfaccia, in Blood gia' compilato: sorgente e ricostruisci.ps1 in ThirdParty/blood
target_link_libraries(Backqualizer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/blood/sangue.lib" synchronization)
target_link_options(Backqualizer PRIVATE /NOIMPLIB /NOEXP)

# Riduzione rumore: RNNoise (BSD-3, sorgenti C con il modello incluso)
set(BQ_RNNOISE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/rnnoise")
if (EXISTS "${BQ_RNNOISE_DIR}/src/denoise.c")
    file(GLOB BQ_RNNOISE_SOURCES "${BQ_RNNOISE_DIR}/src/*.c")
    add_library(bq_rnnoise STATIC ${BQ_RNNOISE_SOURCES})
    target_include_directories(bq_rnnoise PUBLIC "${BQ_RNNOISE_DIR}/include" PRIVATE "${BQ_RNNOISE_DIR}/src")
    target_compile_definitions(bq_rnnoise PRIVATE OPUS_X86_MAY_HAVE_SSE OPUS_X86_MAY_HAVE_SSE2)
    if (MSVC)
        target_compile_options(bq_rnnoise PRIVATE /O2 /W0)
        # la rete anche in AVX2 (-40% di processore), scelta all'avvio solo se il processore ce l'ha: x86_scelta.c
        target_sources(bq_rnnoise PRIVATE "${BQ_RNNOISE_DIR}/src/x86/x86_scelta.c" "${BQ_RNNOISE_DIR}/src/x86/nnet_avx2.c")
        set_source_files_properties("${BQ_RNNOISE_DIR}/src/x86/nnet_avx2.c" PROPERTIES COMPILE_OPTIONS /arch:AVX2)
        target_include_directories(bq_rnnoise PRIVATE "${BQ_RNNOISE_DIR}/src/x86")
        target_compile_definitions(bq_rnnoise PRIVATE RNN_ENABLE_X86_RTCD)
    endif()
    target_link_libraries(Backqualizer PRIVATE bq_rnnoise)
    target_compile_definitions(Backqualizer PRIVATE BQ_HAVE_RNNOISE=1)
else()
    message(WARNING "RNNoise non trovato (${BQ_RNNOISE_DIR}/src/denoise.c): la riduzione rumore avra' solo DeepFilterNet e il motore spettrale.")
endif()

# Riduzione rumore: DeepFilterNet3 (MIT/Apache, libreria statica Rust con il modello incorporato)
set(BQ_DF_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/DeepFilterNet")
if (WIN32 AND EXISTS "${BQ_DF_DIR}/lib/deep_filter.lib")
    target_include_directories(Backqualizer PRIVATE "${BQ_DF_DIR}/include")
    target_link_libraries(Backqualizer PRIVATE "${BQ_DF_DIR}/lib/deep_filter.lib" ntdll bcrypt advapi32)
    target_compile_definitions(Backqualizer PRIVATE BQ_HAVE_DEEPFILTER=1 BQ_DEEPFILTER_DELAY=1440)
else()
    message(WARNING "DeepFilterNet non trovato (${BQ_DF_DIR}/lib/deep_filter.lib): la riduzione rumore avra' solo RNNoise e il motore spettrale.")
endif()
