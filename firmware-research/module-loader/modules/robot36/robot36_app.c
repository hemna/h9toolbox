/* Live Robot 36 receive from the TD-H9 front end. The display and flash
 * sampler each consume decoded rows. */
#include "app_theme.h"
#include "../aprs/aprs_resident_config.h"
#include "robot36.h"
#include "robot36_audio.h"
#include "robot36_gallery.h"
#include "robot36_pass.h"

enum { IMAGE_ROWS = 120, STATUS_Y = 120, LCD_CHUNK = 64, RX_ON = 0xbff5, TX_ON = 0x4000 };
enum {
    RECEIVE_CANCEL, RECEIVE_DONE, RECEIVE_BUSY, RECEIVE_START_FAILED, RECEIVE_NO_PCM,
    RECEIVE_DROPPED, RECEIVE_QUIET, RECEIVE_WRONG_TONE, RECEIVE_NO_MEMORY, RECEIVE_SHORT,
    RECEIVE_SAVED, RECEIVE_PARTIAL, RECEIVE_UNSAVED, RECEIVE_SIGNAL_LOST
};

struct audio_test {
    unsigned hz, peak;
};

struct capture {
    struct robot36 decoder;
    struct h9_sstv_capture flash;
};

#define TICK (*(const volatile uint32_t *)0x1d8b0u)
#define WORKING_FREQ (*(volatile uint32_t *)0x11c8cu)
#define WORKING_BAND (*(volatile uint8_t *)0x12b9du)
#define RF_ASLEEP (*(const volatile uint8_t *)0x11b01u)
#define RF_WAKE() ((void (*)(void))0x01e5969cu)()
#define SPEAKER_STATE (*(const volatile uint8_t *)0x11b4du)
#define SPEAKER_DIR (*(volatile uint32_t *)0x1e5008u)
#define SPEAKER(on) ((void (*)(unsigned))0x01e52328u)(on)
#define STOCK_ALLOCATE ((void *(*)(unsigned))0x01e31068u)
#define STOCK_FREE ((void (*)(void *))0x01e31066u)

unsigned radio_scan_read_reg(unsigned reg);
void radio_scan_write_reg(unsigned reg, unsigned value);
void radio_scan_retune(void);
void radio_scan_filter(unsigned frequency);

static const uint8_t rx_registers[] = { 0x30, 0x31, 0x32, 0x37, 0x47, 0x48, 0x50, 0x51, 0x58, 0x70, 0x71 };

void robot36_status(const char *text, uint16_t color)
{
    gfx_fill(0, STATUS_Y, H9_WIDTH, H9_HEIGHT - STATUS_Y, UI_BG);
    gfx_text(UI_LEFT, STATUS_Y, text, UI_CELLS, 1, color, UI_BG);
}

static const char *capture_status(unsigned result)
{
    static const char *const messages[] = {
        "", "IMAGE COMPLETE", "RADIO BUSY", "ADC START FAILED", "NO ADC SAMPLES",
        "ADC SAMPLES DROPPED", "AUDIO LEVEL TOO LOW", "1200 HZ TONE NOT FOUND", "NOT ENOUGH MEMORY",
        "ADC STREAM STOPPED", "IMAGE SAVED", "PARTIAL IMAGE SAVED", "IMAGE NOT SAVED",
        "SIGNAL LOST",
    };
    if (result == RECEIVE_START_FAILED) {
        switch (robot36_audio_last_error()) {
        case ROBOT36_AUDIO_BT_ON: return "BT EXTENDED MODE ON";
        case ROBOT36_AUDIO_PIN_OUTPUT: return "AUDIO PIN UNAVAILABLE";
        case ROBOT36_AUDIO_ADC_UNINITIALIZED: return "ADC NOT INITIALIZED";
        case ROBOT36_AUDIO_ADC_BUSY: return "ADC BUSY";
        case ROBOT36_AUDIO_NO_MEMORY: return "NOT ENOUGH MEMORY";
        case ROBOT36_AUDIO_MIC_CAPLESS: return "MIC MODE UNAVAILABLE";
        case ROBOT36_AUDIO_DMA_START: return "ADC DMA DID NOT START";
        default: break;
        }
    }
    return messages[result];
}

static void print_digits(char *digits, unsigned width, unsigned value)
{
    while (width) {
        digits[--width] = (char)('0' + value % 10);
        value /= 10;
    }
}

static void report_test(unsigned result, struct audio_test *test)
{
    gfx_fill(0, 106, H9_WIDTH, 8, UI_BG);
    if (test->peak) {
        char readings[] = "0000 HZ   PEAK 00000";
        print_digits(readings, 4, test->hz);
        print_digits(readings + 15, 5, test->peak);
        gfx_text(UI_LEFT, 106, readings, UI_CELLS, 1, UI_TEXT, UI_BG);
    }
    robot36_status(result == RECEIVE_DONE ? "1200 HZ TONE DETECTED" : capture_status(result),
           result == RECEIVE_DONE ? UI_OK : UI_DANGER);
}

void robot36_draw_row(unsigned row, const uint16_t *pixels)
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

static unsigned capture_image(const struct robot36_pass *pass, unsigned input,
                              const struct h9_sstv_storage_ops *storage)
{
    struct capture *capture = STOCK_ALLOCATE(sizeof *capture);
    if (!capture) return RECEIVE_NO_MEMORY;
    struct robot36 *decoder = &capture->decoder;
    unsigned saving = storage && storage->begin(&capture->flash);
    unsigned drawn = 0;
    robot36_audio_select(input);
    unsigned rate = robot36_audio_start();
    unsigned result = RECEIVE_START_FAILED;
    if (!rate || !robot36_init(decoder, rate)) goto stop;
    result = RECEIVE_NO_PCM;

    uint32_t checked = TICK, last_samples = checked, tuned = checked;
    robot36_status("LISTENING   BACK STOP", UI_HINT);
    for (;;) {
        int16_t pcm[64];
        int count = robot36_audio_read(pcm, sizeof pcm / sizeof *pcm);
        if (count < 0) {
            result = RECEIVE_DROPPED;
            break;
        }
        if (count) last_samples = TICK;
        for (int i = 0; i < count; ++i) {
            unsigned update = robot36_push(decoder, pcm[i]);
            if (update == ROBOT36_SEARCH && drawn) {
                result = RECEIVE_SIGNAL_LOST;
                goto stop;
            }
            if (update == ROBOT36_ROW || update == ROBOT36_DONE) {
                if (saving) saving = storage->row(&capture->flash, decoder->row);
                if (!drawn) robot36_status("DECODING ROBOT 36", UI_OK);
                robot36_draw_row(decoder->rows - 1, decoder->row);
                drawn = 1;
                if (update == ROBOT36_DONE) {
                    result = RECEIVE_DONE;
                    goto stop;
                }
            }
        }
        if (saving) saving = storage->flush(&capture->flash);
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
        if (pass && !robot36_receiving(decoder) && now - tuned >= 50) {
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
                if (!rate || !robot36_init(decoder, rate)) {
                    result = RECEIVE_START_FAILED;
                    goto stop;
                }
                last_samples = TICK;
            }
        }
        if (!count) h9_delay(10);
    }
stop:
    robot36_audio_stop();
    if (storage && drawn)
        result = saving && storage->finish(&capture->flash)
            ? (result == RECEIVE_DONE ? RECEIVE_SAVED : RECEIVE_PARTIAL) : RECEIVE_UNSAVED;
    STOCK_FREE(capture);
    return result;
}

/* Follow the stock local tone sequence. Reg 0x30 = 0x0302 powers
 * the oscillator and AF DAC with the RF transmitter disabled. */
static unsigned test_audio(unsigned input, struct audio_test *test)
{
    radio_scan_write_reg(0x47, 0x6040);
    radio_scan_write_reg(0x48, 0);
    h9_delay(20);
    radio_scan_write_reg(0x47, 0x6240);
    radio_scan_write_reg(0x70, 0x9400);
    radio_scan_write_reg(0x71, 0x3065);
    radio_scan_write_reg(0x50, 0xbb18);
    radio_scan_write_reg(0x30, 0);
    radio_scan_write_reg(0x30, 0x0302);
    h9_delay(20);
    SPEAKER(input == ROBOT36_AUDIO_MIC);
    radio_scan_write_reg(0x50, 0x3b18);

    robot36_audio_select(input);
    unsigned rate = robot36_audio_start();
    if (!rate) return RECEIVE_START_FAILED;
    unsigned result = RECEIVE_NO_PCM, samples = 0, edges = 0;
    int dc = 0, high = 0;
    uint32_t started = TICK;
    while (samples < 4096 && TICK - started < 60) {
        int16_t pcm[64];
        int n = robot36_audio_read(pcm, sizeof pcm / sizeof *pcm);
        if (n < 0) {
            result = RECEIVE_DROPPED;
            break;
        }
        if (!n) h9_delay(10);
        for (int i = 0; i < n; ++i) {
            dc += pcm[i] - (dc >> 6);
            int ac = pcm[i] - (dc >> 6);
            if (samples++ < 256) continue;
            unsigned amplitude = (unsigned)(ac < 0 ? -ac : ac);
            if (amplitude > test->peak) test->peak = amplitude;
            if (ac > 16 && !high) {
                high = 1;
                ++edges;
            } else if (ac < -16) high = 0;
        }
    }
    robot36_audio_stop();
    if (samples < 4096)
        return result == RECEIVE_NO_PCM && samples ? RECEIVE_SHORT : result;
    test->hz = edges * rate / (samples - 256);
    if (test->peak < 32) return RECEIVE_QUIET;
    return test->hz >= 1100 && test->hz <= 1300 ? RECEIVE_DONE : RECEIVE_WRONG_TONE;
}

static unsigned receive_image(const struct h9_runtime_api *runtime, const struct robot36_pass *pass,
                              unsigned input, struct audio_test *test,
                              const struct h9_sstv_storage_ops *storage)
{
    if (!runtime->receive(1)) return RECEIVE_BUSY;
    if (RF_ASLEEP) RF_WAKE();
    unsigned saved_band = WORKING_BAND;
    unsigned saved_speaker = SPEAKER_STATE & 1u;
    unsigned saved_speaker_dir = SPEAKER_DIR & 8u;
    uint32_t saved_frequency = WORKING_FREQ;
    uint16_t saved[sizeof rx_registers];
    for (unsigned i = 0; i < sizeof rx_registers; ++i) saved[i] = radio_scan_read_reg(rx_registers[i]);
    if (pass) tune_pass(pass, TICK);
    SPEAKER(0);
    if (input == ROBOT36_AUDIO_MIC) SPEAKER_DIR &= ~8u;
    if (!test && input == ROBOT36_AUDIO_MIC) SPEAKER(1);
    if (!test) open_audio();
    unsigned result = test ? test_audio(input, test) : capture_image(pass, input, storage);

    /* Release the guard on an unexpected transmission so stock can unkey. */
    if (radio_scan_read_reg(0x30) & TX_ON) {
        runtime->receive(0);
        return RECEIVE_BUSY;
    }
    if (pass) tune_receive(saved_frequency, saved_band);
    for (unsigned i = 0; i < sizeof rx_registers; ++i) radio_scan_write_reg(rx_registers[i], saved[i]);
    SPEAKER(saved_speaker);
    if (input == ROBOT36_AUDIO_MIC) SPEAKER_DIR = (SPEAKER_DIR & ~8u) | saved_speaker_dir;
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
    const struct h9_sstv_storage_ops *storage = loader->resident->features & H9_RUNTIME_SSTV ? runtime->sstv : 0;
    unsigned can_receive = planned || (frequency >= 1800000u && frequency <= 60000000u);
    robot36_audio_init();
    unsigned input = 0;
    for (;;) {
        gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
        ui_title("ROBOT 36");
        gfx_text(UI_LEFT, 32, planned ? "ISS-TV WITH DOPPLER" : "CURRENT CHANNEL", UI_CELLS, 1, UI_TEXT, UI_BG);
        gfx_text(UI_LEFT, 73, "BT EXTENDED MODE OFF", UI_CELLS, 1, UI_DIM, UI_BG);
        gfx_text(UI_LEFT, 94, "1 TEST AUDIO", UI_CELLS, 1, UI_HINT, UI_BG);
        if (storage) gfx_text(UI_LEFT + 84, 94, "2 IMAGES", 8, 1, UI_HINT, UI_BG);
        ui_footer("MENU RX   UP/DN   BACK");
        gfx_wait_release();
        unsigned key;
        for (;;) {
            gfx_fill(0, 51, H9_WIDTH, 8, UI_BG);
            gfx_text(UI_LEFT, 51, input == ROBOT36_AUDIO_MIC ? "SPEAKER TO MIC" : "DIRECT AUDIO INPUT", UI_CELLS, 1, UI_TEXT, UI_BG);
            key = gfx_wait_key();
            if (key == H9_KEY_BACK) return 0;
            if (storage && key == H9_KEY_2) {
                robot36_gallery(storage);
                break;
            }
            if ((key == H9_KEY_MENU || key == H9_KEY_1) && !can_receive) {
                robot36_status("SELECT AN FM CHANNEL", UI_HINT);
            } else if (key == H9_KEY_MENU) {
                break;
            } else if (key == H9_KEY_1) {
                struct audio_test test = {0};
                unsigned result = receive_image(runtime, 0, input, &test, 0);
                report_test(result, &test);
            }
            if (key == H9_KEY_UP || key == H9_KEY_DOWN) input ^= 1;
            gfx_wait_release();
        }
        if (key == H9_KEY_2) continue;

        gfx_fill(0, 0, H9_WIDTH, IMAGE_ROWS, UI_BG);
        gfx_wait_release();
        for (;;) {
            unsigned result = receive_image(runtime, planned ? &pass : 0, input, 0, storage);
            if (result == RECEIVE_CANCEL) break;
            robot36_status(capture_status(result),
                   result == RECEIVE_DONE || result == RECEIVE_SAVED || result == RECEIVE_PARTIAL ? UI_OK : UI_DANGER);
            gfx_wait_release();
            do { key = gfx_wait_key(); } while (key != H9_KEY_BACK && key != H9_KEY_MENU);
            if (key == H9_KEY_BACK) break;
            gfx_fill(0, 0, H9_WIDTH, IMAGE_ROWS, UI_BG);
            gfx_wait_release();
        }
    }
}
