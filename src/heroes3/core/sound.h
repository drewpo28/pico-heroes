/*
 * pico-heroes - the original's sounds (Heroes3.snd) and music (the folder of its MP3 files).
 *
 * The one core asks for sounds and brings the data from the card, the other mixes them: soundMix() and
 * what it calls touch nothing but the memory. The names are the archive's own, without an ending.
 * Before soundOpen(), and for names that are not there, everything here does nothing.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "h3.h"

namespace h3
{
    struct Pipe;
    class Mp3;

    constexpr int SOUND_RATE = 22050, SOUND_BLOCK = 64; /* frames of one go */
    constexpr int SOUND_LEVELS = 9;                     /* the original's sliders: 0 is silence */
    constexpr uint32_t SOUND_MEMORY = ( 320 + 64 + 32 ) * 1024; /* about what soundOpen() takes for good */

    bool soundOpen( const char * data, const char * music ); /* the two folders; false: no sounds, the music may be there */
    bool soundThere( const char * name );
    void soundLevel( int sounds, int music ); /* 0 to SOUND_LEVELS */

    /* all of these return at once but for reading what is not in the memory. The number is for soundStop(), 0: none */
    uint32_t soundPlay( const char * name, int percent = 100 );
    uint32_t soundLoop( const char * name, int percent = 100 );
    uint32_t soundAny( const char * name, int first, int count ); /* one of a row: PICKUP01, PICKUP02... */
    void soundStop( uint32_t number );
    bool soundPlays( uint32_t number );
    void soundStopAll(); /* but not the music */
    /* a long one, a voice: it has memory of its own till soundSilent(). How long it is in ms, 0: there is none */
    uint32_t soundSpeak( const char * name );
    void soundSilent();

    /* what lies around the hero, in loops: those not named here end. No names: silence */
    struct Around
    {
        const char * name;
        int percent;
    };
    constexpr int MOST_AROUND = 4;
    void soundAround( const Around * list, int count );

    /* the file's name without an ending. The one that plays goes on; another one first fades */
    void musicPlay( const char * name, bool round = true, bool resumes = false ); /* resumes: where it was left */
    void musicStop();
    const char * musicNow(); /* "" when none plays or waits */

    void soundFeed(); /* the first core, often: brings the music from the card. Also in alive() and reading */
    /* for the images of the other games, which have a mixer of their own: the player's memory, and what feeds their music instead */
    Mp3 & soundMp3();
    void soundFeeder( void ( *feed )() );
    void soundFilm( Pipe * p ); /* a film's own sound, 16 bits, stereo; nullptr: ends */

    void soundMix( int16_t * frames ); /* the second core: SOUND_BLOCK frames, left and right by turns */

    struct SoundStats
    {
        uint32_t loads, loadBytes, loadWorst, dry; /* loadWorst: us; dry: times the music came too late */
        int channels;                   /* at work now */
    };
    SoundStats soundStats();
}
