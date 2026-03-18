cmake_minimum_required(VERSION 3.18)
project(AudioMixerApp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 COMPONENTS Widgets QUIET)
if(Qt6_FOUND)
    set(QT_PACKAGE Qt6)
else()
    find_package(Qt5 COMPONENTS Widgets QUIET)
    if(Qt5_FOUND)
        set(QT_PACKAGE Qt5)
    endif()
endif()

add_executable(audio_mixer
    src/main.cpp
    src/wav_io.cpp
    src/audio_engine.cpp
    src/playback.cpp
    src/api_client.cpp
)

target_include_directories(audio_mixer PRIVATE include)

if(QT_PACKAGE)
    add_executable(audio_mixer_gui WIN32
        src/qt_main.cpp
        src/main_window.cpp
        src/timeline_widget.cpp
        include/main_window.hpp
        include/timeline_widget.hpp
        src/wav_io.cpp
        src/audio_engine.cpp
        src/playback.cpp
        src/api_client.cpp
    )
    target_include_directories(audio_mixer_gui PRIVATE include)
    set_target_properties(audio_mixer_gui PROPERTIES AUTOMOC ON)
else()
    message(WARNING "Qt Widgets not found. 'audio_mixer_gui' target will not be built.")
endif()

if(WIN32)
    target_link_libraries(audio_mixer PRIVATE winhttp winmm)
    if(QT_PACKAGE)
        target_link_libraries(audio_mixer_gui PRIVATE winhttp winmm ${QT_PACKAGE}::Widgets)
    endif()
endif()

if(MSVC)
    target_compile_options(audio_mixer PRIVATE /W4 /Zc:__cplusplus /permissive-)
    if(QT_PACKAGE)
        target_compile_options(audio_mixer_gui PRIVATE /W4 /Zc:__cplusplus /permissive-)
    endif()
else()
    target_compile_options(audio_mixer PRIVATE -Wall -Wextra -Wpedantic)
    if(QT_PACKAGE)
        target_compile_options(audio_mixer_gui PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
