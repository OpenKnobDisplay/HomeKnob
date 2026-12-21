# homeknob.cmake – App HomeKnob für PC-Builds (Simulator), auch zum Einbinden in KnobOS.
#
# Voraussetzung: KnobCore ist geladen (cmake/knobcore.cmake mit KNOB_SIM=ON). Danach gibt es:
#   homeknob_link    Protokoll und Netz (components/homeknob_link, ohne LVGL)
#   homeknob_ui      die App als Modul des Kerns (components/homeknob_ui)
#   homeknob_sim_app Optionen, Netz-Start und Demo im Simulator (hk_sim.h)
include_guard(GLOBAL)

get_filename_component(HOMEKNOB_FW_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(HOMEKNOB_FW_DIR "${HOMEKNOB_FW_DIR}")

add_subdirectory("${HOMEKNOB_FW_DIR}/components/homeknob_link" "${CMAKE_BINARY_DIR}/homeknob_link")

set(_hk_ui "${HOMEKNOB_FW_DIR}/components/homeknob_ui")
file(GLOB _hk_ui_src CONFIGURE_DEPENDS "${_hk_ui}/*.c")
add_library(homeknob_ui STATIC ${_hk_ui_src})
target_include_directories(homeknob_ui PUBLIC "${_hk_ui}/include" PRIVATE "${_hk_ui}")
target_link_libraries(homeknob_ui PUBLIC knob_ui lvgl homeknob_link)
knob_add_lang("${_hk_ui}/lang")

set(_hk_sim "${HOMEKNOB_FW_DIR}/sim")
add_library(homeknob_sim_app STATIC "${_hk_sim}/hk_sim.c")
target_include_directories(homeknob_sim_app PUBLIC "${_hk_sim}")
target_link_libraries(homeknob_sim_app PUBLIC knob_sim homeknob_ui)
