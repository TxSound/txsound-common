# TxSound Licencias v2: app emisora + pruebas de extremo a extremo.
#
#   cmake -S Licencias -B build-lic -A x64                    (Windows, app + pruebas)
#   cmake -S Licencias -B build-lic -DTXLIC_APP=OFF           (solo pruebas, sin JUCE)
#   cmake --build build-lic --config Release
#   ctest --test-dir build-lic -C Release --output-on-failure
cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # sin VCRUNTIME
project(TxSoundLicencias VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/utf-8)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/TxLicencias.cmake)

enable_testing()
add_executable(TxLicenceTests tests/LicenceTests.cpp)
target_link_libraries(TxLicenceTests PRIVATE txlicence_issuer)
add_test(NAME licencias COMMAND TxLicenceTests)

option(TXLIC_APP "Compilar la app grafica (necesita JUCE)" ON)
if(TXLIC_APP)
    if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
        add_subdirectory(${JUCE_DIR} juce)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.10
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    juce_add_gui_app(TxSoundLicencias
        PRODUCT_NAME "TxSound Licencias"
        COMPANY_NAME "TxSound"
        ICON_BIG ${CMAKE_CURRENT_LIST_DIR}/../Resources/logo/icono-512.png
        ICON_SMALL ${CMAKE_CURRENT_LIST_DIR}/../Resources/logo/icono-48.png
        VERSION ${PROJECT_VERSION})

    juce_add_binary_data(TxLicenciasLogo NAMESPACE TxCommonData HEADER_NAME TxCommonData.h
        SOURCES ${CMAKE_CURRENT_LIST_DIR}/../Resources/logo/TxSound-logo-blanco.svg
                ${CMAKE_CURRENT_LIST_DIR}/../Resources/logo/TxSound-logo-negro.svg)
    target_sources(TxSoundLicencias PRIVATE app/Main.cpp ../Source/ui/Logo.cpp)
    target_include_directories(TxSoundLicencias PRIVATE ../Source/ui)
    target_compile_definitions(TxSoundLicencias PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_APPLICATION_NAME_STRING="TxSound Licencias"
        JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}")
    target_link_libraries(TxSoundLicencias
        PRIVATE
            txlicence_issuer
            TxLicenciasLogo
            juce::juce_gui_basics
            juce::juce_data_structures
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    # Pruebas del lado plugin (codigo JUCE de txsound-common: demo, gestor, pie de licencia)
    set(TXCOMMON ${CMAKE_CURRENT_LIST_DIR}/..)
    juce_add_console_app(TxLicencePluginTests PRODUCT_NAME "TxLicencePluginTests")
    target_sources(TxLicencePluginTests PRIVATE
        tests/PluginSideTests.cpp
        ${TXCOMMON}/Source/licensing/License.cpp
        ${TXCOMMON}/Source/licensing/Trial.cpp
        ${TXCOMMON}/Source/ui/EditionLayer.cpp
        ${TXCOMMON}/Source/ui/LicenceFooter.cpp
        ${TXCOMMON}/Source/ui/LicenceWindow.cpp
        ${TXCOMMON}/Source/ui/TXLookAndFeel.cpp)
    target_include_directories(TxLicencePluginTests PRIVATE ${TXCOMMON}/Source)
    target_compile_definitions(TxLicencePluginTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(TxLicencePluginTests
        PRIVATE txlicence_core juce::juce_gui_basics juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME plugin COMMAND TxLicencePluginTests)
endif()
