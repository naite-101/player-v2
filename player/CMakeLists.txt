cmake_minimum_required(VERSION 3.5)

project(player LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# QtCreator supports the following variables for Android, which are identical to qmake Android variables.
# Check http://doc.qt.io/qt-5/deployment-android.html for more information.
# They need to be set before the find_package(Qt5 ...) call.

#if(ANDROID)
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
#    if (ANDROID_ABI STREQUAL "armeabi-v7a")
#        set(ANDROID_EXTRA_LIBS
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libcrypto.so
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libssl.so)
#    endif()
#endif()

find_package(Qt5 COMPONENTS Widgets REQUIRED)
find_package(Qt5 COMPONENTS Widgets Multimedia REQUIRED)   # 原来是 Widgets，加 Multimedia

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBAV REQUIRED IMPORTED_TARGET
    libavformat libavcodec libavutil libswscale libswresample)


if(ANDROID)
  add_library(player SHARED
    main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/mainwindow.ui
    demos/stream_demos.cpp
    core/videodecoder.cpp
  )
else()
  add_executable(player
    main.cpp
    ui/mainwindow.cpp
    ui/mainwindow.h
    ui/mainwindow.ui
    demos/stream_demos.cpp
    core/videodecoder.cpp
    core/videodecoder.h
    core/audiodecoder.cpp
    core/audiodecoder.h
    )

endif()

target_link_libraries(player PRIVATE Qt5::Widgets)
target_link_libraries(player PRIVATE Qt5::Multimedia)      # QAudioOutput 在这个库里

target_link_libraries(player PRIVATE PkgConfig::LIBAV)

