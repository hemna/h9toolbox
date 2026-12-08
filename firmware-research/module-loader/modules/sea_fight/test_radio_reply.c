#include <assert.h>
#define H9_ARCADE_RADIO
#define TICK 1000u
#include "sf_radio.c"

struct sf sf_state;
static int tx_result;
static unsigned submissions;

int rg_poll(struct rg_link *l, struct rg_packet *p) { (void)l; (void)p; return 0; }
void rg_bind(struct rg_link *l, const struct rg_packet *p) { (void)p; l->bound = 1; }
int rg_send(struct rg_link *l, unsigned kind, unsigned seq, const uint8_t *data, unsigned n)
{
    (void)l;
    assert(kind == 'R' && seq == reply_sequence && n == 3);
    assert(data[0] == 1 && data[1] == 2);
    if (tx_result == RG_SENT) ++submissions;
    return tx_result;
}
void sf_cell(int base, int x, int y, uint8_t cell, int cursor)
{ (void)base; (void)x; (void)y; (void)cell; (void)cursor; }
void sf_board(void) {}
void sf_status(const char *msg, uint16_t color) { (void)msg; (void)color; }

int main(void)
{
    struct rg_packet shot = { .kind = 'F', .length = 2, .data = { 1, 2 } };
    SF->myhp = SF->enhp = 20;
    take_fire(&shot);
    tx_result = RG_THROTTLED;
    radio_tick();
    assert(queued_reply && !SF->turn);
    tx_result = RG_NO_ROUTE;
    radio_tick();
    assert(!queued_reply && !SF->turn && !submissions);
    take_fire(&shot);
    tx_result = RG_SENT;
    radio_tick();
    assert(submissions == 1 && SF->turn && sequence == 1);
    SF->turn = 0; /* defender has since taken a shot */
    take_fire(&shot);
    radio_tick();
    assert(submissions == 2 && !SF->turn && sequence == 1);

    shot.sequence = 1;
    AT(SF->my, 1, 2) = C_SHIP;
    take_fire(&shot);
    radio_tick();
    take_fire(&shot);
    radio_tick();
    assert(!SF->turn && SF->myhp == 19 && sequence == 2);
    return 0;
}
