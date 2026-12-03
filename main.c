// Fighting controller TFT history. Joystick source: teammate main(2).c.
// The original ADC readings, calibration, thresholds, and direction order remain verbatim.
// TFT based on teammate TFT-Button-Integration.txt; display only shows recent inputs.

#include <stdio.h>
#include <stdint.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/spi.h"
#include <stdbool.h>
#include <stddef.h>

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


// ----- TFT driver and event history (added; Hall sensor logic below unchanged) -----

// TFT display uses the same ECE 362 SPI1 connections as the previous project.
#define TFT_SPI  spi1
#define TFT_MISO 12  // Not needed for writing to display
#define TFT_CS   13
#define TFT_SCK  14
#define TFT_MOSI 15
#define TFT_DC   16
#define TFT_RST  17

// Eight buttons, wired from GPIO to GND; active low with internal pull-ups.
// Keep GP2, GP3 and GP4 from the existing button test; GP5-GP9 are new.
#define NUM_BUTTONS 8
static const uint button_pins[NUM_BUTTONS] = {2, 3, 4, 5, 6, 7, 8, 9};

// ---------- Low-level TFT ----------

// Send a command and optional data to the display
void tft_write(uint8_t command, const uint8_t *data, size_t length) {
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
    spi_set_format(TFT_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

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

    // Memory access control - landscape (320 wide x 240 high)
    tft_write(0x36, (uint8_t[]){0x28}, 1);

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

// ---------- Drawing ----------

// Draw a filled rectangle using RGB565
void tft_fill_rect(int x, int y, int w, int h, uint16_t color) {
    uint8_t cols[] = {
        x >> 8, x & 0xFF,
        (x + w - 1) >> 8, (x + w - 1) & 0xFF
    };
    uint8_t rows[] = {
        y >> 8, y & 0xFF,
        (y + h - 1) >> 8, (y + h - 1) & 0xFF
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
        pixels[i + 1] = color & 0xFF;
    }

    int remaining = w * h;
    while (remaining > 0) {
        int count = remaining > 128 ? 128 : remaining;
        spi_write_blocking(TFT_SPI, pixels, count * 2);
        remaining -= count;
    }

    gpio_put(TFT_CS, 1);
}

// Fill the whole 320x240 landscape screen
void tft_fill(uint16_t color) {
    tft_fill_rect(0, 0, 320, 240, color);
}

// ---------- Large, single-row input history (landscape, 320x240) ----------
// Eight slots remain across the 320-pixel-wide display.
// Each slot is taller so the symbols are much easier to see.
#define HISTORY_SLOTS 8
#define SLOT_W 40
#define SLOT_H 140
#define HISTORY_Y 50

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF
#define TFT_RED   0xF800
#define TFT_BLUE  0x251F  // brighter blue for visibility on black
#define TFT_GREEN 0x07E0

#define EVENT_DIR     1
#define EVENT_BUTTON  2
#define EVENT_NEUTRAL 3

typedef struct {
    uint8_t type;
    uint8_t value;
} HistoryEvent;

static HistoryEvent events[HISTORY_SLOTS];
static int event_count = 0;
static bool previous_button_down[NUM_BUTTONS];
// -1 = no previously recognized direction; can record initial neutral once.
static int previous_position = -1;

// One 40x140 RGB565 tile, rendered into RAM and then sent in one SPI stream.
static uint16_t tile[SLOT_W * SLOT_H];
static uint8_t tile_bytes[SLOT_W * SLOT_H * 2];

static void tile_pixel(int x, int y, uint16_t color) {
    if (x >= 0 && x < SLOT_W && y >= 0 && y < SLOT_H)
        tile[y * SLOT_W + x] = color;
}

static void tile_rect(int x, int y, int w, int h, uint16_t color) {
    for (int py = y; py < y + h; ++py)
        for (int px = x; px < x + w; ++px)
            tile_pixel(px, py, color);
}

static void tile_thick_line(int x0, int y0, int x1, int y1,
                            int radius, uint16_t color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        tile_rect(x0 - radius, y0 - radius,
                  2 * radius + 1, 2 * radius + 1, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * error;
        if (e2 >= dy) { error += dy; x0 += sx; }
        if (e2 <= dx) { error += dx; y0 += sy; }
    }
}

// Integer triangle filler for big, solid arrowheads.
static int tile_edge(int ax, int ay, int bx, int by, int x, int y) {
    return (x - ax) * (by - ay) - (y - ay) * (bx - ax);
}

static void tile_triangle(int ax, int ay, int bx, int by,
                          int cx, int cy, uint16_t color) {
    for (int y = 0; y < SLOT_H; ++y) {
        for (int x = 0; x < SLOT_W; ++x) {
            int e0 = tile_edge(ax, ay, bx, by, x, y);
            int e1 = tile_edge(bx, by, cx, cy, x, y);
            int e2 = tile_edge(cx, cy, ax, ay, x, y);
            if ((e0 >= 0 && e1 >= 0 && e2 >= 0) ||
                (e0 <= 0 && e1 <= 0 && e2 <= 0))
                tile_pixel(x, y, color);
        }
    }
}

// Clock-face direction codes are EXACTLY the teammate's position values.
// 12=up, 2=up-right, 3=right, 5=down-right, 6=down,
// 7=down-left, 9=left, 11=up-left; 0=neutral; -1=unknown.
static bool direction_vector(int position, int *dx, int *dy) {
    switch (position) {
        case 12: *dx =  0; *dy = -1; return true;
        case  2: *dx =  1; *dy = -1; return true;
        case  3: *dx =  1; *dy =  0; return true;
        case  5: *dx =  1; *dy =  1; return true;
        case  6: *dx =  0; *dy =  1; return true;
        case  7: *dx = -1; *dy =  1; return true;
        case  9: *dx = -1; *dy =  0; return true;
        case 11: *dx = -1; *dy = -1; return true;
        default: return false;
    }
}

// Draw a balanced WHITE arrow into the tile.
// Vertical and diagonal arrows are shorter to match the left/right arrows.
static void tile_arrow(int position) {
    int dx, dy;
    if (!direction_vector(position, &dx, &dy)) return;

    const int cx = SLOT_W / 2;
    const int cy = SLOT_H / 2;
    const int run_x = dx ? (dy ? 13 : 15) : 0;
    const int run_y = dy ? 22 : 0;
    const int tip_x = cx + dx * run_x;
    const int tip_y = cy + dy * run_y;
    const int tail_x = cx - dx * run_x;
    const int tail_y = cy - dy * run_y;
    // Keep arrowheads in proportion with the shorter shaft.
    const int base_x = tip_x - dx * (dx ? 11 : 0);
    const int base_y = tip_y - dy * (dy ? 14 : 0);
    int side_x = -dy * 8;
    int side_y = dx * 14;
    if (dx == 0) side_x = 12;
    if (dy == 0) side_y = 17;

    tile_thick_line(tail_x, tail_y, base_x, base_y, 2, TFT_WHITE);
    tile_triangle(tip_x, tip_y,
                  base_x + side_x, base_y + side_y,
                  base_x - side_x, base_y - side_y,
                  TFT_WHITE);
}

// Filled WHITE star for one transition into neutral.
static void tile_star(void) {
    static const int8_t star_x[10] =
        { 0,  4, 14,  7,  9,  0, -9, -7, -14, -4 };
    static const int8_t star_y[10] =
        {-23, -7, -7,  4, 22, 11, 22,  4, -7, -7 };
    const int cx = SLOT_W / 2;
    const int cy = SLOT_H / 2;

    for (int y = 0; y < SLOT_H; ++y) {
        for (int x = 0; x < SLOT_W; ++x) {
            bool inside = false;
            for (int i = 0, j = 9; i < 10; j = i++) {
                int ax = cx + star_x[i], ay = cy + star_y[i];
                int bx = cx + star_x[j], by = cy + star_y[j];
                if ((ay > y) != (by > y)) {
                    int crossing_x = ax + (y - ay) * (bx - ax) / (by - ay);
                    if (x < crossing_x) inside = !inside;
                }
            }
            if (inside) tile_pixel(x, y, TFT_WHITE);
        }
    }
}

// The built-in punch/kick graphics are 16x24 pixel-art silhouettes.
// 'X' uses the button color, '+' is a white highlight, '.' is transparent.
// They are scaled 2x wide / 3x high, making each symbol 32x72 pixels.
#define ICON_ROWS 24
#define ICON_COLS 16
#define ICON_SCALE_X 2
#define ICON_SCALE_Y 3

static const char *const punch_icon[ICON_ROWS] = {
    "................",
    "......XXXX......",
    ".....XXXXXX.....",
    "....XXXXXXXX....",
    "...XXXXX+XXXX...",
    "...XX+XXXXX+X...",
    "...XXXXXXXXXXX..",
    "...XX+XX+XX+XX..",
    "...XXXXXXXXXXX..",
    "..XXXXXXXXXXXX..",
    ".XXXXXXXXXXXXX..",
    ".XXXXXXXXXXXXX..",
    ".XXXXXXXXXXXXX..",
    ".XXXXXXXXXXXXX..",
    ".XXXXXXXXXXXX...",
    "...XXXXXXXXXX...",
    "...XXXXXXXXXX...",
    "....XXXXXXXXX...",
    "....X+++++++X...",
    "....XXXXXXXXX...",
    "....XXXXXXXXX...",
    ".....XXXXXXX....",
    ".....XXXXXXX....",
    ".....XXXXXXX...."
};

static const char *const kick_icon[ICON_ROWS] = {
    "..XXXXX.........",
    "..XXXXX.........",
    "...XXXXX........",
    "...XXXXX........",
    "....XXXXX.......",
    "....XXXXX.......",
    "....XXXXX.......",
    "....XXXXX.......",
    ".....XXXXX......",
    ".....XXXXX......",
    "......XXXXX.....",
    "......XXXXX.....",
    ".......XXXXXX...",
    ".......XXXXXX...",
    "........XXXXXX..",
    "........XXXXXX..",
    ".......XX++++XXX",
    ".......XXXXXXXXX",
    ".....XXXXXXXXXXX",
    ".....XX++++++XXX",
    "...XXXXXXXXXXXXX",
    "....XXXXXXXXXXXX",
    "......XXXXXXXXXX",
    "................"
};

static void tile_icon(const char *const icon[ICON_ROWS], uint16_t color) {
    const int start_x = (SLOT_W - ICON_COLS * ICON_SCALE_X) / 2;
    const int start_y = (SLOT_H - ICON_ROWS * ICON_SCALE_Y) / 2;
    for (int r = 0; r < ICON_ROWS; ++r) {
        for (int c = 0; c < ICON_COLS; ++c) {
            char pix = icon[r][c];
            if (pix == '.') continue;
            tile_rect(start_x + c * ICON_SCALE_X,
                      start_y + r * ICON_SCALE_Y,
                      ICON_SCALE_X, ICON_SCALE_Y,
                      pix == '+' ? TFT_WHITE : color);
        }
    }
}

static const uint8_t number_glyphs[2][7] = {
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}  // 8
};

static void tile_button_number(int button_number) {
    if (button_number != 7 && button_number != 8) return;
    const uint8_t *glyph = number_glyphs[button_number - 7];
    const int scale_x = 6;
    const int scale_y = 10;
    const int x0 = (SLOT_W - 5 * scale_x) / 2;
    const int y0 = (SLOT_H - 7 * scale_y) / 2;
    for (int r = 0; r < 7; ++r)
        for (int c = 0; c < 5; ++c)
            if (glyph[r] & (0x10u >> c))
                tile_rect(x0 + c * scale_x, y0 + r * scale_y,
                          scale_x, scale_y, TFT_WHITE);
}

// 1-3: red/blue/green punch. 4-6: red/blue/green kick.
// 7-8: large white numbers.
static void tile_button(int button_number) {
    if (button_number >= 7) {
        tile_button_number(button_number);
        return;
    }
    const uint16_t colors[3] = {TFT_RED, TFT_BLUE, TFT_GREEN};
    if (button_number >= 1 && button_number <= 3)
        tile_icon(punch_icon, colors[button_number - 1]);
    else if (button_number >= 4 && button_number <= 6)
        tile_icon(kick_icon, colors[button_number - 4]);
}

// Send completed tile as one contiguous RGB565 SPI stream.
static void history_draw_slot(int slot, const HistoryEvent *event) {
    for (int i = 0; i < SLOT_W*SLOT_H; ++i) tile[i] = TFT_BLACK;

    if (event) {
        if (event->type == EVENT_DIR) tile_arrow(event->value);
        if (event->type == EVENT_BUTTON) tile_button(event->value);
        if (event->type == EVENT_NEUTRAL) tile_star();
    }

    for (int i = 0; i < SLOT_W*SLOT_H; ++i) {
        tile_bytes[2*i]   = (uint8_t)(tile[i] >> 8);
        tile_bytes[2*i+1] = (uint8_t)(tile[i] & 0xFF);
    }

    int x = slot * SLOT_W;
    int y = HISTORY_Y;
    uint8_t cols[4] = {(uint8_t)(x >> 8), (uint8_t)x,
                       (uint8_t)((x + SLOT_W - 1) >> 8),
                       (uint8_t)(x + SLOT_W - 1)};
    uint8_t rows[4] = {(uint8_t)(y >> 8), (uint8_t)y,
                       (uint8_t)((y + SLOT_H - 1) >> 8),
                       (uint8_t)(y + SLOT_H - 1)};
    tft_write(0x2A, cols, 4);
    tft_write(0x2B, rows, 4);

    uint8_t cmd = 0x2C;
    gpio_put(TFT_CS, 0);
    gpio_put(TFT_DC, 0);
    spi_write_blocking(TFT_SPI, &cmd, 1);
    gpio_put(TFT_DC, 1);
    spi_write_blocking(TFT_SPI, tile_bytes, sizeof(tile_bytes));
    gpio_put(TFT_CS, 1);
}

static void history_redraw(void) {
    // Oldest on left, newest on right. No "currently pressed" highlights.
    for (int i = 0; i < HISTORY_SLOTS; ++i)
        history_draw_slot(i, i < event_count ? &events[i] : NULL);
}

static void history_append(uint8_t type, uint8_t value) {
    if (event_count < HISTORY_SLOTS) {
        events[event_count].type = type;
        events[event_count].value = value;
        // No need to redraw the first seven slots if they haven't moved.
        history_draw_slot(event_count, &events[event_count]);
        ++event_count;
    } else {
        for (int i = 0; i < HISTORY_SLOTS - 1; ++i)
            events[i] = events[i + 1];
        events[HISTORY_SLOTS - 1].type = type;
        events[HISTORY_SLOTS - 1].value = value;
        history_redraw();
    }
}

static void input_history_init(void) {
    tft_fill(TFT_BLACK);
    for (int i = 0; i < NUM_BUTTONS; ++i) {
        gpio_init(button_pins[i]);
        gpio_set_dir(button_pins[i], GPIO_IN);
        gpio_pull_up(button_pins[i]);
        previous_button_down[i] = !gpio_get(button_pins[i]);
    }
    history_redraw();
}

// The original joystick code computes 'position'; this only reads it.
static void input_history_poll(int position) {
    // Log a neutral star once on ENTERING neutral, not continuously.
    if (position != -1 && position != previous_position) {
        if (position == 0) {
            history_append(EVENT_NEUTRAL, 0);
        } else {
            int dx, dy;
            if (direction_vector(position, &dx, &dy))
                history_append(EVENT_DIR, (uint8_t)position);
        }
        previous_position = position;
    }

    // Record only new button presses, never repeats while a button is held.
    for (int i = 0; i < NUM_BUTTONS; ++i) {
        bool pressed = !gpio_get(button_pins[i]);
        if (pressed && !previous_button_down[i])
            history_append(EVENT_BUTTON, (uint8_t)(i + 1));
        previous_button_down[i] = pressed;
    }
}


int main(void) {
    stdio_init_all();

    // Added TFT setup; joystick setup/calibration below is unchanged.
    tft_init();
    input_history_init();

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

        // Added display event logger; does not modify the computed position.
        input_history_poll(position);

        sleep_ms(UPDATE_INTERVAL_MS);
    }
}
