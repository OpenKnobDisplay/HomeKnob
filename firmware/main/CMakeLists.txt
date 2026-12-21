# main – Einstieg der Firmware (app_main) für die App HomeKnob.
#
# Hardware und allgemeinen Ablauf übernimmt das Board von KnobCore (knob_start). Den Start der App
# (Netz-Task, menuconfig „HomeKnob“) bringt die Komponente homeknob_app mit; KnobOS nutzt sie auch.
idf_component_register(
  SRCS main.c
  INCLUDE_DIRS .
  REQUIRES waveshare_esp32p4_knob knobcore homeknob_app
  PRIV_REQUIRES esp_app_format)
