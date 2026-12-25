/*
 * pico-heroes2 - host bench: a map, N days of computer players, 6 towns, 6 battles.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "castle.h"
#include "heroes.h"
#undef private
#include "army.h"
#include "battle.h"
#include "component_base.h"
#include "game.h"
#include "game_delays.h"
#include "game_init.h"
#include "game_mode.h"
#include "kingdom.h"
#include "maps_fileinfo.h"
#include "monster.h"
#include "players.h"
#include "rand.h"
#include "screen.h"
#include "settings.h"
#include "world.h"
#include "h2mem.h"

static int dayLimit = 7;
bool h2newDay( int day ) {
    char n[32];
    if ( day > 1 && ( day - 1 ) % 7 == 0 ) { snprintf( n, sizeof n, "day%d", day ); h2phase( n ); }
    return day > dayLimit;
}

int main( int argc, char ** argv ) {
    const std::string map = argv[1]; dayLimit = argc > 2 ? atoi( argv[2] ) : 7;
    try {
        auto hw = Game::createHardwareComponent(); Game::initLogging(); Game::initDataDir(); Game::initConfigDir( argv[0] );
        auto core = Game::createCoreComponent(); auto disp = Game::createDisplayComponent(); auto data = Game::createDataComponent(); auto audio = Game::createAudioComponent( data.get() );
        fheroes2::Display::instance().setResolution( { 640, 480, 640, 480 } );
        Game::initPalette(); Game::initTranslations(); Game::initEventHandler(); Game::initAnimation(); Game::initHotKeys();
        Settings & conf = Settings::Get();
        h2phase( "loadmap" );
        Maps::FileInfo fi;
        if ( !fi.readMP2Map( map, false ) ) { puts( "bad map" ); return 1; }
        conf.setCurrentMapInfo( fi ); conf.SetGameType( Game::TYPE_STANDARD );
        conf.GetPlayers().SetStartGame(); Players::HumanColors();
        if ( !world.LoadMapMP2( fi.filename, fi.version == GameVersion::SUCCESSION_WARS ) ) { puts( "load failed" ); return 1; }
        printf( "map %s %dx%d players %zu\n", map.c_str(), world.w(), world.h(), conf.GetPlayers().size() );
        std::vector<PlayerColor> cols;
        for ( Player * p : conf.GetPlayers().getVector() ) { cols.push_back( p->GetColor() ); if ( p->isControlHuman() ) p->setAIAutoControlMode( true ); }
        fheroes2::cursor().enableSoftwareEmulation( true ); conf.SetAIMoveSpeed( 5 ); Game::UpdateGameSpeed();
        h2phase( "days" );
        Game::StartGame();
        printf( "stopped at day %u\n", world.CountDay() );
        h2phase( "towns" );
        PlayerColor me = PlayerColor::NONE;
        for ( PlayerColor c : cols ) if ( world.GetKingdom( c ).isPlay() && !world.GetKingdom( c ).GetCastles().empty() ) { me = c; break; }
        conf.SetCurrentColor( me ); Players::Get( me )->SetControl( CONTROL_HUMAN );
        h2keyMode = 1;
        Castle * cs = world.GetKingdom( me ).GetCastles().front();
        const int races[] = { Race::KNGT, Race::BARB, Race::SORC, Race::WRLK, Race::WZRD, Race::NECR };
        const uint32_t base = 0xFFFFFFFF & ~( BUILD_TENT | BUILD_SHRINE | DWELLING_UPGRADE2 | DWELLING_UPGRADE3 | DWELLING_UPGRADE4 | DWELLING_UPGRADE5 | DWELLING_UPGRADE6 | DWELLING_UPGRADE7 );
        const uint32_t valid[] = { base | DWELLING_UPGRADE2 | DWELLING_UPGRADE3 | DWELLING_UPGRADE4 | DWELLING_UPGRADE5 | DWELLING_UPGRADE6, base | DWELLING_UPGRADE2 | DWELLING_UPGRADE4 | DWELLING_UPGRADE5,
                                   base | DWELLING_UPGRADE2 | DWELLING_UPGRADE3 | DWELLING_UPGRADE4, base | DWELLING_UPGRADE4 | DWELLING_UPGRADE6 | DWELLING_UPGRADE7,
                                   base | DWELLING_UPGRADE3 | DWELLING_UPGRADE5 | DWELLING_UPGRADE6, ( base & ~BUILD_TAVERN ) | BUILD_SHRINE | DWELLING_UPGRADE2 | DWELLING_UPGRADE3 | DWELLING_UPGRADE4 | DWELLING_UPGRADE5 };
        for ( int i = 0; i < 6; ++i ) {
            cs->_race = races[i]; cs->_constructedBuildings = valid[i]; cs->_mageGuild.initialize( races[i], true );
            for ( auto & d : cs->_dwelling ) d = 10;
            char n[32]; snprintf( n, sizeof n, "town%d", i );
            h2phase( n );
            Game::OpenCastleDialog( *cs ); h2shot( n );
            bool con = true, mg = false; cs->OpenDialog( con, mg, false, true );
            con = false; mg = true; cs->OpenDialog( con, mg, false, true );
            snprintf( n, sizeof n, "town%d_mg", i ); h2shot( n );
            cs->_openWell(); snprintf( n, sizeof n, "town%d_well", i ); h2shot( n );
        }
        h2phase( "battle" );
        h2keyMode = 0;
        PlayerColor other = PlayerColor::NONE;
        for ( PlayerColor c : cols ) if ( c != me ) { other = c; if ( world.GetKingdom( c ).isPlay() ) break; }
        Heroes * h[2] = {};
        for ( int k = 0; k < 2; ++k ) {
            auto & hs = world.GetKingdom( k ? other : me ).GetHeroes();
            if ( !hs.empty() ) h[k] = hs.front();
            else for ( int id = 1; id < 60 && !h[k]; ++id ) { Heroes * q = world.GetHeroes( id ); if ( q && q->GetColor() == PlayerColor::NONE && q->Recruit( k ? other : me, { 2 + k, 2 } ) ) h[k] = q; }
            if ( !h[k] ) { puts( "no hero" ); return 1; }
        }
        Players::Get( me )->setAIAutoControlMode( true );
        const int sets[][5] = { { Monster::GREEN_DRAGON, Monster::RED_DRAGON, Monster::BLACK_DRAGON, Monster::BONE_DRAGON, Monster::HYDRA },
                                { Monster::PHOENIX, Monster::TITAN, Monster::GIANT, Monster::ROC, Monster::CYCLOPS },
                                { Monster::CRUSADER, Monster::PALADIN, Monster::CHAMPION, Monster::CAVALRY, Monster::UNICORN },
                                { Monster::GENIE, Monster::GRIFFIN, Monster::MINOTAUR_KING, Monster::WAR_TROLL, Monster::VAMPIRE_LORD },
                                { Monster::POWER_LICH, Monster::ARCHMAGE, Monster::MEDUSA, Monster::NOMAD, Monster::OGRE_LORD },
                                { Monster::AIR_ELEMENT, Monster::FIRE_ELEMENT, Monster::EARTH_ELEMENT, Monster::WATER_ELEMENT, Monster::CENTAUR } };
        for ( int b = 0; b < 6; ++b ) {
            for ( int k = 0; k < 2; ++k )
                for ( int t = 0; t < 5; ++t ) h[k]->GetArmy().GetTroop( t )->Set( Monster( sets[( b + k ) % 6][t] ), 12 );
            char n[32]; snprintf( n, sizeof n, "battle%d", b ); h2phase( n );
            if ( !h[0]->HaveSpellBook() ) h[0]->SpellBookActivate();
            for ( int sp = 1; sp < 48; ++sp ) h[0]->AppendSpellToBook( Spell( sp ), true );
            h[0]->SetSpellPoints( 200 );
            const PlayerColor c0 = h[0]->GetColor(), c1 = h[1]->GetColor();
            Battle::Loader( h[0]->GetArmy(), h[1]->GetArmy(), h[1]->GetIndex() );
            h2shot( n );
            if ( h[0]->GetColor() != c0 || h[1]->GetColor() != c1 ) puts( "hero dismissed" );
        }
        h2phase( "end" ); puts( "DONE" ); fflush( stdout ); _exit( 0 );
    }
    catch ( const std::exception & e ) { printf( "exception %s\n", e.what() ); return 2; }
}
