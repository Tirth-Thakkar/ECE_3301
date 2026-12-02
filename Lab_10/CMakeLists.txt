cmake_minimum_required(VERSION 3.21.1)
set(CMAKE_SYSTEM_NAME "Generic")

project(Lab_10 LANGUAGES C ASM)
set(CMAKE_EXECUTABLE_SUFFIX ".elf")

set(MCU_FLAGS "-mcpu=${MCU}")
add_compile_options(${MCU_FLAGS})
add_link_options(${MCU_FLAGS})
add_compile_definitions(_XTAL_FREQ=16000000UL)

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/core
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/interfaces
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/sensors
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/actuators
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/lcd/include
)

add_library(System OBJECT
    lib/core/System.c
)

add_library(ADC OBJECT
    lib/core/ADC.c
)

add_library(Button OBJECT
    lib/core/Button.c
)

add_library(Indicators OBJECT
    lib/core/Indicators.c
)

add_library(SPI OBJECT
    lib/interfaces/SPI.c
)

add_library(I2C OBJECT
    lib/interfaces/I2C.c
)

add_library(UART OBJECT
    lib/interfaces/UART.c
)

add_library(ICM20948 OBJECT
    lib/sensors/ICM20948.c
)

add_library(MotionSensor OBJECT
    lib/sensors/MotionSensor.c
)

add_library(BMP280 OBJECT
    lib/sensors/BMP280.c
)

add_library(Altimeter OBJECT
    lib/sensors/Altimeter.c
)

add_library(LCD OBJECT
    lib/lcd/src/LCD.c
)

add_library(Motor OBJECT
    lib/actuators/Motor.c
)

add_library(Servo OBJECT
    lib/actuators/Servo.c
)

add_library(Encoder OBJECT
    lib/actuators/Encoder.c
)

add_library(StateController OBJECT
    app/StateController.c
)

add_library(Dashboard OBJECT
    app/Dashboard.c
)

add_executable(Lab10_app
    app/main.c
)

target_sources(Lab10_app PRIVATE
    $<TARGET_OBJECTS:System>
    $<TARGET_OBJECTS:ADC>
    $<TARGET_OBJECTS:Button>
    $<TARGET_OBJECTS:Indicators>
    $<TARGET_OBJECTS:SPI>
    $<TARGET_OBJECTS:I2C>
    $<TARGET_OBJECTS:UART>
    $<TARGET_OBJECTS:ICM20948>
    $<TARGET_OBJECTS:MotionSensor>
    $<TARGET_OBJECTS:BMP280>
    $<TARGET_OBJECTS:Altimeter>
    $<TARGET_OBJECTS:LCD>
    $<TARGET_OBJECTS:Motor>
    $<TARGET_OBJECTS:Servo>
    $<TARGET_OBJECTS:Encoder>
    $<TARGET_OBJECTS:StateController>
    $<TARGET_OBJECTS:Dashboard>
)
