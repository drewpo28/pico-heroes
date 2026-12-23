/*
 * pico-heroes2 - glibc's <endian.h>, which newlib does not have.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <machine/endian.h>

#define htole16( x ) ( x )
#define htole32( x ) ( x )
#define le16toh( x ) ( x )
#define le32toh( x ) ( x )
#define htobe16( x ) __builtin_bswap16( x )
#define htobe32( x ) __builtin_bswap32( x )
#define be16toh( x ) __builtin_bswap16( x )
#define be32toh( x ) __builtin_bswap32( x )
