# txsound-common: piezas compartidas por todos los plugins TxSound.
# Se incluye como submodulo en la carpeta "common" de cada plugin:
#
#     add_subdirectory(common)
#     target_link_libraries(MiPlugin PRIVATE txsound_common ...)
#
# Las fuentes se compilan dentro de cada plugin (con su configuracion de JUCE).
# HelpLibrary lee BinaryData::es_json: cada plugin incrusta su propio Resources/help/es.json.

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
    CACHE INTERNAL "Fuentes comunes de interfaz")

target_sources(txsound_common INTERFACE ${TXCOMMON_DSP_SOURCES} ${TXCOMMON_UI_SOURCES})

# La antigua herramienta TxLicencias (RSA, .txlic) queda retirada: las licencias se emiten
# con el generador "TxSound Licencias" (kit unificado).
