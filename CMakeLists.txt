# txsound-common: piezas compartidas por todos los plugins TxSound.
# Se incluye como submodulo en la carpeta "common" de cada plugin:
#
#     add_subdirectory(common)
#     target_link_libraries(MiPlugin PRIVATE txsound_common ...)
#
# Las fuentes se compilan dentro de cada plugin (con su configuracion de JUCE).
# HelpLibrary lee BinaryData::es_json: cada plugin incrusta su propio Resources/help/es.json.
# Los textos comunes (ventana «Sobre estos plugins») estan en Resources/help/es.json de este
# repositorio y se incrustan aparte (TxCommonData::es_json), sin chocar con los del plugin.

# Pruebas de la base de «Aprender» sin plugin (sin JUCE):
#     cmake -S common -B build-common -DTXCOMMON_BUILD_TESTS=ON && cmake --build build-common && ctest --test-dir build-common
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.22)
    project(txsound_common LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 17)
endif()

add_library(txsound_common INTERFACE)
target_include_directories(txsound_common INTERFACE ${CMAKE_CURRENT_LIST_DIR}/Source)

set(TXCOMMON_DSP_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/Loudness.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/LoudnessAnalyzer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp
    CACHE INTERNAL "Fuentes comunes sin interfaz (tambien para pruebas)")

set(TXCOMMON_UI_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/TXLookAndFeel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/NeedleVu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/SpectrumAnalyser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/HelpLibrary.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceWindow.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/AboutWindow.cpp
    CACHE INTERNAL "Fuentes comunes de interfaz")

# Base de analisis del boton «Aprender» (C++ puro: vale tambien para las pruebas sin JUCE)
set(TXCOMMON_LEARN_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/learn/Analysis.cpp
    CACHE INTERNAL "Analisis de «Aprender» (sin JUCE)")

if(COMMAND juce_add_binary_data)
    juce_add_binary_data(txsound_common_text
        NAMESPACE TxCommonData
        HEADER_NAME TxCommonData.h
        SOURCES ${CMAKE_CURRENT_LIST_DIR}/Resources/help/es.json)
    target_link_libraries(txsound_common INTERFACE txsound_common_text)
    target_sources(txsound_common INTERFACE ${TXCOMMON_DSP_SOURCES} ${TXCOMMON_UI_SOURCES} ${TXCOMMON_LEARN_SOURCES})
endif()

option(TXCOMMON_BUILD_TESTS "Compilar las pruebas de txsound-common (sin JUCE)" OFF)
if(TXCOMMON_BUILD_TESTS)
    enable_testing()
    add_executable(TxCommonLearnTests ${CMAKE_CURRENT_LIST_DIR}/Tests/LearnTests.cpp ${TXCOMMON_LEARN_SOURCES})
    target_include_directories(TxCommonLearnTests PRIVATE ${CMAKE_CURRENT_LIST_DIR}/Source)
    target_compile_features(TxCommonLearnTests PRIVATE cxx_std_17)
    add_test(NAME TxCommonLearnTests COMMAND TxCommonLearnTests)
endif()

# Herramienta de licencias (consola): genera claves y firma licencias de toda la suite
option(TXCOMMON_BUILD_LICENSE_TOOL "Compilar TxLicencias" OFF)
if(TXCOMMON_BUILD_LICENSE_TOOL)
    juce_add_console_app(TxLicencias PRODUCT_NAME "TxLicencias")
    target_sources(TxLicencias PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/Tools/LicenseTool.cpp
        ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp)
    target_include_directories(TxLicencias PRIVATE ${CMAKE_CURRENT_LIST_DIR}/Source)
    target_compile_definitions(TxLicencias PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(TxLicencias
        PRIVATE juce::juce_core juce::juce_cryptography
        PUBLIC juce::juce_recommended_config_flags)
endif()
