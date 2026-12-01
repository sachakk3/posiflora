cmake_minimum_required(VERSION 3.16)
project(posiflora_pos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

qt_standard_project_setup()

qt_add_executable(posiflora_pos
    src/main.cpp
    src/order.h
    src/config.h
    src/orderservice.h src/orderservice.cpp
    src/mainwindow.h  src/mainwindow.cpp
    src/orderdialog.h src/orderdialog.cpp
)

target_link_libraries(posiflora_pos PRIVATE Qt6::Widgets Qt6::Network)
target_include_directories(posiflora_pos PRIVATE src)
