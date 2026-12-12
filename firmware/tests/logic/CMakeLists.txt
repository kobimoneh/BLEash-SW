cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(bleash_logic_test)

# Test the pure-C logic directly (no BLE, no hardware).
set(LIB ${CMAKE_CURRENT_LIST_DIR}/../../lib/bleash_common)
target_include_directories(app PRIVATE ${LIB}/include)
target_sources(app PRIVATE
  src/main.c
  ${LIB}/src/alert_sm.c
  ${LIB}/src/rssi_filter.c
)
