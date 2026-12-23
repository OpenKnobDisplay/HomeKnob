# homeknob_link – Protokoll zum Server (JSON, Modell, Ablauf, WebSocket, Netz-Task).
# Gerät: ESP-IDF-Komponente. PC (Simulator, Host-Tests): gewöhnliche Bibliothek.
set(HK_LINK_SRCS hk_json.c hk_model.c hk_link.c hk_ws.c hk_task.c hk_mdns.c)

if(ESP_PLATFORM)
  idf_component_register(SRCS ${HK_LINK_SRCS} INCLUDE_DIRS include REQUIRES knobcore lwip pthread)
  return()
endif()

if(NOT TARGET knob_base) # Host-Tests: der Simulator hat KnobCore schon geladen
  include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/knobcore.cmake")
endif()
add_library(homeknob_link STATIC ${HK_LINK_SRCS})
target_include_directories(homeknob_link PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(homeknob_link PUBLIC m Threads::Threads knob_base)
