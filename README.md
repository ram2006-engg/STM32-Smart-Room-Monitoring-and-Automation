# STM32 Smart Room Monitoring and Automation

A room monitoring and control prototype built with the **NUCLEO-F401RE (STM32F401RE)**. The firmware reads temperature, humidity, light level, motion, and occupancy; shows system information on an OLED; and controls a fan and light. Firmware is written in C using STM32 peripheral registers/CMSIS.

> Before publishing, verify the pin map and variable names against your final source code. Replace the sample image paths with photos of your actual hardware.

## Features

- DHT22 temperature and humidity monitoring.
- LDR-based room brightness measurement using ADC.
- PIR-based motion detection.
- Two HC-SR04 sensors for entry/exit direction estimation.
- OLED display for sensor readings and headcount.
- Automatic lighting when motion is detected in a dark room.
- PWM fan speed control through a MOSFET.
- Software manual overrides through STM32CubeIDE Live Expressions.

## Demo

Add your photos to an images/ folder and update the file names below.

![Completed hardware setup](<img width="3120" height="4160" alt="STM32" src="https://github.com/user-attachments/assets/8dc4614f-710b-4f2e-92a8-a80c40dd404c" />
)

*Completed prototype.*

## Hardware

- NUCLEO-F401RE
- DHT22 sensor
- LDR module or LDR voltage divider
- PIR motion sensor
- Two HC-SR04 ultrasonic sensors
- I2C OLED display
- 5 V DC fan/motor and suitable external 5 V supply
- IRLZ44N MOSFET, flyback diode, gate resistor and pull-down resistor
- Resistors for the LDR and Echo voltage dividers
- Breadboard and jumper wires

## Pin map

This is the wiring map from the described build; confirm each assignment with the final firmware.

| Function | STM32 pin | Board label / note |
|---|---|---|
| DHT22 data | PB5 | D4 |
| PIR output | PA0 | A0 |
| LDR analog output | PA1 | A1 / ADC1 channel 1 |
| OLED SCL | PB8 | D15 |
| OLED SDA | PB9 | D14 |
| HC-SR04 #1 TRIG | PB10 | D6 |
| HC-SR04 #1 ECHO | PA4 | A2, voltage divider |
| HC-SR04 #2 TRIG | PA7 | D11 |
| HC-SR04 #2 ECHO | PA6 | D12, voltage divider |
| Fan PWM | PB6 | D10 / TIM4_CH1 |
| Light PWM | PA8 | D7 / TIM1_CH1 |

**Electrical note:** HC-SR04 Echo may output 5 V. Use a resistor divider to reduce each Echo signal to a safe 3.3 V level before it reaches the STM32. Power the fan from its external supply, not an STM32 GPIO. Connect the external supply ground to STM32 ground. Place the flyback diode across the motor, with its striped cathode toward +5 V.

## System operation

### Sensor reading and display

The main program initializes the sensor interfaces, ADC, timers, and OLED. It periodically reads the DHT22, samples the LDR, checks the PIR, and processes both ultrasonic sensors. The OLED is refreshed with the latest readings and room status.

In this build, the observed LDR polarity is **low ADC reading = bright** and **high ADC reading = dark**. Calibrate thresholds in the actual room.

### Headcount

The firmware uses the order in which the two sensing points detect a person:

- Sensor 1 followed by Sensor 2: count an entry.
- Sensor 2 followed by Sensor 1: count an exit.

It updates entry, exit, and current occupancy counters. Timing and clearance checks reduce repeated counts. This approach assumes people pass through one at a time along the expected path; simultaneous detections or close-following people can make direction ambiguous.

### Automatic light

The light is turned on when motion is detected **and** the LDR indicates darkness. Motion in a bright room does not turn on the light. Separate dark/bright thresholds can reduce flickering near the boundary.

### PWM fan and override

A timer generates PWM on PB6. The PWM drives the MOSFET gate, and the MOSFET switches current from the external supply through the fan. A higher duty cycle generally increases motor speed; a lower duty cycle reduces it.

In automatic mode, the firmware compares temperature and humidity with configured limits. It raises fan duty when conditions are high and lowers it when both readings fall below the lower limits. Separate thresholds provide hysteresis.

For manual testing, enable the fan override in Live Expressions and change the duty value. Disable it to return to automatic mode. The described firmware used names similar to:

- manual_fan_override_enable
- manual_fan_duty_percent
- manual_led_override_enable
- manual_led_duty_percent

Use the exact names in your source. Test fan duty at 0%, 25%, 50%, and 75%. Motor speed may not vary linearly with duty because of starting torque and load.

## Build and test

Open the STM32CubeIDE project, build it, connect the NUCLEO-F401RE through USB, and flash it using the board's ST-LINK debugger. Include the full project source and configuration in this repository, not only the compiled binary.

Test in stages:

1. Verify OLED output.
2. Check DHT22 readings and LDR ADC values.
3. Test PIR motion detection.
4. Test each ultrasonic sensor separately, then test entry/exit sequences.
5. Test fan PWM at several manual duty values with the external motor supply.
6. Verify automatic fan and light behavior after calibrating thresholds.


## Limitations

- Ultrasonic headcount can be inaccurate when multiple people pass together or both sensors trigger nearly simultaneously.
- DHT22 updates are relatively slow.
- LDR thresholds depend on sensor placement and ambient lighting.
- PWM provides approximate speed control. Closed-loop RPM control would require a speed sensor.
- Confirm the MOSFET can switch the motor current with a 3.3 V gate signal; check its datasheet and temperature during testing.

## Author and license

Ramith, Sai Suhas potturi, Kanishk, Asim.
