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
# Carpetas de cabeceras (tambien para las pruebas sin interfaz de cada plugin)
set(TXCOMMON_INCLUDE_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/Source
    ${CMAKE_CURRENT_LIST_DIR}/ThirdParty
    ${CMAKE_CURRENT_LIST_DIR}/ThirdParty/kit_licencias/third_party/monocypher
    CACHE INTERNAL "Cabeceras de txsound-common")
target_include_directories(txsound_common INTERFACE ${TXCOMMON_INCLUDE_DIRS})

# Licencias: kit unificado de TxSound (ThirdParty/kit_licencias, copiado SIN MODIFICAR; ver su
# INTEGRACION.md). Monocypher es C: el plugin debe declarar project(... LANGUAGES C CXX).
set(TXCOMMON_LICENCE_KIT_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/ThirdParty/kit_licencias/src/license.cpp
    ${CMAKE_CURRENT_LIST_DIR}/ThirdParty/kit_licencias/third_party/monocypher/monocypher.c
    ${CMAKE_CURRENT_LIST_DIR}/ThirdParty/kit_licencias/third_party/monocypher/monocypher-ed25519.c
    CACHE INTERNAL "Kit de licencias TxSound")
if(WIN32)
    target_link_libraries(txsound_common INTERFACE advapi32 shell32)
endif()

set(TXCOMMON_DSP_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/Loudness.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp
    ${TXCOMMON_LICENCE_KIT_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/Source/doctor/PluginDoctor.cpp
    CACHE INTERNAL "Fuentes comunes sin interfaz (tambien para pruebas)")

set(TXCOMMON_UI_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/TXLookAndFeel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/NeedleVu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/SpectrumAnalyser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/HelpLibrary.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceWindow.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceFooter.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/DoctorView.cpp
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

# La antigua herramienta TxLicencias (RSA, .txlic) queda retirada: las licencias se emiten
# con el generador "TxSound Licencias" (kit unificado).
