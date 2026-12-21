# HomeKnob – PC-Simulator (LVGL + SDL2)
#
# Baut dieselben Komponenten (components/homeknob_*) wie die Firmware. Fenster, Maus und Tastatur liefert
# KnobCore (knob_sim); hier stehen nur Optionen, Netz-Start und Demo.
#
#   cmake -S firmware/sim -B firmware/sim/build -G Ninja
#   cmake --build firmware/sim/build
#   firmware/sim/build/homeknob_sim --hk-demo

cmake_minimum_required(VERSION 3.16)
project(homeknob_sim C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build-Typ" FORCE)
endif()

set(FW_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(KNOB_SIM ON CACHE BOOL "" FORCE)
include("${FW_DIR}/cmake/knobcore.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/homeknob.cmake") # homeknob_link, homeknob_ui, homeknob_sim_app

add_executable(homeknob_sim main.c)
target_link_libraries(homeknob_sim PRIVATE homeknob_sim_app knob_sim homeknob_ui lvgl m pthread)
