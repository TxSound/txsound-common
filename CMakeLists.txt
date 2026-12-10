# txsound-common: piezas compartidas por todos los plugins TxSound.
# Se incluye como submodulo en la carpeta "common" de cada plugin:
#
#     add_subdirectory(common)
#     target_link_libraries(MiPlugin PRIVATE txsound_common ...)
#
# Las fuentes se compilan dentro de cada plugin (con su configuracion de JUCE).
# HelpLibrary lee BinaryData::es_json: cada plugin incrusta su propio Resources/help/es.json.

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
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp
    ${TXLIC_CORE_SOURCES}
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
    CACHE INTERNAL "Fuentes comunes de interfaz")

target_sources(txsound_common INTERFACE ${TXCOMMON_DSP_SOURCES} ${TXCOMMON_UI_SOURCES})

# Las licencias se emiten con la app "TxSound Licencias" (Licencias/app), compilada desde este
# mismo repositorio. Los sistemas anteriores (RSA/TxLicencias y kit TXS1) estan retirados.
