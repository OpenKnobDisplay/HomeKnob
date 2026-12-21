# homeknob_ui – die App HomeKnob als Modul des Kerns (Repo KnobCore, ui_module.h).
#
# Nur für ESP-IDF: Der Simulator sammelt die Dateien selbst ein (sim/homeknob.cmake).
if(NOT ESP_PLATFORM)
  message(FATAL_ERROR "homeknob_ui: diese Datei ist nur für ESP-IDF; der Simulator baut sim/")
endif()

# Alle .c-Dateien wie im Simulator; nach einer neuen Datei einmal neu konfigurieren
file(GLOB UI_SRCS "${CMAKE_CURRENT_LIST_DIR}/*.c")

idf_component_register(
  SRCS ${UI_SRCS}
  INCLUDE_DIRS include
  PRIV_INCLUDE_DIRS .
  REQUIRES knobcore lvgl homeknob_link
  PRIV_REQUIRES pthread esp_driver_ppa esp_mm) # LVGL-Interna; mit PPA binden die driver/ppa.h und esp_cache.h ein
