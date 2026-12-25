/*
 * pico-heroes3 - the original's campaigns: what an .H3C file says of its scenarios, how far the person has come in one, and
 * the heroes who go on from a scenario to the next. The rules follow VCMI's (GPL-2.0-or-later).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "save.h"
#include "world.h"

namespace h3
{
    struct Archives;
    constexpr int STAGES = 12, GIFTS = 3;
    constexpr uint8_t NO_STAGE = 255;
    enum BoonIs : uint8_t /* the format's numbers, but for the last ones */
    {
        GIFT_SPELL,
        GIFT_CREATURE,
        GIFT_BUILDING,
        GIFT_ART,
        GIFT_SCROLL,
        GIFT_PRIMARY,
        GIFT_ABILITY,
        GIFT_GOODS,
        GIFT_HEROES, /* those of another scenario; the person plays for a colour of the map */
        GIFT_HERO,   /* and here with a hero more */
        NO_GIFT = 255
    };
    constexpr uint8_t GOODS_COMMON = 253, GOODS_RARE = 254;           /* wood and ore; the other four */
    constexpr uint16_t GIFT_STRONGEST = 0xFFFD, GIFT_NOBODY = 0xFFFE; /* instead of a hero's number */
    struct Boon /* one of what may be chosen before a scenario */
    {
        uint8_t is;
        uint8_t what;  /* a spell, a building by the maps' numbers, a skill, a resource; a scenario */
        uint8_t level; /* of a skill */
        uint8_t player; /* of the last two */
        uint8_t primary[4];
        uint16_t hero; /* whom it is for; or who comes, above 155: anybody */
        uint16_t who;  /* a creature, an artifact */
        int32_t many;
    };
    enum Keeps : uint8_t /* bits: what a hero has still in the next scenario */
    {
        KEEPS_EXPERIENCE = 1,
        KEEPS_PRIMARY = 2,
        KEEPS_ABILITIES = 4,
        KEEPS_SPELLS = 8,
        KEEPS_ARTS = 16 /* all of them, not only those in March::arts */
    };
    enum MarchOdd : uint8_t /* bits: what holds for a campaign only */
    {
        YOG_ALONE = 1, /* he does without magic */
        YOG_ARMED = 2, /* the alliance's angels are with him */
        GEM_WITCH = 4  /* she is no druid there */
    };
    struct March /* what is another in a campaign's scenario; saved as it lies */
    {
        uint8_t player, from; /* from: the scenario whose heroes come by their strength; NO_STAGE */
        uint8_t keeps, odd;
        uint8_t creatures[19], arts[18]; /* bits: they stay with the heroes */
        uint8_t awaited[20];             /* bits: heroes that this scenario or a later one wants */
        Boon gift;
    };
    struct Crusade /* how far it has come; saved as it lies, all 0: there is none */
    {
        char file[12]; /* the campaign's, without its ending */
        uint8_t now, wins, difficulty, spare;
        uint8_t won[STAGES];  /* in their order */
        uint8_t gift[STAGES]; /* 1 + the chosen one */
        struct
        {
            uint16_t days, points;
        } of[STAGES]; /* of each scenario won */
        char player[24];
        March march; /* of the scenario now */
        bool has( const int stage ) const
        {
            for ( int i = 0; i < wins; ++i )
                if ( won[i] == stage )
                    return true;
            return false;
        }
    };

    /* ---- the files ---- */
    constexpr int CAMPAIGNS = 20, CAMPAIGN_SETS = 3; /* the first game's, Armageddon's Blade's, The Shadow of Death's */
    void campaignsOpen( const char * dir ); /* the second set has an archive of its own, H3ab_bmp.lod; without it that set is not there */
    void campaignsClose();
    const Lod & campaignPictures( const Archives & a, int number ); /* where the picture of campaignPlace() is */
    struct Telling /* before a scenario or after it */
    {
        uint32_t text; /* in Campaign::text, 0: nothing */
        uint8_t film, music;
        char voice[12];
    };
    struct Stage /* a scenario */
    {
        uint32_t at, size; /* of its map in the file; size 0: there is none, its region is only drawn */
        uint16_t after;    /* bits: those that are to be won first */
        uint8_t colour, level, player, gifts;
        uint8_t keeps, creatures[19], arts[18];
        Boon gift[GIFTS];
        Telling before, then;
        uint32_t region, about; /* texts: of the region, of the map */
        MapHead head;
        uint8_t awaits[20];     /* bits: heroes */
    };
    struct Campaign
    {
        int number = 0, stages = 0;
        char name[64] = "";
        uint8_t land = 0, music = 0; /* land: its map's number */
        bool levels = false;         /* the person says how hard it is */
        uint32_t about = 0;
        Stage stage[STAGES];
        char * text = nullptr;

        bool load( const Archives & a, int number ); /* false: lastError */
        bool write( const Archives & a, int which, SavePut put ) const; /* a scenario's map as a file */
        void drop();
        bool open( const Crusade & c, int which ) const; /* it may be played now */
        bool over( const Crusade & c ) const;            /* all of them are won */
        void march( Crusade & c, int which, int gift ) const; /* c is on the way to it */
        void awaited( const Crusade & c, uint8_t to[20] ) const; /* the heroes that what is not won yet wants */
        const char * at( const uint32_t t ) const { return text && t ? text + t : ""; }
    };
    struct CampaignPlace /* on the screen of its set */
    {
        const char *file, *picture;
        uint8_t set;
        int16_t x, y;
        uint8_t needs; /* bits: those of its set to be won before */
    };
    CampaignPlace campaignPlace( int number );
    int campaignFirst( int set ); /* the number of its first one; of CAMPAIGN_SETS: CAMPAIGNS */
    int campaignNumber( const char * file ); /* -1 */
    bool campaignThere( const Archives & a, int number );
    /* who plays whom in the scenario of c.march, for worldSetup(); its person is c.march.player. map: the file written; false: lastError */
    bool campaignSetup( const Crusade & c, const char * map, Setup & to );
    void campaignTitle( const Archives & a, int number, char * to, uint32_t size ); /* its name, without reading it all */
    void campaignAbout( const Archives & a, const char * map, char * to, uint32_t size ); /* what a scenario says of itself; map: as Stage::head has its file */
    const char * campaignFilm( int film, const char *& then ); /* then: goes round after it; nullptr */
    struct CampaignRegion
    {
        int16_t x, y;
        char picture[16];
    };
    CampaignRegion campaignRegion( int land, int which, int what, int colour ); /* what: 0 may be chosen, 1 is, 2 won */
    /* a bonus: its picture is a frame of a .def, or a .pcx, frame -1; and what the right button says */
    struct BoonLook
    {
        char picture[16];
        int frame;
        char text[120];
    };
    void boonLook( const Archives & a, const Campaign & c, int which, int gift, BoonLook & to );

    /* ---- the world's part: march.inc ---- */
    void worldMarch( bool on ); /* the next worldStart() is of the scenario worldCrusade() has in march; after worldSetup() */
    bool worldMarches();        /* the game now being played is one */
    Crusade & worldCrusade();
    void worldCrusadeClear();   /* and nobody goes on from it */
    void worldVeterans( int stage, const uint8_t awaited[20] ); /* it is won: the person's heroes are kept for the others */
    int worldVeteransOf( int stage ); /* how many; NO_STAGE: those that are awaited by name */
    bool saveCrusade( const uint8_t * save, uint32_t n ); /* out of a saved game; false: it is of no campaign, nothing is changed */
    bool crusadeWrite( SavePut put );                     /* the same in a file of its own */
    bool crusadeRead( const uint8_t * file, uint32_t n );
    bool worldNoMagic( const Hero & h ); /* he wants no book */
}
