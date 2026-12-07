cmake_minimum_required(VERSION 3.22)
project(obs-lpd8-rhythm-fx VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 COMPONENTS Widgets REQUIRED)

if(NOT WIN32)
    message(WARNING "Ez a konfiguráció elsősorban Windows (WinMM + MSVC) buildre van optimalizálva.")
endif()

# OBS Studio libobs keresése vagy manuális megadása
set(LIBOBS_INCLUDE_DIR "" CACHE PATH "Path to libobs include directory")
set(LIBOBS_LIB "" CACHE FILEPATH "Path to obs.lib")
set(OBS_FRONTEND_INCLUDE_DIR "" CACHE PATH "Path to obs-frontend-api include directory")
set(OBS_FRONTEND_LIB "" CACHE FILEPATH "Path to obs-frontend-api.lib")

if(NOT LIBOBS_INCLUDE_DIR OR NOT LIBOBS_LIB)
    find_package(libobs QUIET)
endif()

set(PLUGIN_SOURCES
    src/plugin-main.cpp
    src/midi/midi_engine.hpp
    src/midi/midi_engine.cpp
    src/midi/lpd8_controller.hpp
    src/midi/lpd8_controller.cpp
    src/modulation/lfo_engine.hpp
    src/modulation/lfo_engine.cpp
    src/modulation/audio_reactive.hpp
    src/modulation/audio_reactive.cpp
    src/filter/effect_registry.hpp
    src/filter/effect_registry.cpp
    src/filter/rhythm_filter.hpp
    src/filter/rhythm_filter.cpp
    src/ui/lpd8_dock.hpp
    src/ui/lpd8_dock.cpp
    src/ui/midi_settings_dialog.hpp
    src/ui/midi_settings_dialog.cpp
)

add_library(${PROJECT_NAME} MODULE ${PLUGIN_SOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LIBOBS_INCLUDE_DIR}
    ${OBS_FRONTEND_INCLUDE_DIR}
)

target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Widgets)

if(TARGET OBS::libobs)
    target_link_libraries(${PROJECT_NAME} PRIVATE OBS::libobs)
elseif(LIBOBS_LIB)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${LIBOBS_LIB})
endif()

if(OBS_FRONTEND_LIB)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${OBS_FRONTEND_LIB})
endif()

if(WIN32)
    target_compile_definitions(${PROJECT_NAME} PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
    target_link_libraries(${PROJECT_NAME} PRIVATE winmm)
endif()

set_target_properties(${PROJECT_NAME} PROPERTIES
    PREFIX ""
    FOLDER "plugins"
)

# Data fájlok másolása build után
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/data"
        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/data"
)
