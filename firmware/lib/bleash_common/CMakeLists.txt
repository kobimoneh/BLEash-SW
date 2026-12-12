if(CONFIG_BLEASH_COMMON)
  zephyr_library()
  zephyr_include_directories(include)
  zephyr_library_sources(
    src/alert_sm.c
    src/rssi_filter.c
    src/bleash_uuid.c
  )
  zephyr_library_sources_ifdef(CONFIG_BLEASH_BATTERY src/battery.c)
  zephyr_library_sources_ifdef(CONFIG_BLEASH_LED src/led.c)
endif()
