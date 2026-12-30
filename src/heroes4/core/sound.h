/*
 * pico-heroes - the sounds of Heroes IV and its music.
 *
 * The one core asks for sounds and brings them from the card, the other mixes them: soundMix() and what it calls touch nothing but
 * the memory. The names are those of the archives without "sound." and the ending. Before soundOpen(), and for names that are not
 * there, everything here does nothing, so that the game's own parts may ask at any time.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

namespace h4
{
    class Store;

    constexpr int SOUND_RATE = 22050, SOUND_BLOCK = 64; /* frames of one go */

    bool soundOpen( const Store & s ); /* it takes about 410 KB for good; false: silence */
    void soundLevel( int effects, int music ); /* 0, silence, to 10 */
    uint32_t soundName( const char * name );   /* its hash */
    bool soundThere( uint32_t name );
    /* what is not in the memory is read at once. The number is for soundStop(); 0: none */
    uint32_t sound( const char * name, int percent = 100, bool round = false );
    uint32_t soundOf( const char * whose, const char * does, bool round = false ); /* "crusader", "walk" */
    void soundSpell( const char * word ); /* one without a sound has that of a curse */
    void soundPick(); /* one of six: something is taken */
    void soundStop( uint32_t number );
    void soundQuiet(); /* all but the music */
    void soundLend( bool away ); /* its 256 KB for something big, and back: until then there are no sounds; the music goes on */

    /* what lies around the army, in loops: those not named here end */
    struct Around
    {
        uint32_t name;
        int percent;
    };
    constexpr int MOST_AROUND = 5;
    void soundAround( const Around * list, int n );

    /* the one that plays goes on, another one fades first; nullptr: silence */
    void musicPlay( const char * name );
    void musicTune( const char * name ); /* of a window: once and as loud as a sound; then the music goes on */
    void musicEnds();                     /* the music goes on now */
    void musicHold( bool is );             /* what plays stands still */
    void musicGround( int ground );
    void musicBattle( uint32_t chance );

    /* a film's sound, as loud as the music, which stands still meanwhile */
    void soundFilm( bool begins );
    uint32_t soundFilmLeft(); /* frames that are still to be heard */
    void soundFilmPut( const int16_t * frames, int n ); /* left and right by turns; what there is no room for is lost */

    void soundFeed(); /* the first core, often: brings the music */
    void soundMix( int16_t * frames ); /* the second core: SOUND_BLOCK frames, left and right by turns */

    struct SoundCount
    {
        uint32_t asked, loads, missing, loadWorst, dry; /* loadWorst: us; dry: times the music came too late */
        int now;     /* channels at work */
        bool song;   /* some music plays */
        uint32_t lacks; /* the hash of the last one that was missing */
        char lack[48];
    };
    SoundCount soundCount();
}
