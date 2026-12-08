#include <assert.h>
#include <string.h>
#define APRS_HOST_TEST
#include "aprs_core.h"
struct aprs aprs_host;
static struct h9_request mailbox;
#undef H9_REQUEST
#define H9_REQUEST (&mailbox)
#include "aprs_core.c"

static uint8_t bundle[H9_BUNDLE_HEADER + 255 * H9_BUNDLE_ENTRY];
static void read_bundle(void *out, uint32_t address, uint32_t size)
{
    assert(address + size <= sizeof bundle);
    memcpy(out, bundle + address, size);
}

int main(void)
{
    struct h9_api api = { .read = read_bundle };
    bundle[10] = 255;
    memcpy(bundle + H9_BUNDLE_HEADER + 254 * H9_BUNDLE_ENTRY, "TRACKER", 8);
    assert(aprs_go(&api, "TRACKER") && !strcmp(mailbox.name, "TRACKER"));
    assert(mailbox.magic == H9_REQUEST_MAGIC && A->switching);
    assert(!aprs_go(&api, "MISSING"));
    bundle[11] = 1;
    assert(!aprs_go(&api, "TRACKER"));
    return 0;
}
