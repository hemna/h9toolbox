#ifndef H9_WAYPOINT_STORE_H
#define H9_WAYPOINT_STORE_H

#include "toolbox_settings_pair.h"

enum { WP_SECTOR_A = 0x3F2000, WP_SECTOR_B = 0x3F3000, WP_MAX = 254, WP_NAME = 8 };
struct waypoint { char name[WP_NAME]; int32_t lat, lon; };
struct waypoint_db {
    const struct tsp_io *io;
    uint32_t generation;
    unsigned count;
    int active;
};

enum waypoint_status { WP_OK, WP_LOCKED, WP_IO, WP_INVALID, WP_FULL };
enum waypoint_operation { WP_APPEND, WP_REPLACE, WP_DELETE, WP_CLEAR };

/* A locked bank pair can still expose its newest valid snapshot for reading. */
enum waypoint_status waypoint_open(struct waypoint_db *, const struct tsp_io *);
int waypoint_get(const struct waypoint_db *, unsigned index, struct waypoint *);
enum waypoint_status waypoint_write(struct waypoint_db *, enum waypoint_operation,
                                    unsigned index, const struct waypoint *);

#endif
