# Comprueba los .vst3 ya compilados como lo haria un DAW (compensacion de ganancia, sesiones antiguas y ventana).
#   cmake -S Tools/ComprobarSuite -B build-suite -DJUCE_DIR=<carpeta de JUCE>
cmake_minimum_required(VERSION 3.22)
project(TxComprobarSuite VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${JUCE_DIR} juce)
juce_add_console_app(TxComprobarSuite PRODUCT_NAME "TxComprobarSuite")
target_sources(TxComprobarSuite PRIVATE Main.cpp ../../Source/licensing/Trial.cpp ../../Licencias/core/TxLicence.cpp
    ../../Licencias/third_party/monocypher/monocypher.c ../../Licencias/third_party/monocypher/monocypher-ed25519.c)
target_include_directories(TxComprobarSuite PRIVATE ../../Source ../../Licencias/core ../../Licencias/third_party/monocypher)
target_compile_definitions(TxComprobarSuite PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(TxComprobarSuite PRIVATE juce::juce_audio_processors juce::juce_gui_extra juce::juce_cryptography juce::juce_recommended_config_flags)
