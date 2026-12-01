#ifndef MOTION_DETECTION_H
#define MOTION_DETECTION_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Current motion state:
 *
 * 0 = no motion
 * 1 = motion detected
 */
extern volatile uint8_t pir_motion_detected;

/* Initialize PA0 and EXTI0 */
void PIR_Motion_Init(void);

/* Read the current motion state */
uint8_t PIR_Motion_IsDetected(void);

#endif
