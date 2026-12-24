cmake_minimum_required(VERSION 3.22)

# All LCD variants use the classic ESP32-WROVER board.
set(IDF_TARGET "esp32" CACHE STRING "ESP32-CAM-LCD-XX target")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ESP32-CAM-LCD-XX-Unified-Camera)
