cmake_minimum_required(VERSION 3.20.0)
# Make the BLEash module (boards + common library) visible to the build.
list(APPEND ZEPHYR_EXTRA_MODULES ${CMAKE_CURRENT_LIST_DIR}/../..)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(bleash_tag)

target_sources(app PRIVATE src/main.c src/gatt.c)
