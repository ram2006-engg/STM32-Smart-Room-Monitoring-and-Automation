#ifndef LIGHT_DETECTION_H
#define LIGHT_DETECTION_H

#include <stdint.h>

extern volatile uint8_t light_adc_error;

/* PA1 / Arduino A1: analog light sensor output */
void light_detection_Init(void);

/* Returns the averaged ADC reading, 0–4095. */
uint16_t LightDetection_ReadRaw(void);

/* Compatibility function: reads only; it does not control an LED or GPIO. */
uint16_t LightDetection_Process(void);

#endif
