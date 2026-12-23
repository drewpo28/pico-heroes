/* pico-heroes2 - the date (clock.cpp). SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once
/* after the card is mounted; the folders with the saved games */
void h2clockStart( const char * dir, const char * dir2 );

#include <ctime>
tm h2clockGet();
void h2clockSet( int year, int month, int day, int hour, int minute ); /* the day no later than the month's last */
