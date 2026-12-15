# TxSound Licencias v2: bibliotecas del nucleo. Lo incluyen el CMakeLists de txsound-common (plugins)
# y Licencias/CMakeLists.txt (app y pruebas). Una sola definicion para todos.
#
#   txlicence_core    verificacion, ID de equipo, almacen  -> plugins
#   txlicence_issuer  emision y clave cifrada                -> SOLO la app y las pruebas
#
# Para objetivos que compilan las fuentes directamente (pruebas de los plugins):
#   TXLIC_CORE_SOURCES, TXLIC_INCLUDE_DIRS
set(TXLIC_DIR ${CMAKE_CURRENT_LIST_DIR})
set(TXLIC_MONO ${TXLIC_DIR}/third_party/monocypher)
set(TXLIC_CORE_SOURCES
    ${TXLIC_DIR}/core/TxLicence.cpp
    ${TXLIC_MONO}/monocypher.c
    ${TXLIC_MONO}/monocypher-ed25519.c
    CACHE INTERNAL "Nucleo de TxSound Licencias v2 (verificacion)")
set(TXLIC_INCLUDE_DIRS ${TXLIC_DIR} ${TXLIC_DIR}/core ${TXLIC_MONO} CACHE INTERNAL "Cabeceras de TxSound Licencias v2")

if(NOT TARGET txlicence_core)
    add_library(txlicence_core STATIC EXCLUDE_FROM_ALL ${TXLIC_CORE_SOURCES})
    target_include_directories(txlicence_core PUBLIC ${TXLIC_INCLUDE_DIRS})
    target_compile_features(txlicence_core PUBLIC cxx_std_20)
    set_target_properties(txlicence_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(MSVC)
        # literales con acentos en UTF-8; runtime estatico (sin VCRUNTIME) como los plugins
        target_compile_options(txlicence_core PRIVATE /utf-8)
        set_target_properties(txlicence_core PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    if(WIN32)
        target_link_libraries(txlicence_core PUBLIC advapi32 shell32 ole32)
    endif()

    add_library(txlicence_issuer STATIC EXCLUDE_FROM_ALL
        ${TXLIC_DIR}/core/TxIssuer.cpp
        ${TXLIC_DIR}/core/TxIssuer.h)
    target_link_libraries(txlicence_issuer PUBLIC txlicence_core)
    if(MSVC)
        target_compile_options(txlicence_issuer PRIVATE /utf-8)
        set_target_properties(txlicence_issuer PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    if(WIN32)
        target_link_libraries(txlicence_issuer PUBLIC bcrypt)
    endif()
endif()
