#include <stdio.h>

//////////////////////////////////////////////////////////////////////////////

const char* username = "rwarring";

//////////////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include <stddef.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"

// ILI9341 TFT display pins
#define TFT_SPI  spi1
#define TFT_MISO 12
#define TFT_CS   13
#define TFT_SCK  14
#define TFT_MOSI 15
#define TFT_DC   16
#define TFT_RST  17

// Send a command and optional data to the display
void tft_write(uint8_t command,
               const uint8_t *data, size_t length) {
    gpio_put(TFT_CS, 0);

    // Command mode
    gpio_put(TFT_DC, 0);
    spi_write_blocking(TFT_SPI, &command, 1);

    // Data mode
    if (length > 0) {
        gpio_put(TFT_DC, 1);
        spi_write_blocking(TFT_SPI, data, length);
    }

    gpio_put(TFT_CS, 1);
}

void tft_command(uint8_t command) {
    tft_write(command, NULL, 0);
}

void tft_spi_init(void) {
    // Initialize SPI1 to 10 MHz
    spi_init(TFT_SPI, 10000000);

    // SPI mode 0, 8-bit transfers, MSB first
    spi_set_format(TFT_SPI, 8,
                   SPI_CPOL_0, SPI_CPHA_0,
                   SPI_MSB_FIRST);

    gpio_set_function(TFT_SCK, GPIO_FUNC_SPI);
    gpio_set_function(TFT_MOSI, GPIO_FUNC_SPI);


    // Control pins
    gpio_init(TFT_CS);
    gpio_init(TFT_DC);
    gpio_init(TFT_RST);

    gpio_set_dir(TFT_CS, GPIO_OUT);
    gpio_set_dir(TFT_DC, GPIO_OUT);
    gpio_set_dir(TFT_RST, GPIO_OUT);

    gpio_put(TFT_CS, 1);
    gpio_put(TFT_DC, 1);
    gpio_put(TFT_RST, 1);

    // Hardware reset
    sleep_ms(10);
    gpio_put(TFT_RST, 0);
    sleep_ms(20);
    gpio_put(TFT_RST, 1);
    sleep_ms(150);
}



void tft_init(void) {
    tft_spi_init();

    // Software reset
    tft_command(0x01);
    sleep_ms(150);

    // Power and timing configuration
    tft_write(0xEF, (uint8_t[]){0x03, 0x80, 0x02}, 3);
    tft_write(0xCF, (uint8_t[]){0x00, 0xC1, 0x30}, 3);
    tft_write(0xED, (uint8_t[]){0x64, 0x03, 0x12, 0x81}, 4);
    tft_write(0xE8, (uint8_t[]){0x85, 0x00, 0x78}, 3);
    tft_write(0xCB, (uint8_t[]){0x39, 0x2C, 0x00, 0x34, 0x02}, 5);
    tft_write(0xF7, (uint8_t[]){0x20}, 1);
    tft_write(0xEA, (uint8_t[]){0x00, 0x00}, 2);

    // Power control
    tft_write(0xC0, (uint8_t[]){0x23}, 1);
    tft_write(0xC1, (uint8_t[]){0x10}, 1);

    // VCOM control
    tft_write(0xC5, (uint8_t[]){0x3E, 0x28}, 2);
    tft_write(0xC7, (uint8_t[]){0x86}, 1);

    // Memory access control - portrait
    tft_write(0x36, (uint8_t[]){0x48}, 1);

    // RGB565, 16 bits per pixel
    tft_write(0x3A, (uint8_t[]){0x55}, 1);

    // Frame rate control
    tft_write(0xB1, (uint8_t[]){0x00, 0x18}, 2);

    // Display function control
    tft_write(0xB6, (uint8_t[]){0x08, 0x82, 0x27}, 3);

    // Gamma configuration
    tft_write(0xF2, (uint8_t[]){0x00}, 1);
    tft_write(0x26, (uint8_t[]){0x01}, 1);

    tft_write(0xE0, (uint8_t[]){
        0x0F, 0x31, 0x2B, 0x0C, 0x0E,
        0x08, 0x4E, 0xF1, 0x37, 0x07,
        0x10, 0x03, 0x0E, 0x09, 0x00
    }, 15);

    tft_write(0xE1, (uint8_t[]){
        0x00, 0x0E, 0x14, 0x03, 0x11,
        0x07, 0x31, 0xC1, 0x48, 0x08,
        0x0F, 0x0C, 0x31, 0x36, 0x0F
    }, 15);

    // Exit sleep mode
    tft_command(0x11);
    sleep_ms(120);

    // Turn display on
    tft_command(0x29);
    sleep_ms(20);
}


void tft_fill(uint16_t color) {
    // Set column range: 0 to 239
    uint8_t columns[] = {0x00, 0x00, 0x00, 0xEF};
    tft_write(0x2A, columns, 4);

    // Set row range: 0 to 319
    uint8_t rows[] = {0x00, 0x00, 0x01, 0x3F};
    tft_write(0x2B, rows, 4);

    // Memory write command
    uint8_t cmd = 0x2C;
    gpio_put(TFT_CS, 0);
    gpio_put(TFT_DC, 0);
    spi_write_blocking(TFT_SPI, &cmd, 1);
    gpio_put(TFT_DC, 1);

    // Buffer of 128 RGB565 pixels
    uint8_t buffer[256];

    for (int i = 0; i < 256; i += 2) {
        buffer[i] = color >> 8;
        buffer[i + 1] = color & 0xFF;
    }

    // 240 * 320 pixels, 128 pixels per transfer
    for (int i = 0; i < 600; i++) {
        spi_write_blocking(TFT_SPI, buffer, 256);
    }

    gpio_put(TFT_CS, 1);
}


#define KEY_UP    0x01
#define KEY_DOWN  0x02
#define KEY_LEFT  0x04
#define KEY_RIGHT 0x08

// Draw a filled rectangle using RGB565
void tft_fill_rect(int x, int y, int w, int h,
                   uint16_t color) {
    uint8_t cols[] = {
        x >> 8, x & 0xFF,
        (x+w-1) >> 8, (x+w-1) & 0xFF
    };
    uint8_t rows[] = {
        y >> 8, y & 0xFF,
        (y+h-1) >> 8, (y+h-1) & 0xFF
    };

    tft_write(0x2A, cols, 4);
    tft_write(0x2B, rows, 4);

    uint8_t cmd = 0x2C;
    gpio_put(TFT_CS, 0);
    gpio_put(TFT_DC, 0);
    spi_write_blocking(TFT_SPI, &cmd, 1);
    gpio_put(TFT_DC, 1);

    uint8_t pixels[256];
    for (int i = 0; i < 256; i += 2) {
        pixels[i] = color >> 8;
        pixels[i+1] = color & 0xFF;
    }

    int remaining = w * h;
    while (remaining > 0) {
        int count = remaining > 128 ? 128 : remaining;
        spi_write_blocking(TFT_SPI, pixels, count * 2);
        remaining -= count;
    }

    gpio_put(TFT_CS, 1);
}

// Draw a white directional arrow
void tft_arrow(int cx, int cy, uint8_t direction) {
    uint16_t white = 0xFFFF;

    if (direction == KEY_UP) {
        for (int i = 0; i < 10; i++)
            tft_fill_rect(cx - 2*(i+1), cy-20+2*i,
                          4*(i+1), 2, white);
        tft_fill_rect(cx-6, cy, 12, 18, white);
    }
    else if (direction == KEY_DOWN) {
        tft_fill_rect(cx-6, cy-18, 12, 18, white);
        for (int i = 0; i < 10; i++)
            tft_fill_rect(cx - 2*(10-i), cy+2*i,
                          4*(10-i), 2, white);
    }
    else if (direction == KEY_LEFT) {
        for (int i = 0; i < 10; i++)
            tft_fill_rect(cx-20+2*i, cy-2*(i+1),
                          2, 4*(i+1), white);
        tft_fill_rect(cx, cy-6, 18, 12, white);
    }
    else if (direction == KEY_RIGHT) {
        tft_fill_rect(cx-18, cy-6, 18, 12, white);
        for (int i = 0; i < 10; i++)
            tft_fill_rect(cx+2*i, cy-2*(10-i),
                          2, 4*(10-i), white);
    }
}

// Draw one directional button
void draw_button(int x, int y, uint8_t direction,
                 bool pressed) {
    // White border
    tft_fill_rect(x, y, 72, 72, 0xFFFF);

    // Green when pressed, gray otherwise
    uint16_t bg = pressed ? 0x05A0 : 0x3186;
    tft_fill_rect(x+3, y+3, 66, 66, bg);

    // Draw arrow at center
    tft_arrow(x+36, y+36, direction);
}

// Update the complete directional pad

void draw_dpad(uint8_t state) {
    // -1 ensures all buttons are drawn the first time
    static int previous_state = -1;

    uint8_t changed = previous_state ^ state;

    // Only update buttons whose state changed
    if (changed & KEY_UP) {
        draw_button(84, 40, KEY_UP,
                    state & KEY_UP);
    }

    if (changed & KEY_DOWN) {
        draw_button(84, 196, KEY_DOWN,
                    state & KEY_DOWN);
    }

    if (changed & KEY_LEFT) {
        draw_button(9, 118, KEY_LEFT,
                    state & KEY_LEFT);
    }

    if (changed & KEY_RIGHT) {
        draw_button(159, 118, KEY_RIGHT,
                    state & KEY_RIGHT);
    }

    previous_state = state;
}


#define BTN_UP     2
#define BTN_DOWN   3
#define BTN_LEFT   4
#define BTN_RIGHT  5

void buttons_init(void) {
    for (int pin = 2; pin <= 5; pin++) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }
}

uint8_t read_buttons(void) {
    uint8_t state = 0;

    if (!gpio_get(BTN_UP))
        state |= KEY_UP;

    if (!gpio_get(BTN_DOWN))
        state |= KEY_DOWN;

    if (!gpio_get(BTN_LEFT))
        state |= KEY_LEFT;

    if (!gpio_get(BTN_RIGHT))
        state |= KEY_RIGHT;

    return state;
}


// Convert received hexadecimal character to key state
int decode_input(int c) {
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    return -1;
}

// int main(void) {
//     stdio_init_all();

//     // Initialize the four Proton LEDs
//     for (int pin = 22; pin <= 25; pin++) {
//         gpio_init(pin);
//         gpio_set_dir(pin, GPIO_OUT);
//     }

//     // Initialize the TFT
//     tft_init();

//     while (true) {
//         // Blink onboard LEDs
//         for (int pin = 22; pin <= 25; pin++) {
//             gpio_put(pin, 1);
//         }

//         tft_fill(0xF800); // Red
//         sleep_ms(1000);

//         for (int pin = 22; pin <= 25; pin++) {
//             gpio_put(pin, 0);
//         }

//         tft_fill(0x001F); // Blue
//         sleep_ms(1000);
        
//         printf("ILI9341 initialized!\n");
//     }
    
// }



int main(void) {
    stdio_init_all();
    tft_init();

    tft_fill(0x0000);
    draw_dpad(0);

    printf("Arrow key test ready!\n");

    uint8_t state = 0;
    int escape_state = 0;
    absolute_time_t last_press = get_absolute_time();

    while (true) {
        int c = getchar_timeout_us(0);
        uint8_t new_state = 0;

        if (c >= 0) {
            if (c == 27) {
                // ESC
                escape_state = 1;
            }
            else if (escape_state == 1 && c == '[') {
                escape_state = 2;
            }
            else if (escape_state == 2) {
                // Decode arrow direction
                if (c == 'A') new_state = KEY_UP;
                if (c == 'B') new_state = KEY_DOWN;
                if (c == 'C') new_state = KEY_RIGHT;
                if (c == 'D') new_state = KEY_LEFT;

                escape_state = 0;
            }
            else {
                escape_state = 0;

                // WASD fallback
                if (c == 'w') new_state = KEY_UP;
                if (c == 's') new_state = KEY_DOWN;
                if (c == 'a') new_state = KEY_LEFT;
                if (c == 'd') new_state = KEY_RIGHT;
            }
        }

        if (new_state != 0) {
            state = new_state;
            last_press = get_absolute_time();
            draw_dpad(state);
        }

        // Clear display after 200 ms without input
        if (state != 0 &&
            absolute_time_diff_us(
                last_press, get_absolute_time()) > 500000) {

            state = 0;
            draw_dpad(state);
        }

        sleep_ms(2);
    }
}


// int main(void) {
//     stdio_init_all();

//     tft_init();
//     buttons_init();

//     tft_fill(0x0000);
//     draw_dpad(0);

//     uint8_t previous_state = 0;

//     while (true) {
//         uint8_t state = read_buttons();

//         if (state != previous_state) {
//             draw_dpad(state);
//             previous_state = state;
//         }

//         sleep_ms(5);
//     }
// }


