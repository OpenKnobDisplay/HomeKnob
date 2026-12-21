# homeknob_app – App HomeKnob auf dem Gerät starten (nur ESP-IDF): Netz-Task mit Kennung, Version und
# Sprache, Haken für WLAN (hk_start.c) und das menuconfig-Menü „HomeKnob“ (Kconfig). Die Firmware HomeKnob
# und KnobOS binden dieselbe Komponente ein. Am PC (Simulator, Tests) gibt es sie nicht.
if(NOT ESP_PLATFORM)
  return()
endif()

idf_component_register(
  SRCS hk_start.c
  INCLUDE_DIRS include
  REQUIRES homeknob_ui homeknob_link waveshare_esp32p4_knob # hk_start.h: knob_app_t
  PRIV_REQUIRES knobcore log esp_app_format esp_hw_support)
