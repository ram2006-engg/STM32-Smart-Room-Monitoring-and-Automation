#ifndef TEMPARATURE_SENSOR_H
#define TEMPARATURE_SENSOR_H

#include <stdint.h>
#include "stm32f4xx.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Driver error codes:
 *
 * 0 = successful reading
 * 1 = sensor handshake failed
 * 2 = timeout while reading data bits
 * 3 = checksum failed
 * 4 = invalid function argument
 */
extern volatile uint8_t dht22_driver_error;

/*
 * Five raw bytes received from the sensor.
 * These are useful for debugging in Live Expressions.
 */
extern volatile uint8_t dht22_raw_data[5];

/* TIM2 microsecond timebase. */
void TIM2_Init(void);
void Delay_us(uint32_t us);

/* DHT22 DATA pin control on PB5 / Arduino D4. */
void DHT22_Set_Pin_Output(void);
void DHT22_Set_Pin_Input(void);

/*
 * Read temperature and humidity.
 *
 * Returns:
 * 1 = success
 * 0 = failure
 */
uint8_t DHT22_Read_Data(
    float *temperature_c,
    float *humidity_percent
);

#ifdef __cplusplus
}
#endif

#endif /* TEMPARATURE_SENSOR_H */
