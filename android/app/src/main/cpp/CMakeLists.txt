cmake_minimum_required(VERSION 3.22)
project(cgcalc CXX)

# The shared C++ code of the repository: engine, settings, UI model
set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../src)
add_library(cgcalc SHARED
    jni.cpp
    ${SRC}/Calc.cpp
    ${SRC}/Settings.cpp
    ${SRC}/model/UiModel.cpp
    ${SRC}/model/UiCommands.cpp
    ${SRC}/model/UiDisplay.cpp)
target_include_directories(cgcalc PRIVATE ${SRC})
target_compile_options(cgcalc PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(cgcalc log)
