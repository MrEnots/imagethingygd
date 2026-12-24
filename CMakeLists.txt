cmake_minimum_required(VERSION 3.29)
project(GDArtImporter VERSION 1.4.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set; install Geode SDK v6.1.0 first.")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
add_library(${PROJECT_NAME} SHARED src/main.cpp)
target_link_libraries(${PROJECT_NAME} windowscodecs ole32 comdlg32 user32 mfplat mfreadwrite mfuuid)
setup_geode_mod(${PROJECT_NAME})


