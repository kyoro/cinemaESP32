idf_component_register(
  SRCS src/render.cpp src/submit.cpp src/engine.cpp src/output.cpp src/surface.cpp src/kit.cpp src/play.cpp
       src/esp/run.cpp src/esp/ili9341.cpp src/esp/ft6336.cpp
  INCLUDE_DIRS include PRIV_INCLUDE_DIRS src/esp LDFRAGMENTS linker.lf
  PRIV_REQUIRES driver esp_driver_spi esp_driver_i2c esp_driver_ledc esp_driver_gpio esp_driver_usb_serial_jtag esp_partition esp_psram esp_timer vfs)
# -Wno-*: the code packs several short statements per line and leans on operator precedence in fixed-point expressions
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -ffast-math -fno-math-errno -Wno-misleading-indentation -Wno-parentheses -Wno-missing-field-initializers
  -fmacro-prefix-map=${COMPONENT_DIR}=cinema) # no paths of your computer in the firmware
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_20)
