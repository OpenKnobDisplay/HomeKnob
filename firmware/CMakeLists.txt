# HomeKnob – ESP-IDF-Projekt für den Waveshare ESP32-P4 Knob (Touch-AMOLED 1,75")
#
#   source ~/.espressif/tools/activate_idf_v6.1.1.sh
#   idf.py -C firmware build
#   idf.py -C firmware -p /dev/cu.usbmodem… -b 921600 flash
#
# ESP-IDF sucht Komponenten in main/ und components/. LVGL und KnobCore (Board und Kern) stehen in
# main/idf_component.yml; idf.py lädt sie beim ersten Bauen nach managed_components/.
# sim/ und test/ sind PC-Projekte und gehören nicht zu diesem Build.

cmake_minimum_required(VERSION 3.16)

# ccache (falls installiert): baut nach Änderungen an sdkconfig nur neu, was die Werte wirklich nutzt
find_program(HK_CCACHE ccache)
if(HK_CCACHE)
  set(CCACHE_ENABLE 1)
endif()

# Versionsnummer aus version.txt und git (cmake/version.cmake)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/version.cmake")
sk_firmware_version(PROJECT_VER)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/version.txt")
foreach(git_file logs/HEAD packed-refs)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../.git/${git_file}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../.git/${git_file}")
  endif()
endforeach()

# KnobCore kommt von GitHub über den Komponenten-Manager. Lokal am Kern entwickeln: KNOBCORE_PATH auf die
# Arbeitskopie setzen; lokale Komponenten gleichen Namens haben Vorrang.
if(DEFINED ENV{KNOBCORE_PATH})
  set(EXTRA_COMPONENT_DIRS "$ENV{KNOBCORE_PATH}/knobcore" "$ENV{KNOBCORE_PATH}/boards/waveshare_esp32p4_knob"
                           "$ENV{KNOBCORE_PATH}/components/esp-extconn")
  message(STATUS "KnobCore lokal: $ENV{KNOBCORE_PATH}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(homeknob)

# esp_lv_decoder bindet LVGL-Interna ein, die mit eingeschalteter PPA den PPA-Treiber brauchen
if(TARGET lvgl_docoder_lib)
  target_link_libraries(lvgl_docoder_lib PRIVATE idf::esp_driver_ppa)
endif()
