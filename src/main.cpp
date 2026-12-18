// ============================================================================
// 1986 Broadcast Test Card ("HELLO CRT!") — Direct VHF Channel 4 Transmitter
// Target: Classic ESP32 (ESP32-D0WD-V3) -> MultiTech MB-1200 12" B&W CRT TV
// RF Architecture adapted from itskevinb/rabbit-ears (MIT License)
//
// ZERO EXTRA PARTS:
//   - Pin D4 (GPIO 4): Picture carrier (I2S0 @ 27 Mbit/s APLL -> 13.5 MHz R/2
//                      pulse train -> 5th harmonic @ 67.50 MHz = VHF Ch 4 Video)
//   - Pin D5 (GPIO 5): FM Sound carrier (I2S1 @ 27 Mbit/s APLL -> 9.0 MHz R/3
//                      pulse train -> 8th harmonic @ 72.00 MHz = +4.50 MHz FM)
//
// SAFETY (HOT CHASSIS WARNING):
//   Place two short insulated jumper wires on D4 and D5 NEAR (2-10 mm away from)
//   the TV's VHF antenna screws or whip antenna lead. NEVER electrically touch
//   the TV's screws or metal parts!
//
// CONTROLS:
//   - Press BOOT button (GPIO 0) on ESP32 (or send '1'..'4' over USB Serial
//     at 115200 baud) to cycle modes:
//       Mode 1: 1986 Circular Test Card + Bouncing "HELLO CRT!" + Tuning Chime
//       Mode 2: 1986 Circular Test Card + Steady 440 Hz Tuning Tone
//       Mode 3: 1986 Circular Test Card + Silent FM Quieting Carrier (Mute)
//       Mode 4: Full-Screen Grayscale Bars + Bouncing Logo w/ Wall-Bounce Boops
// ============================================================================

#include <Arduino.h>
#include <math.h>
#include "driver/gpio.h"
#include "driver/i2s_std.h"

// ---- Pins ----
static const int PIN_PICTURE = 4;   // Silkscreen: D4
static const int PIN_SOUND   = 5;   // Silkscreen: D5
static const int PIN_BOOT    = 0;   // Onboard BOOT button
static const int PIN_LED     = 2;   // Onboard status LED (D2 on most DevKits)

// ---- RF & Raster Constants (Classic ESP32 APLL @ 27.000 Mbit/s) ----
static const uint32_t BIT_RATE    = 27000000;
static const int LINE_WORDS       = 54;
static const int LINE_BITS        = LINE_WORDS * 32; // 1728 bits = 64.000 us (15,625 Hz)
static const int SLOTS            = LINE_BITS / 2;   // 864 pulse slots/line
static const int LINES            = 262;             // Non-interlaced 262p (~59.64 Hz)
static const int VSYNC_LINES      = 3;
static const int FIRST_ACTIVE     = 20;
static const int LAST_ACTIVE      = 259;
static const float SLOTS_PER_US   = (BIT_RATE / 2) / 1e6f; // 13.5 slots/us
static const float HSYNC_US       = 4.7f;
static const float BACK_PORCH_US  = 4.7f;
static const float FRONT_PORCH_US = 1.5f;
static const float SAFE           = 0.90f;

// NTSC Negative AM levels (256 = 100% carrier):
// Sync = 100% (256), Blanking/Black = 75% (192), Peak White = ~18.75% (48)
// Keeping white >= 40 prevents intercarrier audio buzz on bright white regions.
static const int SYNC_LVL  = 256;
static const int BLACK_LVL = 192;
static volatile int white_lvl = 48;

// ---- Framebuffer (256x192, 4-bit grayscale: 0 = black .. 15 = white) ----
static const int VID_W     = 256;
static const int VID_H     = 192;
static const int VID_BYTES = (VID_W * VID_H) / 2; // 24,576 bytes/buffer
static const int BATCH     = 8;                   // Scanlines per I2S write

static uint8_t *fb[2];          // Double-buffered live framebuffers
static uint8_t *backdrop_card;  // Pre-rendered 1986 circular test card
static uint8_t *backdrop_bars;  // Pre-rendered full-screen grayscale bars
static volatile int front_fb = 0;

// ---- Fast Sigma-Delta Line Generator Tables ----
static const int PAL_SYNC  = VID_W;
static const int PAL_BLACK = VID_W + 1;
static const int RUN_MIN   = 2;
static const int RUN_MAX   = 3;

static uint16_t slot_src[SLOTS];
static int16_t  row_of_line[LINES];
static uint32_t blank_line[LINE_WORDS];
static uint32_t vsync_line[LINE_WORDS];
static uint16_t run_lut[(RUN_MAX - RUN_MIN + 1) << 12];
static uint16_t run_key[VID_W];
static uint8_t  run_len[VID_W];
static int      pic_end_slot, prefix_words, prefix_tail_bits, prefix_acc;
static uint32_t prefix[LINE_WORDS], prefix_tail;
static volatile bool line_dither = true;

// ---- FM Sound Carrier Tables (72.00 MHz = 8th harmonic of 9 MHz) ----
static const int SOUND_BLOCK_WORDS = LINE_WORDS; // 54 words = 1 scanline = 1 sample @ 15,625 Hz
static const uint32_t PHASE120     = 1431655765u; // 2^32 / 3
static uint32_t word_pattern[3];
static float    sine_lut[256];

// ---- Shared Broadcast Mode & Audio State ----
enum BroadcastMode {
  MODE_CHIME  = 0, // Test card + 3-note chime every 3s
  MODE_TONE   = 1, // Test card + steady 440 Hz tone
  MODE_QUIET  = 2, // Test card + silent FM carrier
  MODE_BOUNCE = 3  // Grayscale bars + bouncing logo w/ boops
};

static volatile int current_mode = MODE_CHIME;
static volatile uint32_t boop_trigger_freq = 0; // Set by animation on bounce
static volatile uint32_t boop_trigger_seq  = 0;
static volatile int audio_meter = 0;            // 0..15 visual VU meter for UI
static volatile uint32_t fields_sent = 0;

static i2s_chan_handle_t pic_tx, sound_tx;

// ============================================================================
// Crisp 5x7 Broadcast Pixel Font (ASCII 32..95: ' ' through '_')
// Each entry has 7 rows; bits 4..0 (0x10 = left, 0x01 = right).
// ============================================================================
static const uint8_t FONT5X7[64][7] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' '
  {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, // '!'
  {0x0A,0x0A,0x0A,0x00,0x00,0x00,0x00}, // '"'
  {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}, // '#'
  {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, // '$'
  {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, // '%'
  {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, // '&'
  {0x04,0x04,0x08,0x00,0x00,0x00,0x00}, // '\''
  {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, // '('
  {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, // ')'
  {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, // '*'
  {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, // '+'
  {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, // ','
  {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // '-'
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}, // '.'
  {0x01,0x01,0x02,0x04,0x08,0x10,0x10}, // '/'
  {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // '0'
  {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // '1'
  {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, // '2'
  {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, // '3'
  {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // '4'
  {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // '5'
  {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // '6'
  {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // '7'
  {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // '8'
  {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, // '9'
  {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00}, // ':'
  {0x00,0x0C,0x0C,0x00,0x0C,0x04,0x08}, // ';'
  {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, // '<'
  {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, // '='
  {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, // '>'
  {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, // '?'
  {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, // '@'
  {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'A'
  {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // 'B'
  {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // 'C'
  {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // 'D'
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // 'E'
  {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // 'F'
  {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // 'G'
  {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // 'H'
  {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // 'I'
  {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, // 'J'
  {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // 'K'
  {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // 'L'
  {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // 'M'
  {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // 'N'
  {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'O'
  {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // 'P'
  {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // 'Q'
  {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // 'R'
  {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // 'S'
  {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // 'T'
  {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // 'U'
  {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // 'V'
  {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // 'W'
  {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // 'X'
  {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // 'Y'
  {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, // 'Z'
  {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, // '['
  {0x10,0x10,0x08,0x04,0x02,0x01,0x01}, // '\\'
  {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, // ']'
  {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, // '^'
  {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, // '_'
};

// ============================================================================
// 4-Bit Framebuffer Drawing Primitives
// ============================================================================
static inline void put_px(uint8_t *buf, int x, int y, uint8_t c) {
  if ((unsigned)x >= VID_W || (unsigned)y >= VID_H) return;
  int idx = (y * VID_W + x) >> 1;
  if (x & 1) buf[idx] = (buf[idx] & 0xF0) | (c & 0x0F);
  else       buf[idx] = (buf[idx] & 0x0F) | ((c & 0x0F) << 4);
}

static void fill_rect(uint8_t *buf, int x, int y, int w, int h, uint8_t c) {
  int x0 = max(0, x), y0 = max(0, y);
  int x1 = min(VID_W, x + w), y1 = min(VID_H, y + h);
  for (int py = y0; py < y1; py++)
    for (int px = x0; px < x1; px++)
      put_px(buf, px, py, c);
}

static void draw_hline(uint8_t *buf, int x, int y, int w, uint8_t c) {
  fill_rect(buf, x, y, w, 1, c);
}

static void draw_vline(uint8_t *buf, int x, int y, int h, uint8_t c) {
  fill_rect(buf, x, y, 1, h, c);
}

static void draw_rect(uint8_t *buf, int x, int y, int w, int h, uint8_t c) {
  draw_hline(buf, x, y, w, c);
  draw_hline(buf, x, y + h - 1, w, c);
  draw_vline(buf, x, y, h, c);
  draw_vline(buf, x + w - 1, y, h, c);
}

static void draw_char(uint8_t *buf, int x, int y, char ch, uint8_t c, int scale = 1) {
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (ch < 32 || ch > 95) ch = '?';
  const uint8_t *glyph = FONT5X7[ch - 32];
  for (int row = 0; row < 7; row++) {
    uint8_t bits = glyph[row];
    for (int col = 0; col < 5; col++) {
      if (bits & (0x10 >> col)) {
        if (scale == 1) put_px(buf, x + col, y + row, c);
        else fill_rect(buf, x + col * scale, y + row * scale, scale, scale, c);
      }
    }
  }
}

static void draw_text(uint8_t *buf, int x, int y, const char *s, uint8_t c, int scale = 1) {
  int step = 6 * scale;
  while (*s) {
    draw_char(buf, x, y, *s++, c, scale);
    x += step;
  }
}

static void draw_text_centered(uint8_t *buf, int cx, int y, const char *s, uint8_t c, int scale = 1) {
  int len = strlen(s);
  int w = len > 0 ? (len * 6 - 1) * scale : 0;
  draw_text(buf, cx - w / 2, y, s, c, scale);
}

static void draw_corner_target(uint8_t *buf, int cx, int cy) {
  for (int y = -10; y <= 10; y++) {
    for (int x = -10; x <= 10; x++) {
      int d2 = x * x + y * y;
      if (d2 <= 100 && d2 >= 64) put_px(buf, cx + x, cy + y, 15);
      else if (d2 < 64 && d2 > 9) put_px(buf, cx + x, cy + y, 0);
      else if (d2 <= 9) put_px(buf, cx + x, cy + y, 15);
    }
  }
  draw_hline(buf, cx - 13, cy, 27, 15);
  draw_vline(buf, cx, cy - 13, 27, 15);
}

// ============================================================================
// Pre-Render the 1986 Broadcast Test Card & Grayscale Bar Backdrops
// ============================================================================
static void build_backdrops() {
  // ---- 1. Classic 1986 Circular CRT Test Card ----
  fill_rect(backdrop_card, 0, 0, VID_W, VID_H, 2);

  // Outer 16x16 alignment grid + castellated border blocks
  for (int x = 16; x < VID_W; x += 16) draw_vline(backdrop_card, x, 0, VID_H, 7);
  for (int y = 16; y < VID_H; y += 16) draw_hline(backdrop_card, 0, y, VID_W, 7);

  // Castellated outer frame (classic PM5544 alternating black/white teeth)
  for (int x = 0; x < VID_W; x += 16) {
    uint8_t c = ((x / 16) & 1) ? 15 : 0;
    fill_rect(backdrop_card, x, 0, 16, 4, c);
    fill_rect(backdrop_card, x, VID_H - 4, 16, 4, c);
  }
  for (int y = 0; y < VID_H; y += 16) {
    uint8_t c = ((y / 16) & 1) ? 15 : 0;
    fill_rect(backdrop_card, 0, y, 4, 16, c);
    fill_rect(backdrop_card, VID_W - 4, y, 4, 16, c);
  }
  draw_rect(backdrop_card, 4, 4, VID_W - 8, VID_H - 8, 15);

  // 4 corner focus targets
  draw_corner_target(backdrop_card, 26, 26);
  draw_corner_target(backdrop_card, VID_W - 27, 26);
  draw_corner_target(backdrop_card, 26, VID_H - 27);
  draw_corner_target(backdrop_card, VID_W - 27, VID_H - 27);

  // Side reference luminance pillars (Black 0, Mid 8, White 15)
  fill_rect(backdrop_card, 12, 58, 14, 25, 15);
  fill_rect(backdrop_card, 12, 83, 14, 26, 8);
  fill_rect(backdrop_card, 12, 109, 14, 25, 0);
  draw_rect(backdrop_card, 11, 57, 16, 78, 15);

  fill_rect(backdrop_card, VID_W - 26, 58, 14, 25, 0);
  fill_rect(backdrop_card, VID_W - 26, 83, 14, 26, 8);
  fill_rect(backdrop_card, VID_W - 26, 109, 14, 25, 15);
  draw_rect(backdrop_card, VID_W - 27, 57, 16, 78, 15);

  // Center broadcast circle (true geometric circle on 4:3 CRT at 256x192)
  const int cx = 128, cy = 96, r_out = 82, r_in = 79;
  for (int y = cy - r_out; y <= cy + r_out; y++) {
    for (int x = cx - r_out; x <= cx + r_out; x++) {
      int dx = x - cx, dy = y - cy;
      int d2 = dx * dx + dy * dy;
      if (d2 <= r_out * r_out) {
        if (d2 >= r_in * r_in) put_px(backdrop_card, x, y, 15);
        else                   put_px(backdrop_card, x, y, 0);
      }
    }
  }

  // Inside Circle Band 1: Top Station Header
  fill_rect(backdrop_card, cx - 50, 25, 100, 13, 15);
  draw_text_centered(backdrop_card, cx, 28, "VHF CH 4 * 1986", 0, 1);

  // Inside Circle Band 2: 16-Shade Grayscale Staircase
  const int gx0 = cx - 64; // width = 128 (16 steps x 8 px)
  for (int s = 0; s < 16; s++) {
    fill_rect(backdrop_card, gx0 + s * 8, 41, 8, 22, s);
  }
  draw_rect(backdrop_card, gx0 - 1, 40, 130, 24, 12);

  // Inside Circle Band 3: Fine-Tuning Resolution Gratings (4px, 3px, 2px, 1px)
  const int rx0 = cx - 68;
  const int periods[4] = {4, 3, 2, 1};
  for (int b = 0; b < 4; b++) {
    int bx = rx0 + b * 35;
    int p = periods[b];
    for (int dx = 0; dx < 31; dx++) {
      uint8_t col = ((dx / p) & 1) ? 15 : 0;
      draw_vline(backdrop_card, bx + dx, 67, 21, col);
    }
    draw_rect(backdrop_card, bx - 1, 66, 33, 23, 11);
  }

  // Center Crosshair Line (y = 96)
  draw_hline(backdrop_card, cx - 77, cy, 155, 15);
  draw_vline(backdrop_card, cx, cy - 6, 13, 15);
  for (int t = -60; t <= 60; t += 20) draw_vline(backdrop_card, cx + t, cy - 3, 7, 15);

  // Inside Circle Band 4: Bold Station Name ("MULTITECH")
  fill_rect(backdrop_card, cx - 62, 105, 124, 19, 3);
  draw_rect(backdrop_card, cx - 62, 105, 124, 19, 13);
  draw_text_centered(backdrop_card, cx, 108, "MULTITECH", 15, 2);

  // Frequency subtitle
  draw_text_centered(backdrop_card, cx, 127, "67.25 MHZ  MB-1200", 12, 1);

  // ---- 2. Full-Screen 8-Step Broadcast Grayscale Bars ----
  for (int b = 0; b < 8; b++) {
    uint8_t shade = (uint8_t)((7 - b) * 15 / 7); // White -> Black left-to-right
    fill_rect(backdrop_bars, b * 32, 0, 32, 148, shade);
    uint8_t inv = (uint8_t)(b * 15 / 7);
    fill_rect(backdrop_bars, b * 32, 148, 32, 16, inv);
  }
  fill_rect(backdrop_bars, 0, 164, VID_W, 28, 0);
  draw_hline(backdrop_bars, 0, 164, VID_W, 15);
  draw_text_centered(backdrop_bars, 128, 170, "CH 4 * MULTITECH MB-1200 * 1986", 13, 1);
  draw_text_centered(backdrop_bars, 128, 180, "PRESS BOOT BUTTON TO CYCLE MODE", 9, 1);
}

// ============================================================================
// RF Sigma-Delta Picture Engine (Core 1)
// ============================================================================
static i2s_chan_handle_t start_i2s(i2s_port_t port, int pin) {
  i2s_chan_handle_t h;
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(port, I2S_ROLE_MASTER);
  cc.dma_desc_num = 8;
  cc.dma_frame_num = 256; // 8 x 2048 B = ~4.8 ms DMA cushion (rock-solid sync)
  ESP_ERROR_CHECK(i2s_new_channel(&cc, &h, NULL));

  i2s_std_config_t sc = {
    .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(BIT_RATE / 64), // 421,875 * 64 = 27,000,000 Hz
    .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = I2S_GPIO_UNUSED,
      .ws   = I2S_GPIO_UNUSED,
      .dout = (gpio_num_t)pin,
      .din  = I2S_GPIO_UNUSED,
      .invert_flags = {}
    },
  };
  sc.clk_cfg.clk_src = I2S_CLK_SRC_APLL;
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_128; // 54 MHz MCLK
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(h, &sc));
  gpio_set_drive_capability((gpio_num_t)pin, GPIO_DRIVE_CAP_3);
  ESP_ERROR_CHECK(i2s_channel_enable(h));
  return h;
}

static void sigma_delta(const uint16_t *src, const int *pal, uint32_t *w) {
  int acc = 0;
  uint32_t word = 0;
  for (int s = 0; s < SLOTS; s++) {
    acc += pal[src[s]];
    int bit = acc >> 8;
    acc -= bit << 8;
    word = (word << 2) | (bit << 1); // "10" pulse on slot's first bit
    if ((s & 15) == 15) w[s >> 4] = word;
  }
}

static void build_run_lut() {
  int w = white_lvl;
  for (int v = 0; v < 16; v++) {
    for (int a0 = 0; a0 < 256; a0++) {
      for (int len = RUN_MIN; len <= RUN_MAX; len++) {
        int a = a0;
        uint32_t bits = 0;
        for (int i = 0; i < len; i++) {
          a += BLACK_LVL - v * (BLACK_LVL - w) / 15;
          int bit = a >> 8;
          a -= bit << 8;
          bits = (bits << 2) | (bit << 1);
        }
        run_lut[(len - RUN_MIN) << 12 | v << 8 | a0] = (uint16_t)((bits << 8) | a);
      }
    }
  }
}

static void build_rf_tables() {
  float start = HSYNC_US + BACK_PORCH_US;
  float end   = SLOTS / SLOTS_PER_US - FRONT_PORCH_US;
  uint16_t vsync_src[SLOTS];

  for (int s = 0; s < SLOTS; s++) {
    float t = s / SLOTS_PER_US;
    float u = ((t - start) / (end - start) - 0.5f) / SAFE + 0.5f;
    slot_src[s] = (t < HSYNC_US) ? PAL_SYNC
                : (t >= start && t < end && u >= 0.0f && u < 1.0f) ? (int)(u * VID_W)
                : PAL_BLACK;
    vsync_src[s] = (t < SLOTS / SLOTS_PER_US - HSYNC_US) ? PAL_SYNC : PAL_BLACK;
  }

  int pal[VID_W + 2];
  for (int i = 0; i < VID_W + 2; i++) pal[i] = BLACK_LVL;
  pal[PAL_SYNC] = SYNC_LVL;
  sigma_delta(slot_src, pal, blank_line);
  sigma_delta(vsync_src, pal, vsync_line);

  for (int l = 0; l < LINES; l++) {
    float v = ((float)(l - FIRST_ACTIVE) / (LAST_ACTIVE + 1 - FIRST_ACTIVE) - 0.5f) / SAFE + 0.5f;
    row_of_line[l] = (l >= FIRST_ACTIVE && l <= LAST_ACTIVE && v >= 0.0f && v < 1.0f)
                   ? min(VID_H - 1, (int)(v * VID_H + 1e-3f))
                   : -1;
  }

  int first = 0;
  while (slot_src[first] >= VID_W) first++;
  pic_end_slot = first;
  for (int x = 0; x < VID_W; x++) {
    run_len[x] = 0;
    while (pic_end_slot < SLOTS && slot_src[pic_end_slot] == x) {
      run_len[x]++;
      pic_end_slot++;
    }
    run_key[x] = (run_len[x] - RUN_MIN) << 12;
  }

  int acc = 0;
  uint32_t word = 0;
  for (int s = 0; s < first; s++) {
    acc += pal[slot_src[s]];
    int bit = acc >> 8;
    acc -= bit << 8;
    word = (word << 2) | (bit << 1);
    if ((s & 15) == 15) prefix[s >> 4] = word;
  }
  prefix_words = first / 16;
  prefix_tail_bits = (first % 16) * 2;
  prefix_tail = word & ((1ull << prefix_tail_bits) - 1);
  prefix_acc = acc;
  build_run_lut();

  for (int r = 0; r < 3; r++) {
    word_pattern[r] = 0;
    for (int i = r; i < 32; i += 3) word_pattern[r] |= 0x80000000u >> i;
  }
  for (int i = 0; i < 256; i++) {
    sine_lut[i] = sinf(2.0f * (float)M_PI * i / 256.0f);
  }
}

#define PUSH_BITS(val, nb)                                      \
  do {                                                          \
    uint32_t v_ = (val);                                        \
    int nb_ = (nb);                                             \
    if (n + nb_ < 32) {                                         \
      word = (word << nb_) | v_;                                \
      n += nb_;                                                 \
    } else {                                                    \
      int spill_ = n + nb_ - 32;                                \
      w[nw++] = (word << (nb_ - spill_)) | (v_ >> spill_);      \
      word = v_ & ((1u << spill_) - 1);                         \
      n = spill_;                                               \
    }                                                           \
  } while (0)

static void IRAM_ATTR fast_picture_line(const uint8_t *rp, uint32_t *w) {
  memcpy(w, prefix, prefix_words * 4);
  static uint32_t rng = 1;
  rng = rng * 1664525u + 1013904223u;
  int nw = prefix_words, n = prefix_tail_bits;
  int acc = line_dither ? (rng >> 24) : prefix_acc;
  uint32_t word = prefix_tail;

  for (int x = 0; x < VID_W; x += 2) {
    uint32_t pair = rp[x >> 1];
    uint32_t e = run_lut[run_key[x] | ((pair >> 4) << 8) | acc];
    PUSH_BITS(e >> 8, 2 * run_len[x]);
    e = run_lut[run_key[x + 1] | ((pair & 15) << 8) | (e & 255)];
    PUSH_BITS(e >> 8, 2 * run_len[x + 1]);
    acc = e & 255;
  }
  for (int s = pic_end_slot; s < SLOTS; s++) {
    acc += BLACK_LVL;
    int bit = acc >> 8;
    acc -= bit << 8;
    PUSH_BITS(bit << 1, 2);
  }
}

static void slow_picture_line(const uint8_t *rp, uint32_t *w) {
  int pal[VID_W + 2];
  for (int x = 0; x < VID_W; x += 2) {
    pal[x]     = BLACK_LVL - (rp[x >> 1] >> 4) * (BLACK_LVL - white_lvl) / 15;
    pal[x + 1] = BLACK_LVL - (rp[x >> 1] & 15) * (BLACK_LVL - white_lvl) / 15;
  }
  pal[PAL_SYNC]  = SYNC_LVL;
  pal[PAL_BLACK] = BLACK_LVL;
  sigma_delta(slot_src, pal, w);
}

static void self_test() {
  uint8_t row[VID_W / 2];
  uint32_t a[LINE_WORDS], b[LINE_WORDS];
  int bad = 0;
  line_dither = false;
  for (int t = 0; t < 20; t++) {
    for (int i = 0; i < VID_W / 2; i++) row[i] = (uint8_t)esp_random();
    slow_picture_line(row, a);
    fast_picture_line(row, b);
    bad += (memcmp(a, b, sizeof(a)) != 0);
  }
  line_dither = true;
  Serial.printf("#selftest %s (%d/20 mismatch)\n", bad ? "FAIL" : "OK", bad);
}

static void picture_task(void *) {
  static uint32_t buf[BATCH * LINE_WORDS];
  for (;;) {
    const uint8_t *pic = fb[front_fb];
    for (int l = 0; l < LINES; l += BATCH) {
      int n = min(BATCH, LINES - l);
      for (int i = 0; i < n; i++) {
        int line = l + i;
        int row = row_of_line[line];
        uint32_t *dst = buf + i * LINE_WORDS;
        if (line < VSYNC_LINES) memcpy(dst, vsync_line, sizeof(vsync_line));
        else if (row < 0)       memcpy(dst, blank_line, sizeof(blank_line));
        else                    fast_picture_line(pic + row * (VID_W / 2), dst);
      }
      size_t w;
      i2s_channel_write(pic_tx, buf, n * LINE_WORDS * 4, &w, portMAX_DELAY);
    }
    fields_sent++;
  }
}

// ============================================================================
// FM Audio Synthesizer & 72.00 MHz Sound Carrier Engine (Core 0)
// Sample rate = 15,625.0 Hz exact (one block = 54 words = 64.0 us scanline)
// ============================================================================
static void IRAM_ATTR make_word_sound_block(uint32_t dword, uint32_t *buf,
                                            uint32_t &phase, uint32_t &err,
                                            int &q, int &grid, int &count) {
  const int every = 4; // Bench-proven sweet spot for clean CRT intercarrier FM
  uint32_t ph = phase, e = err;
  for (int w = 0; w < SOUND_BLOCK_WORDS; w++) {
    if (count >= every) count = 0;
    if (count++ == 0) {
      ph += dword * every;
      uint32_t u = ph - e;
      q = (((u + PHASE120 / 2) >> 8) * 3) >> 24;
      e = q * PHASE120 - u;
    }
    buf[w] = word_pattern[(q - grid + 6) % 3];
    grid = (grid + 2) % 3;
  }
  phase = ph;
  err = e;
}

static void sound_task(void *) {
  static uint32_t buf[SOUND_BLOCK_WORDS];
  uint32_t wphase = 0, werr = 0;
  int wq = 0, wgrid = 0, wcount = 0;

  // Audio synthesis state @ 15,625 Hz
  const float FS = 15625.0f;
  // Convert frequency deviation Hz -> 32-bit word phase increment:
  // dword = dev_hz * 32 / 27000000 * 2^32 = dev_hz * 5089.739
  const float DEV_TO_DWORD = (32.0f / (float)BIT_RATE) * 4294967296.0f;
  const float PEAK_DEV_HZ  = 16000.0f; // +/- 16 kHz clean NTSC FM modulation

  uint32_t sample_idx = 0;
  uint32_t tone_phase = 0;
  uint32_t last_boop_seq = 0;
  uint32_t boop_remain = 0;
  uint32_t boop_inc = 0;

  for (;;) {
    int mode = current_mode;
    float freq = 0.0f;
    float env  = 0.0f;

    if (mode == MODE_CHIME) {
      // 3.0-second cycle (46,875 samples):
      //   0.00 - 0.18s: C5 (523.25 Hz)
      //   0.18 - 0.36s: E5 (659.25 Hz)
      //   0.36 - 0.62s: G5 (783.99 Hz)
      //   0.62 - 3.00s: Clean silent FM carrier (demonstrates static quieting!)
      uint32_t pos = sample_idx % 46875;
      uint32_t n1 = 2812, n2 = 5625, n3 = 9687;
      uint32_t local = 0, len = 0;
      if (pos < n1) {
        freq = 523.25f; local = pos; len = n1;
      } else if (pos < n2) {
        freq = 659.25f; local = pos - n1; len = n2 - n1;
      } else if (pos < n3) {
        freq = 783.99f; local = pos - n2; len = n3 - n2;
      }
      if (len > 0) {
        float attack = min(1.0f, local / 140.0f);
        float decay  = min(1.0f, (len - local) / 450.0f);
        env = attack * decay;
      }
    } else if (mode == MODE_TONE) {
      freq = 440.0f;
      env  = 1.0f;
    } else if (mode == MODE_BOUNCE) {
      uint32_t seq = boop_trigger_seq;
      if (seq != last_boop_seq) {
        last_boop_seq = seq;
        float bf = (float)boop_trigger_freq;
        boop_inc = (uint32_t)(bf / FS * 4294967296.0f);
        boop_remain = 1400; // ~90 ms retro arcade blip
      }
      if (boop_remain > 0) {
        env = min(1.0f, boop_remain / 900.0f);
        tone_phase += boop_inc;
        boop_remain--;
      }
    }

    if (freq > 0.0f) {
      uint32_t inc = (uint32_t)(freq / FS * 4294967296.0f);
      tone_phase += inc;
    }

    float sample = (env > 0.0f) ? (sine_lut[tone_phase >> 24] * env) : 0.0f;
    int32_t s_dword = (int32_t)(sample * PEAK_DEV_HZ * DEV_TO_DWORD);
    make_word_sound_block((uint32_t)s_dword, buf, wphase, werr, wq, wgrid, wcount);

    if ((sample_idx & 255) == 0) {
      audio_meter = (int)(env * 15.0f + 0.5f);
    }
    sample_idx++;

    size_t w;
    i2s_channel_write(sound_tx, buf, sizeof(buf), &w, portMAX_DELAY);
  }
}

// ============================================================================
// Setup & Animated Overlay Loop (30 fps double-buffered on Core 1)
// ============================================================================
static const char *mode_label(int m) {
  switch (m) {
    case MODE_CHIME:  return "FM: CHIME";
    case MODE_TONE:   return "FM: 440HZ";
    case MODE_QUIET:  return "FM: QUIET";
    case MODE_BOUNCE: return "FM: BOOP!";
    default:          return "FM: ON";
  }
}

static void print_banner() {
  Serial.println();
  Serial.println("==========================================================");
  Serial.println("  1986 BROADCAST TEST CARD ('HELLO CRT!') - VHF CHANNEL 4");
  Serial.println("  Picture Wire : Pin D4 (GPIO 4) -> 67.50 MHz (Ch 4 Video)");
  Serial.println("  Sound Wire   : Pin D5 (GPIO 5) -> 72.00 MHz (+4.5MHz FM)");
  Serial.println("  SAFETY       : Air-couple wires NEAR TV VHF screws!");
  Serial.println("  Controls     : Press BOOT button or send 1,2,3,4,w32..96");
  Serial.println("==========================================================");
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);

  fb[0]         = (uint8_t *)heap_caps_malloc(VID_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  fb[1]         = (uint8_t *)heap_caps_malloc(VID_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  backdrop_card = (uint8_t *)heap_caps_malloc(VID_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  backdrop_bars = (uint8_t *)heap_caps_malloc(VID_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

  if (!fb[0] || !fb[1] || !backdrop_card || !backdrop_bars) {
    Serial.println("#FATAL: framebuffer allocation failed!");
    for (;;) delay(1000);
  }

  build_rf_tables();
  self_test();
  build_backdrops();
  memcpy(fb[0], backdrop_card, VID_BYTES);
  memcpy(fb[1], backdrop_card, VID_BYTES);

  pic_tx   = start_i2s(I2S_NUM_0, PIN_PICTURE);
  sound_tx = start_i2s(I2S_NUM_1, PIN_SOUND);

  // Core 0: Dedicated FM Sound Carrier @ 72.0 MHz
  // Core 1: Picture Carrier @ 67.5 MHz + lightweight 30 fps UI overlay
  xTaskCreatePinnedToCore(sound_task,   "sound", 4096, NULL, configMAX_PRIORITIES - 1, NULL, 0);
  xTaskCreatePinnedToCore(picture_task, "pic",   4096, NULL, configMAX_PRIORITIES - 2, NULL, 1);

  print_banner();
  Serial.printf("#ready mode=%d (%s) free_heap=%u\n",
                current_mode + 1, mode_label(current_mode), ESP.getFreeHeap());
}

void loop() {
  // ---- 1. Check BOOT Button & Serial Commands ----
  static bool last_btn = true;
  static uint32_t last_debounce = 0;
  bool btn = digitalRead(PIN_BOOT);
  if (!btn && last_btn && (millis() - last_debounce > 220)) {
    current_mode = (current_mode + 1) % 4;
    last_debounce = millis();
    Serial.printf("#mode %d -> %s\n", current_mode + 1, mode_label(current_mode));
  }
  last_btn = btn;

  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "1" || cmd == "c") current_mode = MODE_CHIME;
    else if (cmd == "2" || cmd == "t") current_mode = MODE_TONE;
    else if (cmd == "3" || cmd == "m") current_mode = MODE_QUIET;
    else if (cmd == "4" || cmd == "b") current_mode = MODE_BOUNCE;
    else if (cmd.startsWith("w")) {
      int w = constrain(cmd.substring(1).toInt(), 24, 96);
      white_lvl = w;
      build_run_lut();
      Serial.printf("#white_lvl=%d\n", w);
    }
    Serial.printf("#status mode=%d (%s) white=%d fps=%.2f\n",
                  current_mode + 1, mode_label(current_mode), white_lvl,
                  fields_sent / max(1.0f, millis() / 1000.0f));
  }

  // Blink onboard LED gently with audio chime/tone
  digitalWrite(PIN_LED, audio_meter > 2 ? HIGH : LOW);

  // ---- 2. Render Next Frame into Back Buffer (~30 fps) ----
  int back = 1 - front_fb;
  uint8_t *dst = fb[back];
  int mode = current_mode;

  if (mode != MODE_BOUNCE) {
    memcpy(dst, backdrop_card, VID_BYTES);

    // Live Broadcast Clock & Audio Status inside bottom of circle
    uint32_t sec = millis() / 1000;
    char clk[20];
    snprintf(clk, sizeof(clk), "ON AIR %02lu:%02lu:%02lu",
             (unsigned long)((sec / 3600) % 100),
             (unsigned long)((sec / 60) % 60),
             (unsigned long)(sec % 60));
    fill_rect(dst, 128 - 47, 138, 94, 11, 15);
    draw_text_centered(dst, 128, 140, clk, 0, 1);

    // Mode label + live FM carrier VU bar
    draw_text_centered(dst, 128, 153, mode_label(mode), 14, 1);
    int vu_w = (audio_meter * 44) / 15;
    draw_rect(dst, 128 - 23, 163, 46, 5, 10);
    if (vu_w > 0) fill_rect(dst, 128 - 22, 164, vu_w, 3, 15);

    // Smoothly bouncing "HELLO CRT!" badge
    static float bx = 34.0f, by = 14.0f, vx = 1.15f, vy = 0.85f;
    const int bw = 68, bh = 15;
    bx += vx;
    by += vy;
    if (bx <= 8.0f)              { bx = 8.0f;              vx =  fabsf(vx); }
    if (bx >= VID_W - bw - 8.0f) { bx = VID_W - bw - 8.0f; vx = -fabsf(vx); }
    if (by <= 8.0f)              { by = 8.0f;              vy =  fabsf(vy); }
    if (by >= VID_H - bh - 8.0f) { by = VID_H - bh - 8.0f; vy = -fabsf(vy); }

    int ix = (int)bx, iy = (int)by;
    fill_rect(dst, ix + 2, iy + 2, bw, bh, 0);  // Drop shadow
    fill_rect(dst, ix, iy, bw, bh, 1);          // Dark card fill
    draw_rect(dst, ix, iy, bw, bh, 15);         // Bright white frame
    draw_text(dst, ix + 5, iy + 4, "HELLO CRT!", 15, 1);
  } else {
    // Mode 4: Full-screen Grayscale Bars + Large Bouncing DVD-style Logo w/ Boops
    memcpy(dst, backdrop_bars, VID_BYTES);

    static float dx = 40.0f, dy = 40.0f, dvx = 1.6f, dvy = 1.2f;
    const int lw = 128, lh = 34;
    dx += dvx;
    dy += dvy;
    int hits = 0;
    if (dx <= 6.0f)              { dx = 6.0f;              dvx =  fabsf(dvx); hits++; }
    if (dx >= VID_W - lw - 6.0f) { dx = VID_W - lw - 6.0f; dvx = -fabsf(dvx); hits++; }
    if (dy <= 6.0f)              { dy = 6.0f;              dvy =  fabsf(dvy); hits++; }
    if (dy >= 162.0f - lh)       { dy = 162.0f - lh;       dvy = -fabsf(dvy); hits++; }

    if (hits > 0) {
      boop_trigger_freq = (hits >= 2) ? 1047 : 660; // High C6 on corner hit!
      boop_trigger_seq++;
    }

    int ix = (int)dx, iy = (int)dy;
    fill_rect(dst, ix + 3, iy + 3, lw, lh, 0);
    fill_rect(dst, ix, iy, lw, lh, 1);
    draw_rect(dst, ix, iy, lw, lh, 15);
    draw_rect(dst, ix + 2, iy + 2, lw - 4, lh - 4, 11);
    draw_text_centered(dst, ix + lw / 2, iy + 6,  "HELLO CRT!", 15, 2);
    draw_text_centered(dst, ix + lw / 2, iy + 23, "VHF CHANNEL 4", 13, 1);
  }

  // Atomic buffer flip (latched cleanly between fields by picture_task)
  front_fb = back;

  // Periodic serial heartbeat every 5 seconds
  static uint32_t last_log = 0, last_fields = 0;
  if (millis() - last_log >= 5000) {
    float dt = (millis() - last_log) / 1000.0f;
    Serial.printf("#tx ch4 %.2f fields/s (target 59.64) mode=%d (%s)\n",
                  (fields_sent - last_fields) / dt, current_mode + 1, mode_label(current_mode));
    last_fields = fields_sent;
    last_log = millis();
  }

  delay(33); // ~30 fps animation update, yields plenty of idle time
}
