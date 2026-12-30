# Revision a fondo de un .vst3 ya compilado, como lo usaria un DAW.
#   cmake -S Tools/RevisarPlugin -B build-suite -DJUCE_DIR=<carpeta de JUCE>
cmake_minimum_required(VERSION 3.22)
project(TxRevisarPlugin VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(${JUCE_DIR} juce)
juce_add_console_app(TxRevisarPlugin PRODUCT_NAME "TxRevisarPlugin")
target_sources(TxRevisarPlugin PRIVATE Main.cpp)
target_compile_definitions(TxRevisarPlugin PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(TxRevisarPlugin PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_extra juce::juce_recommended_config_flags)
