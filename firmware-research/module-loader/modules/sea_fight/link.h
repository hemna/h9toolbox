#ifndef H9_GAME_LINK_H
#define H9_GAME_LINK_H
#include <stdint.h>
#include "../aprs/aprs_tx.h"

enum { RG_HOST = 1, RG_JOIN = 2, RG_DATA_MAX = 22, RG_KISS_BODY = 74 };
enum { RG_SENT, RG_THROTTLED, RG_NO_ROUTE };

struct rg_packet {
    uint8_t source[7], sequence, kind, length, data[RG_DATA_MAX];
    uint16_t session;
};

struct rg_link {
    uint8_t frame[RG_KISS_BODY], sender[7], partner[7];
    char callsign[10];
    uint32_t frequency, last_tx;
    uint16_t session;
    uint8_t used, drop, active, bound, sent;
    uint8_t room, game, role;
    uint8_t home_side, home_route, home_speaker, rx_side, tx_side, tx_setting;
};

int rg_open(struct rg_link *link, unsigned game, unsigned (*key)(void));
void rg_close(struct rg_link *link);
void rg_bind(struct rg_link *link, const struct rg_packet *packet);
int rg_poll(struct rg_link *link, struct rg_packet *packet);
int rg_feed(struct rg_link *link, struct rg_packet *packet, uint8_t byte);
int rg_send(struct rg_link *link, unsigned kind, unsigned seq, const uint8_t *data, unsigned length);

#endif
