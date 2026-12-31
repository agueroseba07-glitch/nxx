cmake_minimum_required(VERSION 3.20)
project(nxx CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_compile_definitions(UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS)

add_executable(nxxLauncher WIN32 src/launcher.cpp)
target_link_libraries(nxxLauncher user32 gdi32 shell32)

add_library(nxx SHARED src/client.cpp)
target_link_libraries(nxx user32 gdi32 magnification)
