# SPDX-License-Identifier: MIT

target_sources(app PRIVATE src/behaviors/behavior_battery_led.c)

# Add a per-press timing snapshot to the existing ZMK hold-tap driver. The
# west checkout is disposable in CI. Keep the stock behavior IDs and metadata.
# Do not modify the settings_reset build.
if(CONFIG_ZMK_CUSTOM_SETTINGS AND CONFIG_ZMK_RUNTIME_COMBO)
  include(${CMAKE_CURRENT_LIST_DIR}/src/champad_hold_tap.cmake)
endif()
