/* Live Robot 36 receive from the TD-H9 front end. All state is volatile
 * across module loads. The display is written one row at a time. */
#include "app_theme.h"
#include "../aprs/aprs_resident_config.h"
#include "robot36.h"
#include "robot36_audio.h"
#include "robot36_pass.h"

enum { IMAGE_ROWS = 120, STATUS_Y = 120, LCD_CHUNK = 64, RX_ON = 0xbff5, TX_ON = 0x4000 };
enum { RECEIVE_CANCEL, RECEIVE_DONE, RECEIVE_BUSY, RECEIVE_AUDIO, RECEIVE_DROPPED };

#define TICK (*(const volatile uint32_t *)0x1d8b0u)
#define WORKING_FREQ (*(volatile uint32_t *)0x11c8cu)
#define WORKING_BAND (*(volatile uint8_t *)0x12b9du)
#define RF_ASLEEP (*(const volatile uint8_t *)0x11b01u)
#define RF_WAKE() ((void (*)(void))0x01e5969cu)()
#define SPEAKER_STATE (*(const volatile uint8_t *)0x11b4du)
#define SPEAKER(on) ((void (*)(unsigned))0x01e52328u)(on)
#define DECODER (*(struct robot36 *)0x2b3d0u)

unsigned radio_scan_read_reg(unsigned reg);
void radio_scan_write_reg(unsigned reg, unsigned value);
void radio_scan_retune(void);
void radio_scan_filter(unsigned frequency);

_Static_assert(sizeof(struct robot36) <= 0x2b818u - 0x2b3d0u,
               "Robot 36 state overlaps the audio driver");

static const uint8_t rx_registers[] = { 0x30, 0x31, 0x32, 0x37, 0x47, 0x48, 0x50, 0x51, 0x58, 0x70, 0x71 };

static void status(const char *text, uint16_t color)
{
    gfx_fill(0, STATUS_Y, H9_WIDTH, H9_HEIGHT - STATUS_Y, UI_BG);
    gfx_text(UI_LEFT, STATUS_Y, text, UI_CELLS, 1, color, UI_BG);
}

static void draw_row(unsigned row, const uint16_t *pixels)
{
    if (row >= IMAGE_ROWS) return;
    uint8_t bytes[LCD_CHUNK];
    h9_lcd_window(0, row, H9_WIDTH - 1, row);
    for (unsigned x = 0; x < H9_WIDTH; x += LCD_CHUNK / 2) {
        for (unsigned p = 0; p < LCD_CHUNK / 2; ++p) {
            uint16_t color = pixels[x + p];
            bytes[2 * p] = (uint8_t)(color >> 8);
            bytes[2 * p + 1] = (uint8_t)color;
        }
        h9_lcd_write(bytes, sizeof bytes);
    }
}

static void open_audio(void)
{
    radio_scan_write_reg(0x47, 0x6140); /* stock receive AF mode */
    radio_scan_write_reg(0x30, RX_ON); /* stock open squelch */
}

static void tune_receive(uint32_t frequency, unsigned band)
{
    WORKING_FREQ = frequency;
    WORKING_BAND = (uint8_t)band;
    radio_scan_filter(frequency);
    radio_scan_retune();
}

static void tune_pass(const struct robot36_pass *pass, uint32_t tick)
{
    uint32_t target = robot36_pass_frequency(pass, tick + 18u * ROBOT36_TICKS_PER_SECOND);
    tune_receive(target, target > 29999999u);
}

static unsigned capture_image(const struct robot36_pass *pass, unsigned input)
{
    robot36_audio_select(input);
    unsigned rate = robot36_audio_start();
    if (!rate) return RECEIVE_AUDIO;
    unsigned result = RECEIVE_AUDIO;
    if (!robot36_init(&DECODER, rate)) goto stop;

    uint32_t checked = TICK, last_samples = checked, tuned = checked;
    unsigned receiving = 0, drawn = 0;
    status(input == ROBOT36_AUDIO_MIC ? "MIC: WAITING  BACK STOP" : "LINE: WAITING  BACK STOP", UI_HINT);
    for (;;) {
        int16_t pcm[64];
        int count = robot36_audio_read(pcm, sizeof pcm / sizeof *pcm);
        if (count < 0) {
            result = RECEIVE_DROPPED;
            break;
        }
        if (count) last_samples = TICK;
        for (int i = 0; i < count; ++i) {
            unsigned update = robot36_push(&DECODER, pcm[i]);
            if (update == ROBOT36_SEARCH) {
                receiving = 0;
            } else if (!receiving) {
                if (drawn) gfx_fill(0, 0, H9_WIDTH, IMAGE_ROWS, UI_BG);
                status("DECODING ROBOT 36", UI_OK);
                receiving = 1;
            }
            if (update == ROBOT36_ROW || update == ROBOT36_DONE) {
                draw_row(DECODER.rows - 1, DECODER.row);
                drawn = 1;
                if (update == ROBOT36_DONE) {
                    result = RECEIVE_DONE;
                    goto stop;
                }
            }
        }
        uint32_t now = TICK;
        if (now - checked >= 2) {
            checked = now;
            if (h9_key() == H9_KEY_BACK) {
                result = RECEIVE_CANCEL;
                break;
            }
            if (radio_scan_read_reg(0x30) & TX_ON) {
                result = RECEIVE_BUSY;
                break;
            }
        }
        if (now - last_samples >= 100) break;

        /* Center the next 36 s image on its predicted midpoint. A stock
         * retune interrupts AF briefly, so preserve the carrier once VIS
         * acquisition has started (see robot36_receiving below). */
        if (pass && !robot36_receiving(&DECODER) && now - tuned >= 50) {
            tuned = now;
            uint32_t target = robot36_pass_frequency(pass, now + 18u * ROBOT36_TICKS_PER_SECOND);
            uint32_t delta = target > WORKING_FREQ ? target - WORKING_FREQ : WORKING_FREQ - target;
            if (delta >= 40) {
                /* A retune invalidates queued samples and VIS timing. */
                robot36_audio_stop();
                tune_receive(target, target > 29999999u);
                open_audio();
                SPEAKER(input == ROBOT36_AUDIO_MIC);
                robot36_audio_select(input);
                rate = robot36_audio_start();
                if (!rate) return RECEIVE_AUDIO;
                if (!robot36_init(&DECODER, rate)) goto stop;
                last_samples = TICK;
            }
        }
        if (!count) h9_delay(10);
    }
stop:
    robot36_audio_stop();
    return result;
}

/* Check that the selected PCM input hears the RF chip's AF output using
 * the local test oscillator. Only the AF DAC bit is changed in reg 0x30. */
static unsigned test_audio(unsigned input)
{
    radio_scan_write_reg(0x71, 0x3065); /* Tone 1: 1200 Hz with the 26 MHz crystal */
    radio_scan_write_reg(0x70, 0x9000);
    radio_scan_write_reg(0x47, 0x6240); /* route Tone 1 to AF */
    radio_scan_write_reg(0x30, radio_scan_read_reg(0x30) | 0x0200);
    h9_delay(20);
    robot36_audio_select(input);
    unsigned rate = robot36_audio_start();
    unsigned samples = 0, edges = 0;
    int dc = 0, high = 0;
    uint32_t started = TICK;
    while (rate && samples < 2048 && TICK - started < 50) {
        int16_t pcm[64];
        int n = robot36_audio_read(pcm, sizeof pcm / sizeof *pcm);
        if (n < 0) break;
        if (!n) h9_delay(10);
        for (int i = 0; i < n; ++i) {
            dc += pcm[i] - (dc >> 6);
            int ac = pcm[i] - (dc >> 6);
            if (ac > 64 && !high) {
                high = 1;
                if (samples >= 256) ++edges;
            } else if (ac < -64) high = 0;
            ++samples;
        }
    }
    robot36_audio_stop();
    unsigned hz = samples >= 2048 ? edges * rate / (samples - 256) : 0;
    return hz >= 1100 && hz <= 1300 ? RECEIVE_DONE : RECEIVE_AUDIO;
}

static unsigned receive_image(const struct h9_runtime_api *runtime, const struct robot36_pass *pass, unsigned input, unsigned check)
{
    if (!runtime->receive(1)) return RECEIVE_BUSY;
    if (RF_ASLEEP) RF_WAKE();
    unsigned saved_band = WORKING_BAND;
    unsigned saved_speaker = SPEAKER_STATE & 1u;
    uint32_t saved_frequency = WORKING_FREQ;
    uint16_t saved[sizeof rx_registers];
    for (unsigned i = 0; i < sizeof rx_registers; ++i) saved[i] = radio_scan_read_reg(rx_registers[i]);
    if (pass) tune_pass(pass, TICK);
    SPEAKER(input == ROBOT36_AUDIO_MIC);
    if (!check) open_audio();
    unsigned result = check ? test_audio(input) : capture_image(pass, input);

    /* Release the guard on an unexpected transmission so stock can unkey. */
    if (radio_scan_read_reg(0x30) & TX_ON) {
        runtime->receive(0);
        return RECEIVE_BUSY;
    }
    if (pass) tune_receive(saved_frequency, saved_band);
    for (unsigned i = 0; i < sizeof rx_registers; ++i) radio_scan_write_reg(rx_registers[i], saved[i]);
    SPEAKER(saved_speaker);
    runtime->receive(0);
    return result;
}

unsigned module_main(const struct h9_api *loader, unsigned self)
{
    (void)self;
    struct robot36_pass pass;
    unsigned planned = robot36_pass_take(&pass, TICK);
    uint32_t frequency = WORKING_FREQ;
    const struct h9_runtime_api *runtime = aprs_runtime(loader);
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    if (!runtime || !(loader->resident->features & H9_RUNTIME_RECEIVE) || !runtime->receive) {
        ui_title("ROBOT 36");
        gfx_text(UI_LEFT, 36, "UPDATE H9 FIRMWARE", UI_CELLS, 1, UI_TEXT, UI_BG);
        ui_footer("BACK TO TOOLBOX");
        gfx_wait_release();
        while (gfx_wait_key() != H9_KEY_BACK) {}
        return 0;
    }
    if (!planned && (frequency < 1800000u || frequency > 60000000u)) {
        ui_title("ROBOT 36");
        gfx_text(UI_LEFT, 36, "SELECT AN FM CHANNEL", UI_CELLS, 1, UI_TEXT, UI_BG);
        ui_footer("BACK TO TOOLBOX");
        gfx_wait_release();
        while (gfx_wait_key() != H9_KEY_BACK) {}
        return 0;
    }
    robot36_audio_init();
    unsigned input = 0;
    for (;;) {
        gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
        ui_title("ROBOT 36");
        gfx_text(UI_LEFT, 32, planned ? "ISS-TV WITH DOPPLER" : "CURRENT CHANNEL", UI_CELLS, 1, UI_TEXT, UI_BG);
        gfx_text(UI_LEFT, 73, "BLUETOOTH MUST BE OFF", UI_CELLS, 1, UI_DIM, UI_BG);
        gfx_text(UI_LEFT, 94, "1 TEST AUDIO", UI_CELLS, 1, UI_HINT, UI_BG);
        ui_footer("MENU RX   UP/DN   BACK");
        gfx_wait_release();
        for (;;) {
            gfx_fill(0, 51, H9_WIDTH, 8, UI_BG);
            gfx_text(UI_LEFT, 51, input == ROBOT36_AUDIO_MIC ? "SPEAKER TO MIC" : "DIRECT AUDIO INPUT", UI_CELLS, 1, UI_TEXT, UI_BG);
            unsigned key = gfx_wait_key();
            if (key == H9_KEY_BACK) return 0;
            if (key == H9_KEY_MENU) break;
            if (key == H9_KEY_1) {
                unsigned test = receive_image(runtime, 0, input, 1);
                status(test == RECEIVE_DONE ? "1200 HZ TONE DETECTED" : "AUDIO TEST FAILED",
                       test == RECEIVE_DONE ? UI_OK : UI_DANGER);
            }
            if (key == H9_KEY_UP || key == H9_KEY_DOWN) input ^= 1;
            gfx_wait_release();
        }

        gfx_fill(0, 0, H9_WIDTH, IMAGE_ROWS, UI_BG);
        gfx_wait_release();
        for (;;) {
            unsigned result = receive_image(runtime, planned ? &pass : 0, input, 0);
            if (result == RECEIVE_CANCEL) break;
            static const char *const messages[] = {
                "", "DONE    MENU NEXT / BACK", "RADIO BUSY     MENU RETRY",
                "NO AUDIO       MENU RETRY", "AUDIO LOST     MENU RETRY"
            };
            status(messages[result], result == RECEIVE_DONE ? UI_OK : UI_DANGER);
            gfx_wait_release();
            unsigned key;
            do { key = gfx_wait_key(); } while (key != H9_KEY_BACK && key != H9_KEY_MENU);
            if (key == H9_KEY_BACK) break;
            gfx_fill(0, 0, H9_WIDTH, IMAGE_ROWS, UI_BG);
            gfx_wait_release();
        }
    }
}
