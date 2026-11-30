#pragma once

#include "sdkconfig.h" // Generate by ESP-IDF framework to access configuration options

/* DVP and SCCB mapping for the ESP32-S3-CAM N16R8 sold by Future Electronics Egypt.
 * The seller does not document camera PWDN or RESET GPIOs. Leave both undriven.
 * The sensor is probed over SCCB at boot.
 */
#define CAMERA_XCLK_HZ 20000000 // External clock supplied from ESP-32 to the camera sensor

#define CAMERA_GPIO_PWDN     (-1)
#define CAMERA_GPIO_RESET    (-1)
#define CAMERA_GPIO_XCLK     15
#define CAMERA_GPIO_SCCB_SDA 4
#define CAMERA_GPIO_SCCB_SCL 5
#define CAMERA_GPIO_D0       11
#define CAMERA_GPIO_D1       9
#define CAMERA_GPIO_D2       8
#define CAMERA_GPIO_D3       10
#define CAMERA_GPIO_D4       12
#define CAMERA_GPIO_D5       18
#define CAMERA_GPIO_D6       17
#define CAMERA_GPIO_D7       16
#define CAMERA_GPIO_VSYNC    6
#define CAMERA_GPIO_HREF     7
#define CAMERA_GPIO_PCLK     13

/* The frame sensor-pod wiring is the default. Select the alternate only for that physical harness. */
#if CONFIG_EDIOS_MIC_STARTUP_PINS
#define MICROPHONE_GPIO_SCK 14
#define MICROPHONE_GPIO_WS  21
#define MICROPHONE_GPIO_SD  47
#else
#define MICROPHONE_GPIO_SCK 41
#define MICROPHONE_GPIO_WS  40
#define MICROPHONE_GPIO_SD  39
#endif
