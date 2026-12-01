#include <assert.h>

static struct robot36_pass mailbox;
#define ROBOT36_PASS (&mailbox)
#include "robot36_pass.h"

int main(void)
{
    struct robot36_pass received;
    assert(!robot36_pass_take(&received, 0));

    mailbox = (struct robot36_pass) {
        .magic = ROBOT36_PASS_MAGIC,
        .issued_tick = UINT32_MAX - 8u,
        .rise_tick = UINT32_MAX - 99u,
        .down10 = 43755000u,
        .duration = 63,
        .interval = 2,
    };
    mailbox.correction10[0] = 1000;
    mailbox.correction10[1] = 900;
    mailbox.correction10[31] = -900;
    mailbox.correction10[32] = -1000;
    assert(robot36_pass_take(&received, 9));
    assert(!robot36_pass_take(&received, 9));
    assert(robot36_pass_frequency(&received, UINT32_MAX - 100u) == 43756000u);
    assert(robot36_pass_frequency(&received, 0) == 43755950u);
    assert(robot36_pass_frequency(&received, 100) == 43755900u);
    assert(robot36_pass_frequency(&received, 6200) == 43754050u);
    assert(robot36_pass_frequency(&received, 7000) == 43754050u);

    mailbox = received;
    assert(!robot36_pass_take(&received, 1500));
    assert(!mailbox.magic);
    mailbox = received;
    mailbox.interval = 0;
    assert(!robot36_pass_take(&received, 9));
    assert(!mailbox.magic);
    return 0;
}
