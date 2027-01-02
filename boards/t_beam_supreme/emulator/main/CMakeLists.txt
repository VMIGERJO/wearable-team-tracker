set(CHIPS ../../../../simulation/chips)
idf_component_register(
  SRCS
    main.cpp
    ../../simulated_supreme.cpp
    ${CHIPS}/bench_board.cpp
    ${CHIPS}/chips.cpp
    ${CHIPS}/simulated_sx1262.cpp
  INCLUDE_DIRS ../.. ${CHIPS}
  PRIV_REQUIRES supreme esp_driver_uart esp_system)
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c++17 -Wall -Wextra)
