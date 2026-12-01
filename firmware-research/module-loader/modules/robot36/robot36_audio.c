#include "robot36_audio.h"

#include <stddef.h>

enum { SAMPLE_RATE = 16000, DMA_POINTS = 128, RING_POINTS = 1024 };
enum { ADC_ENABLE = 0x30, BT_EXTENDED_MODE = 0xC1B0 };
#define ADC_FORMAT 0xFF0F0F0Fu

struct audio_adc_output {
    struct audio_adc_output *next, *prev;
    void *context;
    void (*receive)(void *, const int16_t *, int);
};

struct audio_adc_channel {
    uint8_t gain, buffer_count, input, reserved;
    uint16_t buffer_bytes, sample_rate;
    int16_t *buffers;
    void *driver;
};

struct audio_adc_mic {
    uint8_t gain, buffer_count;
    uint16_t buffer_bytes, sample_rate;
    int16_t *buffers;
    void *driver;
};

struct audio_adc_driver {
    struct audio_adc_output *first, *last;
    const void *platform;
    int32_t references;
    uint8_t channels, input, state;
};

struct adc_session {
    struct audio_adc_output output;
    union {
        struct audio_adc_channel line;
        struct audio_adc_mic mic;
    } channel;
    uint32_t pin[4], adc_config, adc_address, adc_length, adc_period;
    uint32_t analog[8];
    uint8_t driver_state, driver_input;
    volatile uint16_t head, tail;
    volatile uint8_t overrun;
    int16_t dma[2 * DMA_POINTS] __attribute__((aligned(4)));
    int16_t ring[RING_POINTS];
};

struct audio_state {
    struct adc_session *capture;
    uint8_t input, last_error;
};

static const struct line_input {
    uint32_t gpio;
    uint8_t pin, mask;
} inputs[ROBOT36_AUDIO_INPUTS] = {
    {0x1E5008u, 1, 0x08}, /* LINE0 R, PA1 */
    {0x1E5088u, 6, 0x00}, /* Stock microphone pad, PC6 */
};

/* Restore only the fields touched by stock input setup or teardown. */
static const struct analog_field {
    uint8_t offset;
    uint32_t line_mask, mic_mask;
} analog_fields[] = {
    {0, 0x00000003u, 0x00000003u},
    {8, 0x000000AAu, 0},
    {12, 0x00010018u, 0x00010008u},
    {32, 0x003FE0F0u, 0x00031F00u},
    {36, 0xFFFD0001u, 0},
    {40, 0x00003FFFu, 0xFFFFC000u},
    {44, 0x001FFFFFu, 0x001FFFF0u},
    {48, 0, 0x0AF3CD57u},
};

#define REG8(address) (*(volatile uint8_t *)(uintptr_t)(address))
#define REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define AUDIO (*(struct audio_state *)0x2B818u)
#define DRIVER ((volatile struct audio_adc_driver *)0x12358u)
#define ANALOG 0x1E19C0u
#define ADC 0x1E2F40u
#define GPIO_DIR(input) REG32((input)->gpio)
#define STOCK_ALLOCATE ((void *(*)(unsigned))0x01E31068u)
#define STOCK_FREE ((void (*)(void *))0x01E31066u)
#define STOCK_MIC_OPEN ((void (*)(struct audio_adc_mic *))0x01E44F54u)
#define STOCK_MIC_GAIN ((void (*)(struct audio_adc_mic *, unsigned))0x01E44F3Au)
#define STOCK_MIC_RATE ((void (*)(struct audio_adc_mic *, unsigned))0x01E4505Eu)
#define STOCK_MIC_BUFFERS ((void (*)(int16_t *, unsigned))0x01E45062u)
#define STOCK_MIC_START ((void (*)(struct audio_adc_mic *))0x01E45202u)
#define STOCK_ADC_DISABLE ((void (*)(void))0x01E44D18u)
#define STOCK_OPEN ((void (*)(struct audio_adc_channel *, unsigned))0x01E45218u)
#define STOCK_GAIN ((void (*)(struct audio_adc_channel *, unsigned))0x01E45442u)
#define STOCK_RATE ((void (*)(struct audio_adc_channel *, unsigned))0x01E4543Cu)
#define STOCK_BUFFERS ((void (*)(struct audio_adc_channel *, int16_t *, unsigned))0x01E45492u)
#define STOCK_ADD ((void (*)(struct audio_adc_output *))0x01E45078u)
#define STOCK_START ((void (*)(struct audio_adc_channel *))0x01E454CCu)
#define STOCK_REMOVE ((void (*)(struct audio_adc_output *))0x01E44D5Eu)
#define STOCK_CLOSE ((void (*)(struct audio_adc_channel *))0x01E44D42u)
#define IRQ_OFF() ((void (*)(void))0x02001634u)()
#define IRQ_ON() ((void (*)(void))0x02001650u)()

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(struct audio_state) == 8, "Robot 36 capture state exceeds its reserved RAM");
_Static_assert(offsetof(struct audio_adc_channel, driver) == 12, "Stock audio channel layout");
_Static_assert(offsetof(struct audio_adc_mic, driver) == 12, "Stock microphone layout");
_Static_assert(offsetof(struct audio_adc_driver, state) == 18, "Stock audio driver layout");
_Static_assert(offsetof(struct audio_adc_output, receive) == 12, "Stock audio callback layout");
#endif

static void receive(void *context, const int16_t *samples, int bytes)
{
    struct adc_session *capture = context;
    unsigned head = capture->head;
    unsigned slots = (capture->tail - head - 1u) & (RING_POINTS - 1u);
    if (bytes <= 0 || bytes > 2 * DMA_POINTS || (bytes & 1) || (unsigned)bytes / 2u > slots) {
        capture->overrun = 1;
        return;
    }
    for (unsigned i = 0; i < (unsigned)bytes / 2u; ++i) {
        capture->ring[head] = samples[i];
        head = (head + 1u) & (RING_POINTS - 1u);
    }
    __asm__ volatile ("" ::: "memory");
    capture->head = (uint16_t)head;
}

static enum robot36_audio_error start_blocker(const struct line_input *input)
{
    if (REG8(BT_EXTENDED_MODE))
        return ROBOT36_AUDIO_BT_ON;
    if (!(GPIO_DIR(input) & (1u << input->pin)))
        return ROBOT36_AUDIO_PIN_OUTPUT;
    if (!DRIVER->platform || !DRIVER->first || !DRIVER->last)
        return ROBOT36_AUDIO_ADC_UNINITIALIZED;
    if ((REG32(ADC) & ADC_ENABLE) ||
        DRIVER->first != (const void *)DRIVER ||
        DRIVER->last != (const void *)DRIVER ||
        DRIVER->references || DRIVER->channels)
        return ROBOT36_AUDIO_ADC_BUSY;
    if (!input->mask && ((const uint8_t *)DRIVER->platform)[2])
        return ROBOT36_AUDIO_MIC_CAPLESS;
    return ROBOT36_AUDIO_OK;
}

enum robot36_audio_error robot36_audio_last_error(void)
{
    return AUDIO.last_error;
}

void robot36_audio_init(void)
{
    AUDIO.capture = NULL;
    AUDIO.input = ROBOT36_AUDIO_PA1;
    AUDIO.last_error = ROBOT36_AUDIO_OK;
}

void robot36_audio_select(unsigned input)
{
    if (!AUDIO.capture && input < ROBOT36_AUDIO_INPUTS)
        AUDIO.input = input;
}

unsigned robot36_audio_start(void)
{
    if (AUDIO.capture)
        return SAMPLE_RATE;
    const struct line_input *input = &inputs[AUDIO.input];
    AUDIO.last_error = start_blocker(input);
    if (AUDIO.last_error != ROBOT36_AUDIO_OK)
        return 0;

    struct adc_session *capture = STOCK_ALLOCATE(sizeof *capture);
    if (!capture) {
        AUDIO.last_error = ROBOT36_AUDIO_NO_MEMORY;
        return 0;
    }
    AUDIO.last_error = start_blocker(input);
    if (AUDIO.last_error != ROBOT36_AUDIO_OK) {
        STOCK_FREE(capture);
        return 0;
    }

    capture->head = capture->tail = capture->overrun = 0;
    capture->output.context = capture;
    capture->output.receive = receive;
    unsigned bit = 1u << input->pin;
    unsigned pin_registers = input->mask ? 2 : 4;
    for (unsigned i = 0; i < pin_registers; ++i)
        capture->pin[i] = REG32(input->gpio + i * 4u) & bit;
    capture->adc_config = REG32(ADC) & ADC_FORMAT;
    capture->adc_address = REG32(ADC + 4u);
    capture->adc_length = REG32(ADC + 8u);
    capture->adc_period = REG32(ADC + 12u);
    capture->driver_state = DRIVER->state;
    capture->driver_input = DRIVER->input;
    for (unsigned i = 0; i < sizeof analog_fields / sizeof analog_fields[0]; ++i)
        capture->analog[i] = REG32(ANALOG + analog_fields[i].offset);
    if (input->mask) {
        STOCK_OPEN(&capture->channel.line, input->mask);
        STOCK_RATE(&capture->channel.line, SAMPLE_RATE);
        STOCK_GAIN(&capture->channel.line, 8);
        STOCK_BUFFERS(&capture->channel.line, capture->dma, 2 * DMA_POINTS);
        STOCK_ADD(&capture->output);
        STOCK_START(&capture->channel.line);
    } else {
        /* The microphone rate sits at offset 4 in the stock mic handle.
         * Capless designs are refused above to avoid starting calibration. */
        STOCK_MIC_OPEN(&capture->channel.mic);
        STOCK_MIC_RATE(&capture->channel.mic, SAMPLE_RATE);
        STOCK_MIC_GAIN(&capture->channel.mic, 4);
        STOCK_MIC_BUFFERS(capture->dma, 2 * DMA_POINTS);
        STOCK_ADD(&capture->output);
        STOCK_MIC_START(&capture->channel.mic);
    }
    AUDIO.capture = capture;
    if ((REG32(ADC) & ADC_ENABLE) != ADC_ENABLE) {
        robot36_audio_stop();
        AUDIO.last_error = ROBOT36_AUDIO_DMA_START;
        return 0;
    }
    return SAMPLE_RATE;
}

int robot36_audio_read(int16_t *pcm, unsigned capacity)
{
    struct adc_session *capture = AUDIO.capture;
    if (!capture)
        return 0;
    if (capture->overrun) {
        IRQ_OFF();
        capture->tail = capture->head;
        capture->overrun = 0;
        IRQ_ON();
        return -1;
    }
    unsigned tail = capture->tail, head = capture->head;
    unsigned count = (head - tail) & (RING_POINTS - 1u);
    if (count > capacity)
        count = capacity;
    __asm__ volatile ("" ::: "memory");
    for (unsigned i = 0; i < count; ++i) {
        pcm[i] = capture->ring[tail];
        tail = (tail + 1u) & (RING_POINTS - 1u);
    }
    __asm__ volatile ("" ::: "memory");
    capture->tail = (uint16_t)tail;
    return (int)count;
}

void robot36_audio_stop(void)
{
    struct adc_session *capture = AUDIO.capture;
    if (!capture)
        return;
    /* The stock removal routine excludes the ISR, then unlinks this exact node.
     * Stop DMA before freeing the buffers it was writing into. */
    STOCK_REMOVE(&capture->output);
    const struct line_input *input = &inputs[AUDIO.input];
    if (input->mask)
        STOCK_CLOSE(&capture->channel.line);
    else
        STOCK_ADC_DISABLE();
    DRIVER->channels = 0;
    DRIVER->state = capture->driver_state;
    DRIVER->input = capture->driver_input;
    unsigned bit = 1u << input->pin;
    unsigned pin_registers = input->mask ? 2 : 4;
    for (unsigned i = 0; i < pin_registers; ++i) {
        unsigned address = input->gpio + i * 4u;
        REG32(address) = (REG32(address) & ~bit) | capture->pin[i];
    }
    REG32(ADC) = (REG32(ADC) & ~ADC_FORMAT) | capture->adc_config;
    REG32(ADC + 4u) = capture->adc_address;
    REG32(ADC + 8u) = capture->adc_length;
    REG32(ADC + 12u) = capture->adc_period;
    for (unsigned i = 0; i < sizeof analog_fields / sizeof analog_fields[0]; ++i) {
        unsigned address = ANALOG + analog_fields[i].offset;
        uint32_t mask = input->mask ? analog_fields[i].line_mask : analog_fields[i].mic_mask;
        if (mask)
            REG32(address) = (REG32(address) & ~mask) | (capture->analog[i] & mask);
    }
    AUDIO.capture = NULL;
    STOCK_FREE(capture);
}
