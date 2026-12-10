# TxSound Licencias: app grafica para emitir las licencias de toda la suite.
# Proyecto independiente (no forma parte de los plugins):
#
#     cmake -S Tools/LicenciasGui -B build-lic -A x64
#     cmake --build build-lic --config Release
#
cmake_minimum_required(VERSION 3.22)
project(TxSoundLicencias VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # sin dependencias del runtime de VC

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.10
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(COMMON ${CMAKE_CURRENT_LIST_DIR}/../..)

juce_add_gui_app(TxSoundLicencias
    PRODUCT_NAME "TxSound Licencias"
    COMPANY_NAME "TxSound"
    VERSION ${PROJECT_VERSION})

target_sources(TxSoundLicencias PRIVATE
    Main.cpp
    ${COMMON}/Source/licensing/License.cpp
    ${COMMON}/Source/ui/TXLookAndFeel.cpp)

target_include_directories(TxSoundLicencias PRIVATE ${COMMON}/Source ${CMAKE_CURRENT_LIST_DIR})

target_compile_definitions(TxSoundLicencias PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="TxSound Licencias"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(TxSoundLicencias
    PRIVATE
        juce::juce_gui_basics
        juce::juce_data_structures
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(MSVC)
    target_compile_options(TxSoundLicencias PRIVATE /utf-8)   # los textos llevan acentos
endif()
