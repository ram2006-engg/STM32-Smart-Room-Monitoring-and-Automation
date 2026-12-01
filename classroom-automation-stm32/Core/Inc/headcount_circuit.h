#ifndef HEADCOUNT_CIRCUIT_H
#define HEADCOUNT_CIRCUIT_H

#include <stdint.h>

void Headcount_Init(void);
void Headcount_Process(void);

extern volatile uint32_t headcount_value;
extern volatile uint32_t headcount_entries;
extern volatile uint32_t headcount_exits;

extern volatile uint32_t headcount_distance_cm;
extern volatile uint32_t headcount_distance2_cm;

extern volatile uint32_t headcount_echo_errors;
extern volatile uint32_t headcount_sensor1_echo_errors;
extern volatile uint32_t headcount_sensor2_echo_errors;

extern volatile uint8_t headcount_ultrasonic_active;
extern volatile uint8_t headcount_ultrasonic2_active;

extern volatile uint8_t headcount_sensor1_error_code;
extern volatile uint8_t headcount_sensor2_error_code;
extern volatile uint8_t headcount_state;

#endif
