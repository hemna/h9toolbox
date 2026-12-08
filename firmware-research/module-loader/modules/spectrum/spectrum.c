#include "app_theme.h"
#include "../../menu-replacement/radio_scan.h"
#include "../../menu-replacement/radio_settings.h"
#include "../../menu-replacement/radio_system.h"

int radio_partition_read(unsigned partition, unsigned offset, void *dst, unsigned length);
int radio_partition_write(unsigned partition, unsigned offset, const void *src, unsigned length);

static int read_setting(unsigned offset, void *dst, unsigned length)
{
    return radio_partition_read(4, offset, dst, length);
}

static int write_setting(unsigned offset, const void *src, unsigned length)
{
    return radio_partition_write(4, offset, src, length);
}

const struct radio_storage radio_stock_storage = { read_setting, write_setting };

static int sweep(void *unused)
{
    (void)unused;
    int result = radio_spectrum_scan();
    return result == -1 ? radio_system_reload_settings() : result;
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    int result = radio_with_rf(api, sweep, 0);
    if (result <= RADIO_OK) return 0;

    const char *message = "COULD NOT UPDATE VFO";
    if (result == RADIO_BUSY || result == RADIO_CONFLICT) message = "RADIO BUSY";
    else if (result == RADIO_INVALID) message = "NO VALID RX FREQUENCY";
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title("SPECTRUM");
    gfx_text(UI_LEFT, 42, message, UI_CELLS, 1, UI_DANGER, UI_BG);
    ui_footer("BACK RETURN");
    gfx_wait_release();
    while (gfx_wait_key() != H9_KEY_BACK) { }
    return 0;
}
