/*
 * pico-heroes3 - the campaigns' own screens: a set of them to choose from; a campaign's map with its scenarios and the bonuses;
 * the film before and after a scenario, with a voice and the text that goes by. Drawn by present(), as a town is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "campaign.h"
#include "tip.h"

namespace h3
{
    /* screens of their own: screenDrop() before, journeyClose() after. false: lastError */
    bool journeySet( const Archives & a, int set, uint32_t won ); /* won: bits, the campaigns' numbers */
    /* both stay the caller's. The scenario that was played last is offered again if it was not won */
    bool journeyStage( const Archives & a, const Campaign & c, const Crusade & now );
    /* films: the folder of them; without the film the text goes over black. false also if there is nothing to tell. speaks: ms */
    bool journeyTell( const Archives & a, const char * films, const Campaign & c, const Telling & t, uint32_t speaks );
    /* a film by itself, in a frame's picture; the click or its end closes it. false: there is none */
    bool journeyFilm( const Archives & a, const char * films, const char * name, const char * rim );
    void journeyClose();
    void journeyMouse( int x, int y, bool click, bool held, int wheel ); /* of 800x600 */
    void journeyMove( int by );   /* the next campaign or scenario */
    void journeyGift( int by );   /* the next bonus */
    void journeyHarder( int by );
    void journeyStep( uint32_t ms );
    bool journeyTip( int x, int y, Tip & to, const Archives & a ); /* the right button's; false: nothing */
    enum JourneyDo
    {
        JOURNEY_STAY,
        JOURNEY_GOES, /* what is chosen begins; the film is over */
        JOURNEY_BACK
    };
    JourneyDo journeyNext(); /* once */
    void journeyBack();      /* Esc */
    void journeyDone();      /* Enter: as if the button were pressed */
    int journeyChosen();     /* a campaign's number, or a scenario's; -1: none */
    int journeyTaken();      /* the bonus, -1: there is none */
    int journeyLevel();      /* how hard it is, 0..4 */
    const char * journeyMusic( int row ); /* a file's name for a number in the campaigns; "": none */
}
