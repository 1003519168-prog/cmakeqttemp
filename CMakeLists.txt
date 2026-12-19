cmake_minimum_required(VERSION 3.16)
project(QuickEditQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTORCC OFF)
set(CMAKE_AUTOUIC OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_add_executable(QuickEditQt
    main.cpp
)

target_link_libraries(QuickEditQt PRIVATE Qt6::Widgets)

set_target_properties(QuickEditQt PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
    QT_ANDROID_MIN_SDK_VERSION 23
    QT_ANDROID_TARGET_SDK_VERSION 34
    QT_ANDROID_VERSION_CODE 1
    QT_ANDROID_VERSION_NAME "1.0.0"
)
