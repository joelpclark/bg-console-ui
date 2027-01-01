cmake_minimum_required(VERSION 3.20)
project(bg-console-ui CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# No separate Visual C++ runtime needed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/W4 /WX /utf-8)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

add_library(BGConsoleUI SHARED
  src/main.cpp src/menus.cpp src/walk.cpp src/follow.cpp src/movement.cpp)

# A build that walks by itself, to check the mod without a controller.
option(SELF_TEST "Walk in all directions without a controller" OFF)
if(SELF_TEST)
  target_compile_definitions(BGConsoleUI PRIVATE BGCUI_SELF_TEST)
  target_include_directories(BGConsoleUI PRIVATE src)
endif()

enable_testing()
add_executable(stick_test tests/stick_test.cpp)
target_include_directories(stick_test PRIVATE src)
add_test(NAME stick COMMAND stick_test)
add_executable(formation_test tests/formation_test.cpp)
target_include_directories(formation_test PRIVATE src)
add_test(NAME formation COMMAND formation_test)
add_executable(menu_test tests/menu_test.cpp)
target_include_directories(menu_test PRIVATE src)
add_test(NAME menu COMMAND menu_test)
