idf_component_register(
  SRCS main.cpp wires.cpp
  INCLUDE_DIRS .
  PRIV_REQUIRES supreme esp_driver_gpio esp_driver_i2c esp_driver_spi esp_driver_uart
                esp_driver_usb_serial_jtag esp_system)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
