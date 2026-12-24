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
    project(txsound_common LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 17)
endif()

add_library(txsound_common INTERFACE)

# Licencias: TxSound Licencias v2 (carpeta Licencias/, ver Licencias/LEEME.md). UNA sola definicion
# del nucleo para plugins, app emisora y pruebas. Monocypher es C: el plugin debe declarar
# project(... LANGUAGES C CXX).
include(${CMAKE_CURRENT_LIST_DIR}/Licencias/TxLicencias.cmake)

set(TXCOMMON_INCLUDE_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/Source
    ${TXLIC_INCLUDE_DIRS}
    CACHE INTERNAL "Cabeceras de txsound-common")
target_include_directories(txsound_common INTERFACE ${TXCOMMON_INCLUDE_DIRS})
if(WIN32)
    target_link_libraries(txsound_common INTERFACE advapi32 shell32 ole32)
endif()

set(TXCOMMON_DSP_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/Loudness.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/LoudnessAnalyzer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/Trial.cpp
    ${TXLIC_CORE_SOURCES}
    ${CMAKE_CURRENT_LIST_DIR}/Source/doctor/PluginDoctor.cpp
    CACHE INTERNAL "Fuentes comunes sin interfaz (tambien para pruebas)")

# Channel Strip, DeNoise y Smooth llevan su propio asistente, con los mismos nombres de archivo: el comun no entra
if(EXISTS "${CMAKE_SOURCE_DIR}/Source/ui/AssistantPanel.cpp")
    set(TXCOMMON_ASSIST_SOURCES)
else()
    set(TXCOMMON_ASSIST_SOURCES ${CMAKE_CURRENT_LIST_DIR}/Source/ui/AssistantPanel.cpp ${CMAKE_CURRENT_LIST_DIR}/Source/assistant/AssistantEngine.cpp)
endif()

set(TXCOMMON_UI_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/TXLookAndFeel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/NeedleVu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/SpectrumAnalyser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/HelpLibrary.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceWindow.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceFooter.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/EditionLayer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/DoctorView.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/AboutWindow.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/Logo.cpp
    ${TXCOMMON_ASSIST_SOURCES}
    CACHE INTERNAL "Fuentes comunes de interfaz")

# Base de analisis del boton «Aprender» (C++ puro: vale tambien para las pruebas sin JUCE)
set(TXCOMMON_LEARN_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/learn/Analysis.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/assistant/AssistCore.cpp
    CACHE INTERNAL "Analisis de «Aprender» (sin JUCE)")

if(COMMAND juce_add_binary_data)
    juce_add_binary_data(txsound_common_text
        NAMESPACE TxCommonData
        HEADER_NAME TxCommonData.h
        SOURCES ${CMAKE_CURRENT_LIST_DIR}/Resources/help/es.json
            ${CMAKE_CURRENT_LIST_DIR}/Resources/logo/TxSound-logo-blanco.svg
            ${CMAKE_CURRENT_LIST_DIR}/Resources/logo/TxSound-logo-negro.svg)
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
    add_executable(TxCommonGainMatchTests ${CMAKE_CURRENT_LIST_DIR}/Tests/GainMatchTests.cpp)
    target_include_directories(TxCommonGainMatchTests PRIVATE ${CMAKE_CURRENT_LIST_DIR}/Source)
    target_compile_features(TxCommonGainMatchTests PRIVATE cxx_std_17)
    add_test(NAME TxCommonGainMatchTests COMMAND TxCommonGainMatchTests)
endif()

# Las licencias se emiten con la app "TxSound Licencias" (Licencias/app), compilada desde este
# mismo repositorio. Los sistemas anteriores (RSA/TxLicencias y kit TXS1) estan retirados.
