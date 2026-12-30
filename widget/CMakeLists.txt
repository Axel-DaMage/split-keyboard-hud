cmake_minimum_required(VERSION 3.16)
project(split-keyboard-hud LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Network)

add_executable(split-keyboard-hud
    src/main.cpp
    src/hidreader.cpp
    src/hidreader.h
    src/layoutmodel.cpp
    src/layoutmodel.h
    src/keyboardview.cpp
    src/keyboardview.h
    src/settingsdialog.cpp
    src/settingsdialog.h
)

target_link_libraries(split-keyboard-hud PRIVATE Qt6::Widgets Qt6::Gui Qt6::Network)

# layout.json ships next to the binary; allow override via --layout anyway
target_compile_definitions(split-keyboard-hud PRIVATE
    SPLIT_KB_LAYOUT_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../layout/layout.json")
