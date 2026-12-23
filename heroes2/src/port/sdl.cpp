/*
 * pico-heroes2 - what the engine still calls of SDL, as stubs: no hardware cursor
 * (docs/plan.md, stage 2). Input: input.cpp; sound: sound.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <SDL.h>
#include <cstdlib>
#include <cstring>

#include "h2pager.h"

namespace
{
    Uint32 initialised;
}

extern "C" {

int SDL_Init( Uint32 flags )
{
    initialised |= flags;
    return 0;
}
void SDL_Quit()
{
    initialised = 0;
}
Uint32 SDL_WasInit( Uint32 flags )
{
    return flags ? ( initialised & flags ) : initialised;
}
const char * SDL_GetError()
{
    return "not on this port";
}
void SDL_Delay( Uint32 ms )
{
    h2delay( ms );
}
void SDL_free( void * p )
{
    free( p );
}
/* the engine's config and saves. Spelled as FHEROES2_DATA in main.cpp, without the slash SDL ends it
 * with: the engine compares its folders as text, and took each map from this one again */
char * SDL_GetPrefPath( const char *, const char * )
{
    return strdup( "/heroes2" );
}
SDL_bool SDL_SetHint( const char *, const char * )
{
    return SDL_TRUE;
}

/* ---- events: input.cpp; no touch, no SDL game controllers ---- */
int SDL_GetNumTouchDevices()
{
    return 0;
}
int SDL_NumJoysticks()
{
    return 0;
}
SDL_bool SDL_IsGameController( int )
{
    return SDL_FALSE;
}
SDL_GameController * SDL_GameControllerOpen( int )
{
    return nullptr;
}
SDL_GameController * SDL_GameControllerFromInstanceID( SDL_JoystickID )
{
    return nullptr;
}
SDL_bool SDL_GameControllerGetAttached( SDL_GameController * )
{
    return SDL_FALSE;
}
void SDL_GameControllerClose( SDL_GameController * ) {}

/* ---- surfaces and the hardware cursor: none, the engine falls back ---- */
SDL_Surface * SDL_CreateRGBSurface( Uint32, int, int, int, Uint32, Uint32, Uint32, Uint32 )
{
    return nullptr;
}
void SDL_FreeSurface( SDL_Surface * ) {}
Uint32 SDL_MapRGB( const SDL_PixelFormat *, Uint8, Uint8, Uint8 )
{
    return 0;
}
SDL_Cursor * SDL_CreateColorCursor( SDL_Surface *, int, int )
{
    return nullptr;
}
void SDL_SetCursor( SDL_Cursor * ) {}
void SDL_FreeCursor( SDL_Cursor * ) {}
int SDL_ShowCursor( int toggle )
{
    return toggle == SDL_QUERY ? SDL_DISABLE : toggle;
}

}
