# 邢台站 N 比例沙盘固件（ESP-IDF 5.x，目标芯片 ESP32-C3）
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# u8g2：启用 u8x8->pins[] 引脚表（两块屏各用一个实例，SDA 不同）。必须全局定义，保证结构体布局一致。
idf_build_set_property(COMPILE_DEFINITIONS "U8X8_USE_PINS" APPEND)
project(xingtai_station)
