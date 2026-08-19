cmake_minimum_required(VERSION 3.16)

# Pico-GB 移植：Waveshare ESP32-S3-RLCD-4.2 + CardKB
# Game Boy DMG 模拟器（Peanut-GB 核心）
set(EXTRA_COMPONENT_DIRS components)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(rlcd_gb)
