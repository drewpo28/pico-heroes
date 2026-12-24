/*
 * pico-heroes3 - the end of a game as the original shows it: its film with the score over it, the name's window, and the
 * table of the best. Drawn by present(). SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "scene.h"

namespace h3
{
    struct Score
    {
        char player[24], land[48];
        uint16_t days, points;
        uint32_t when; /* FAT's date << 16 | time; the app's part */
    };
    struct Scores /* a file as it lies */
    {
        static constexpr int MOST = 100;
        uint32_t magic;
        int32_t count;
        char last[24]; /* the name given last */
        Score row[MOST];
        bool right() const /* is it one; if not it is to be begun with clear() */
        {
            return magic == MAGIC && count >= 0 && count <= MOST;
        }
        void clear();
        int add( const Score & s ); /* its place, from 0 */
        static constexpr uint32_t MAGIC = 0x53533348; /* H3SS */
    };

    /* the film in the folder of the archives, or in its VIDEO.VID. Without it a victory is told on black, a defeat not at all. name: offered to the
     * winner. A screen of its own: screenDrop() before. false: lastError */
    bool endingOpen( const Archives & a, const char * films, bool won, const Result & r, const char * name );
    /* highlighted: a row, -1 none; ofCampaigns: it is in the second table, which is shown first. Both stay the caller's; after a
     * change of them scoresTouch() */
    bool scoresOpen( const Archives & a, const Scores & scores, const Scores & campaigns, int highlighted, bool ofCampaigns = false );
    bool scoresCampaigns(); /* the second one is shown */
    void scoresTouch();
    void scoresClose(); /* either */
    void scoresMouse( int x, int y, bool click, bool held ); /* of 800x600 */
    void scoresKey( char c );                                /* a letter of the name, 8 the last one goes, 13, 27 */
    void scoresStep( uint32_t ms );
    enum ScoresDo
    {
        SCORES_STAY,
        SCORES_NAMED, /* of the ending: scoresName() is to be in the table */
        SCORES_BACK,
        SCORES_RESET /* of the table: he is to be asked */
    };
    ScoresDo scoresNext(); /* once */
    const char * scoresName();
}
