# homeknob_link – Protokoll zum Server (JSON, Modell, Ablauf, WebSocket, Netz-Task).
# Gerät: ESP-IDF-Komponente. PC (Simulator, Host-Tests): gewöhnliche Bibliothek.
set(HK_LINK_SRCS hk_json.c hk_model.c hk_link.c hk_ws.c hk_task.c hk_mdns.c)

if(ESP_PLATFORM)
  idf_component_register(SRCS ${HK_LINK_SRCS} INCLUDE_DIRS include REQUIRES lwip pthread)
  return()
endif()

add_library(homeknob_link STATIC ${HK_LINK_SRCS})
target_include_directories(homeknob_link PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(homeknob_link PUBLIC m Threads::Threads)
