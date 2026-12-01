/* TRACKER core, linked into every tracker module: state, NMEA, navigation
 * math, track recording, keys, text. Track editing and point queries are in
 * trk_track.c, linked only where used. */
#include "trk.h"
#include "fix_store.h"
#include "../satpass/orbit.h"

#define RING ((volatile uint8_t *)0x16634)
#define RING_WRITE (*(volatile uint16_t *)0x16E34)
#define RING_READ (*(volatile uint16_t *)0x16E36)
#define RING_MASK 2047u

const uint16_t STEP_M[11] = { 10, 25, 50, 100, 200, 300, 400, 500, 1000, 2500, 5000 };

/* ---- text ------------------------------------------------------------------ */

char *put(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }

char *num(char *d, uint32_t v, unsigned width)
{
    char t[10];
    unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 10);
    while (n < width) t[n++] = '0';
    while (n) *d++ = t[--n];
    *d = 0;
    return d;
}

char *fixed(char *d, int32_t v, unsigned frac)
{
    uint32_t m = (uint32_t)(v < 0 ? -v : v), scale = 1;
    for (unsigned i = 0; i < frac; i++) scale *= 10;
    if (v < 0) *d++ = '-';
    d = num(d, m / scale, 1);
    if (frac) { *d++ = '.'; d = num(d, m % scale, frac); }
    return d;
}

char *km_text(char *d, uint32_t m)
{
    if (m < 10000) return fixed(d, (int32_t)m, 3);
    if (m < 100000) return fixed(d, (int32_t)(m / 10), 2);
    if (m < 1000000) return fixed(d, (int32_t)(m / 100), 1);
    return num(d, m / 1000, 1);
}

char *dist_label(char *d, uint32_t m)
{
    if (m < 1000) { d = num(d, m, 1); return put(d, "M"); }
    d = num(d, m / 1000, 1);
    if (m % 1000) { *d++ = '.'; d = num(d, m % 1000 / 100, 1); }
    return put(d, "KM");
}

/* Project the target unit vector onto the observer's east, north and up axes.
 * atan2(horizontal, up) is the central angle, including across the date line. */
static int32_t mul_q30(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 30); }

uint32_t nav_range(int32_t lat1, int32_t lon1, int32_t lat2, int32_t lon2, unsigned *bearing)
{
    int32_t dlon = lon2 - lon1;
    if (lat1 == lat2 && (!dlon || dlon == 360000000 || dlon == -360000000 ||
                        lat1 == 90000000 || lat1 == -90000000)) {
        if (bearing) *bearing = 0;
        return 0;
    }
    int32_t s1, c1, s2, c2, sd, cd, horizontal;
    orbit_sincos(fix_bam(lat1), &s1, &c1);
    orbit_sincos(fix_bam(lat2), &s2, &c2);
    orbit_sincos(fix_bam(dlon), &sd, &cd);
    int32_t along = mul_q30(c2, cd);
    int32_t east = mul_q30(c2, sd);
    int32_t north = mul_q30(c1, s2) - mul_q30(s1, along);
    int32_t up = mul_q30(s1, s2) + mul_q30(c1, along);
    uint32_t az = orbit_atan2(east, north, &horizontal);
    if (bearing) *bearing = orbit_deg(az);
    uint32_t arc = orbit_atan2(horizontal, up, 0);
    if (arc > 0x80000000u) arc = 0u - arc;
    return (uint32_t)(((uint64_t)arc * 40030174u + 0x80000000u) >> 32);
}

/* ---- track ------------------------------------------------------------------ */

void trk_drop_oldest(struct trk *s)
{
    if (s->count > 1) s->base_dist += nav_range(s->p_lat[0], s->p_lon[0], s->p_lat[1], s->p_lon[1], 0);
    for (unsigned i = 1; i < s->count; i++) {
        s->p_lat[i - 1] = s->p_lat[i];
        s->p_lon[i - 1] = s->p_lon[i];
        s->p_t[i - 1] = s->p_t[i];
    }
    s->count--;
    s->dropped++;
}

/* UTC second of day from the last RMC / GGA time, -1 unknown */
int32_t trk_utc_now(const struct trk *s)
{
    if (!s->utc[0]) return -1;
    return (int32_t)(((s->utc[0] - '0') * 10 + (s->utc[1] - '0')) * 3600 +
                     ((s->utc[2] - '0') * 10 + (s->utc[3] - '0')) * 60 + (s->utc[4] - '0') * 10 + (s->utc[5] - '0'));
}

void trk_track_add(struct trk *s)
{
    /* Keep whole seconds across wraps of the 100 Hz radio clock. */
    uint32_t advance = (TICK - s->time_tick) / 100u;
    s->time_tick += advance * 100u;
    s->elapsed += advance;
    uint32_t sec = s->elapsed;
    if (s->start_utc < 0 && s->utc[0]) s->start_utc = (trk_utc_now(s) - (int32_t)(sec % 86400u) + 86400) % 86400;
    if (!s->has_start) { s->slat = s->lat; s->slon = s->lon; s->has_start = 1; }
    if (s->count) {
        unsigned n = s->count - 1u, dist_mode = s->step_mode != STEP_TIME;
        if (sec - s->p_t[n] < (unsigned)(dist_mode ? DIST_GAP : s->step_time)) return;
        if (dist_mode && nav_range(s->p_lat[n], s->p_lon[n], s->lat, s->lon, 0) < STEP_M[s->step]) return;
    } else {
        s->base_dist = nav_range(s->slat, s->slon, s->lat, s->lon, 0);
    }
    while (s->count >= s->cap) trk_drop_oldest(s);
    s->p_lat[s->count] = s->lat;
    s->p_lon[s->count] = s->lon;
    s->p_t[s->count] = sec;
    s->count++;
}

void trk_start(void)
{
    struct trk *s = TRK;
    s->count = 0;
    s->dropped = 0;
    s->base_dist = 0;
    s->has_start = 0;
    s->show = 0;
    s->cur = 0;
    s->time_tick = TICK;
    s->elapsed = 0;
    s->start_utc = trk_utc_now(s);
    s->rec = REC_ON;
    if (trk_live()) trk_track_add(s);
}

/* ---- NMEA (gps.c-derived: RMC and GGA) ---------------------------------------- */

static unsigned dig(char c) { return c >= '0' && c <= '9' ? (unsigned)(c - '0') : 0; }

static int32_t val(const char *s, unsigned frac)
{
    int neg = *s == '-';
    uint32_t v = 0;
    if (neg) s++;
    while (*s >= '0' && *s <= '9') v = v * 10 + dig(*s++);
    if (*s == '.') s++;
    for (unsigned k = 0; k < frac; k++) v = v * 10 + (*s >= '0' && *s <= '9' ? dig(*s++) : 0);
    return neg ? -(int32_t)v : (int32_t)v;
}

/* ddmm.mmmm / dddmm.mmmm + hemisphere -> signed microdegrees; 0 = unusable */
static int coord(const char *f, unsigned deg_digits, char hemi, int32_t *out)
{
    uint32_t deg = 0;
    unsigned i;
    for (i = 0; i < deg_digits + 2; ++i) {
        if (f[i] < '0' || f[i] > '9') return 0;
        if (i < deg_digits) deg = deg * 10 + dig(f[i]);
    }
    if (f[i] != '.' || f[i + 1] < '0' || f[i + 1] > '9') return 0;
    uint32_t minutes = (uint32_t)val(f + deg_digits, 4);
    unsigned max_deg = deg_digits == 2 ? 90 : 180;
    if (deg > max_deg || minutes >= 600000 || (deg == max_deg && minutes)) return 0;
    uint32_t micro = deg * 1000000u + minutes * 5u / 3u;
    if (hemi == (deg_digits == 2 ? 'S' : 'W')) *out = -(int32_t)micro;
    else if (hemi == (deg_digits == 2 ? 'N' : 'E')) *out = (int32_t)micro;
    else return 0;
    return 1;
}

static void got_fix(struct trk *s, int32_t lat, int32_t lon)
{
    s->lat = lat;
    s->lon = lon;
    s->fix_tick = TICK;
    s->have_fix = 1;
    s->fresh = 1;
}

static void sentence(struct trk *s)
{
    char *p = s->nmea, *f[16];
    unsigned n = 0;
    int32_t la, lo;
    if (s->nmea_len < 6 || p[0] != '$') return;
    for (unsigned i = 0; i < s->nmea_len && n < 16; i++) {
        if (p[i] == '*') { p[i] = 0; break; }
        if (p[i] == ',') { p[i] = 0; f[n++] = p + i + 1; }
    }
    int rmc = p[3] == 'R' && p[4] == 'M' && p[5] == 'C' && n >= 8;
    int gga = p[3] == 'G' && p[4] == 'G' && p[5] == 'A' && n >= 9;
    if (rmc || gga) {
        unsigned k = 0;
        while (k < 6 && f[0][k] >= '0' && f[0][k] <= '9') k++;
        if (k == 6)
            for (k = 0; k < 6; k++) s->utc[k] = f[0][k];
    }
    if (rmc) {
        if (f[1][0] != 'A') return;
        if (!coord(f[2], 2, f[3][0], &la) || !coord(f[4], 3, f[5][0], &lo)) return;
        s->spd10 = (unsigned)val(f[6], 1);
        s->course = (unsigned)val(f[7], 0) % 360;
        got_fix(s, la, lo);
    } else if (gga) {
        s->sats = (unsigned)val(f[6], 0);
        if (!val(f[5], 0)) return;
        s->alt10 = val(f[8], 1);
        if (coord(f[1], 2, f[2][0], &la) && coord(f[3], 3, f[4][0], &lo)) got_fix(s, la, lo);
    }
}

static void nmea_byte(struct trk *s, char c)
{
    if (c == '$') s->nmea_len = 0;
    if (c == '\r' || c == '\n') {
        if (s->nmea_len) { s->nmea[s->nmea_len] = 0; sentence(s); }
        s->nmea_len = 0;
        return;
    }
    if (s->nmea_len < NMEA - 1) s->nmea[s->nmea_len++] = c;
}

/* Drain the modem ring in stock's place: C0 <cmd> <payload> C0, DB DC = C0, DB DD = DB. */
static void poll_ring(struct trk *s)
{
    unsigned write = RING_WRITE & RING_MASK, read = RING_READ & RING_MASK;
    while (read != write) {
        uint8_t b = RING[read];
        read = (read + 1) & RING_MASK;
        if (b == 0xC0) { s->frame_len = 0; s->escape = 0; continue; }
        if (s->escape) { b = b == 0xDC ? 0xC0 : b == 0xDD ? 0xDB : b; s->escape = 0; }
        else if (b == 0xDB) { s->escape = 1; continue; }
        if (!s->frame_len) { s->cmd = b; s->frame_len = 1; }
        else if (s->cmd == 0x10) nmea_byte(s, (char)b);
    }
    RING_READ = (uint16_t)read;
}

/* ---- module plumbing -------------------------------------------------------------- */

struct trk *trk_open(void)
{
    struct trk *s = TRK;
    if (s->magic != TRK_MAGIC) {   /* only TRACKER sets the state up (tracker.c) */
        trk_run("TRACKER");
        return 0;
    }
    s->key = s->key_seen = h9_key();
    s->view_w = VIEW_W;
    return s;
}

void trk_service(void)
{
    struct trk *s = TRK;
    poll_ring(s);
    if (s->fresh) {
        s->fresh = 0;
        if (s->rec == REC_ON) trk_track_add(s);
    }
}

int trk_live(void)
{
    struct trk *s = TRK;
    return s->have_fix && TICK - s->fix_tick < FIX_TIMEOUT;
}

int trk_heading_ok(void)
{
    struct trk *s = TRK;
    return trk_live() && (!s->hdg_filter || s->spd10 >= 11);   /* 1.1 knots, about 2 km/h */
}

/* A key once two readings agree (the keypad ADC has no debounce). */
unsigned trk_key(void)
{
    struct trk *s = TRK;
    unsigned k = h9_key();
    if (k != s->key) { s->key = k; return 0; }
    if (k == s->key_seen) return 0;
    s->key_seen = k;
    return k;
}

/* Toolbox names are NUL-padded in the bundle. */
void trk_run(const char *name)
{
    volatile struct h9_request *rq = H9_REQUEST;
    unsigned i = 0;
    for (; i < H9_NAME_BYTES && name[i]; i++) rq->name[i] = name[i];
    for (; i < H9_NAME_BYTES; i++) rq->name[i] = 0;
    rq->magic = H9_REQUEST_MAGIC;
}
