/* newlib has no directories on bare metal; these are the types <dirent.h>
 * wants. opendir() and the rest are the port's to write, over FatFs. */
#pragma once

#include <sys/types.h>

typedef struct h2_dir DIR;

#define DT_UNKNOWN 0
#define DT_DIR 4
#define DT_REG 8

struct dirent {
    ino_t d_ino;
    unsigned char d_type;
    char d_name[256];
};
