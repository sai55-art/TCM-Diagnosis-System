cmake_minimum_required(VERSION 3.12)

include(pico_sdk_import.cmake)

project(as6221 C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialize the SDK
pico_sdk_init()

add_executable(as6221 main.c AS6221.c)

pico_add_extra_outputs(as6221)

#Pull in our pico_stdlib which aggregates commonly used features
target_link_libraries(as6221 pico_stdlib hardware_i2c)

# enable usb output, disable uart output
pico_enable_stdio_usb(as6221 1)
pico_enable_stdio_uart(as6221 0)

