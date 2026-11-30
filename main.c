
#include <stdio.h>
#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"

// RP2350B (QFN-80)
#define HALL_X_PIN 42
#define HALL_Y_PIN 41
#define HALL_X_MIN_PIN 40
#define HALL_Y_MIN_PIN 43

#define HALL_X_ADC 2
#define HALL_Y_ADC 1
#define HALL_X_MIN_ADC 0
#define HALL_Y_MIN_ADC 3

int position;

// ADC settings
#define ADC_VREF 3.300f
#define ADC_MAX 4095.0f

// 2.0 = equal-resistor voltage divider
// 1.0 = no divider
#define DIVIDER_RATIO 2.0f

// Independent voltage calibration
#define X_GAIN 1.0f
#define X_OFFSET 0.0f

#define Y_GAIN 1.0f
#define Y_OFFSET 0.11f

#define X_MIN_GAIN 1.0f
#define X_MIN_OFFSET 0.08f

#define Y_MIN_GAIN 1.0f
#define Y_MIN_OFFSET 0.09f

// Measurement configuration
#define NUM_SAMPLES 64
#define UPDATE_INTERVAL_MS 50

typedef struct {
    float voltage;
    float min_voltage;
    float max_voltage;
} HallSensor;

float read_adc_average(uint channel) {
    uint32_t sum = 0;

    adc_select_input(channel);

    // Discard first conversion after switching channels
    (void)adc_read();

    for (int i = 0; i < NUM_SAMPLES; i++) {
        sum += adc_read();
    }

    return (float)sum / NUM_SAMPLES;
}

float adc_to_voltage(float adc_count,
                     float gain,
                     float offset) {

    float adc_voltage =
        (adc_count / ADC_MAX) * ADC_VREF;

    float sensor_voltage =
        adc_voltage * DIVIDER_RATIO;

    return sensor_voltage * gain + offset;
}

void update_sensor(HallSensor *sensor,
                   float voltage) {

    sensor->voltage = voltage;

    if (voltage < sensor->min_voltage)
        sensor->min_voltage = voltage;

    if (voltage > sensor->max_voltage)
        sensor->max_voltage = voltage;
}

int main(void) {
    stdio_init_all();

    adc_init();
    adc_gpio_init(HALL_X_PIN);
    adc_gpio_init(HALL_Y_PIN);
    adc_gpio_init(HALL_X_MIN_PIN);
    adc_gpio_init(HALL_Y_MIN_PIN);


    sleep_ms(1000);

    // Initial measurements
    float x_initial = adc_to_voltage(
        read_adc_average(HALL_X_ADC),
        X_GAIN, X_OFFSET
    );

    float y_initial = adc_to_voltage(
        read_adc_average(HALL_Y_ADC),
        Y_GAIN, Y_OFFSET
    );

    float x_min_initial = adc_to_voltage(
        read_adc_average(HALL_X_MIN_ADC),
        X_MIN_GAIN, X_MIN_OFFSET
    );

    float y_min_initial = adc_to_voltage(
        read_adc_average(HALL_Y_MIN_ADC),
        Y_MIN_GAIN, Y_MIN_OFFSET
    );

    HallSensor x_sensor = {
        x_initial, x_initial, x_initial
    };

    HallSensor y_sensor = {
        y_initial, y_initial, y_initial
    };
    HallSensor x_min_sensor = {
        x_min_initial, x_min_initial, x_min_initial
    };

    HallSensor y_min_sensor = {
        y_min_initial, y_min_initial, y_min_initial
    };

    while (true) {

        float x_min_voltage = adc_to_voltage(
            read_adc_average(HALL_X_MIN_ADC),
            X_MIN_GAIN, X_MIN_OFFSET
        );

        float y_min_voltage = adc_to_voltage(
            read_adc_average(HALL_Y_MIN_ADC),
            Y_MIN_GAIN, Y_MIN_OFFSET
        );
        float x_voltage = adc_to_voltage(
            read_adc_average(HALL_X_ADC),
            X_GAIN, X_OFFSET
        );

        float y_voltage = adc_to_voltage(
            read_adc_average(HALL_Y_ADC),
            Y_GAIN, Y_OFFSET
        );

        update_sensor(&x_sensor, x_voltage);
        update_sensor(&y_sensor, y_voltage);
        update_sensor(&x_min_sensor, x_min_voltage);
        update_sensor(&y_min_sensor, y_min_voltage);

        if((x_min_sensor.voltage < 2.6) & (x_min_sensor.voltage > 2.4) & 
            (y_min_sensor.voltage < 2.6) & (y_min_sensor.voltage > 2.4) &
            (x_sensor.voltage < 2.6) & (x_sensor.voltage > 2.4) & 
            (y_sensor.voltage < 2.6) & (y_sensor.voltage > 2.4)
        ) position = 0;
        else if (x_min_sensor.voltage > 2.8) position = 9;
        else if (x_sensor.voltage > 2.8) position = 3;
        else if (y_min_sensor.voltage > 2.8) position = 6;
        else if (y_sensor.voltage > 2.8) position = 12;
        else if (y_sensor.voltage > 2.5 & x_sensor.voltage > 2.5) position = 2;
        else if (y_sensor.voltage > 2.5 & x_min_sensor.voltage > 2.5) position = 11;
        else if (y_min_sensor.voltage > 2.5 & x_sensor.voltage > 2.5) position = 5;
        else if (y_min_sensor.voltage > 2.5 & x_min_sensor.voltage > 2.5) position = 7;
        else position = -1;

        /* printf(
            "X: %.4f V [%.4f - %.4f] | "
            "Y: %.4f V [%.4f - %.4f]\n",
            x_sensor.voltage,
            x_sensor.min_voltage,
            x_sensor.max_voltage,
            y_sensor.voltage,
            y_sensor.min_voltage,
            y_sensor.max_voltage
        ); */
        printf(
            "XMIN: %.4f V | X: %.4f V "
            "YMIN: %.4f V | Y:%.4f | Position: %d\n",
            x_min_sensor.voltage,
            x_sensor.voltage,
            y_min_sensor.voltage,
            y_sensor.voltage, position
           
        );

        sleep_ms(UPDATE_INTERVAL_MS);
    }
}