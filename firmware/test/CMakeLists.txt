# HomeKnob – Host-Tests (laufen am PC, ohne Hardware, ohne Netzwerk, ohne LVGL)
#
#   cmake -S firmware/test -B firmware/test/build -G Ninja
#   cmake --build firmware/test/build
#   ctest --test-dir firmware/test/build --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(homeknob_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build-Typ" FORCE)
endif()

# Fehler wie Speicherüberläufe sofort finden (AddressSanitizer / UndefinedBehaviorSanitizer)
option(HOMEKNOB_SANITIZE "Tests mit Sanitizern bauen" ON)
if(HOMEKNOB_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
add_compile_options(-Wall -Wextra)

add_subdirectory(../components/homeknob_link "${CMAKE_BINARY_DIR}/homeknob_link")

enable_testing()
foreach(t test_json test_model test_link test_mdns)
  add_executable(${t} ${t}.c)
  target_link_libraries(${t} PRIVATE homeknob_link)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
