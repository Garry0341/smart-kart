cmake_minimum_required(VERSION 3.16)

# 固定目标芯片: ESP32-C3 (必须在 include project.cmake 之前设置)
# 避免 idf.py 从 sdkconfig.defaults "猜测" target 时的编译器探测 bug
set(IDF_TARGET "esp32c3")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(pedal_ecu)
