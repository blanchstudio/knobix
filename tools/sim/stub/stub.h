#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "config.h"
#define PROGMEM
#define SAFE_RANGE 0x7E00
#define KC_NO 0
#define MATRIX_ROWS 5
#define MATRIX_COLS 4
#define NO_LED 255
#define LAYOUT(...) { __VA_ARGS__ }
typedef struct { struct { bool pressed; } event; } keyrecord_t;
typedef struct { uint8_t matrix_co[MATRIX_ROWS][MATRIX_COLS]; } led_config_t;
extern led_config_t g_led_config;
uint32_t timer_read32(void); uint32_t timer_elapsed32(uint32_t); uint16_t timer_read(void); uint16_t timer_elapsed(uint16_t);
void rgb_matrix_set_color(int, uint8_t, uint8_t, uint8_t);
#define rgb_matrix_enable_noeeprom()
#define rgb_matrix_mode_noeeprom(x)
#define rgb_matrix_sethsv_noeeprom(a,b,c)
