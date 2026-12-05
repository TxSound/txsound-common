# txsound-common: piezas compartidas por todos los plugins TxSound.
# Se incluye como submodulo en la carpeta "common" de cada plugin:
#
#     add_subdirectory(common)
#     target_link_libraries(MiPlugin PRIVATE txsound_common ...)
#
# Las fuentes se compilan dentro de cada plugin (con su configuracion de JUCE).
# HelpLibrary lee BinaryData::es_json: cada plugin incrusta su propio Resources/help/es.json.

add_library(txsound_common INTERFACE)
target_include_directories(txsound_common INTERFACE ${CMAKE_CURRENT_LIST_DIR}/Source)

set(TXCOMMON_DSP_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/dsp/Loudness.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/licensing/License.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/doctor/PluginDoctor.cpp
    CACHE INTERNAL "Fuentes comunes sin interfaz (tambien para pruebas)")

set(TXCOMMON_UI_SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/TXLookAndFeel.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/NeedleVu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/SpectrumAnalyser.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/HelpLibrary.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/LicenceWindow.cpp
    ${CMAKE_CURRENT_LIST_DIR}/Source/ui/DoctorView.cpp
    CACHE INTERNAL "Fuentes comunes de interfaz")

target_sources(txsound_common INTERFACE ${TXCOMMON_DSP_SOURCES} ${TXCOMMON_UI_SOURCES})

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
