cmake_minimum_required(VERSION 3.21)
project(WaitYourTurn CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

# The SDK folder of a ViceHook release zip. Point this at a newer one to build against it.
set(VICEHOOK_SDK "${CMAKE_SOURCE_DIR}/SDK" CACHE PATH "ViceHook SDK folder (inc/ and lib/)")

add_library(WaitYourTurn SHARED
  src/plugin.cpp src/config.cpp src/core/scene.cpp src/core/guides.cpp src/core/panel.cpp src/overlay.cpp src/vicehook/game.cpp)
set_target_properties(WaitYourTurn PROPERTIES SUFFIX ".asi")
target_include_directories(WaitYourTurn PRIVATE "${VICEHOOK_SDK}/inc")
target_link_libraries(WaitYourTurn PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(WaitYourTurn PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(WaitYourTurn PRIVATE /W4 /WX /utf-8)
