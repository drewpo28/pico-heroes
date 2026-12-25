/*
 * pico-heroes2 - host bench: SDL and sound stubs, a key press every 2.5 s of game time.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <SDL.h>
#include <cstring>
#include <string>
#include <vector>
#include "audio.h"
#include "dir.h"
#include "h2mem.h"
#include "h2pager.h"
int h2keyMode = 0;
extern "C" {
void SDL_Delay( Uint32 ms ) { h2delay( ms ); }
int SDL_PollEvent( SDL_Event * e ) {
    static uint64_t last; static int st; 
    if ( st == 0 && h2skewMs() - last < 2500 ) return 0;
    if ( st == 2 ) { st = 0; last = h2skewMs(); return 0; }
    memset( e, 0, sizeof *e );
    e->type = st == 0 ? SDL_KEYDOWN : SDL_KEYUP; e->key.state = st == 0 ? SDL_PRESSED : SDL_RELEASED;
    e->key.keysym.sym = h2keyMode ? SDLK_ESCAPE : SDLK_RETURN; ++st;
    return 1;
}
const char * SDL_GetError() { return "stub"; }
const char * SDL_GetKeyName( SDL_Keycode ) { return "?"; }
Uint32 SDL_WasInit( Uint32 f ) { return f; }
SDL_Keymod SDL_GetModState() { return KMOD_NONE; }
}
namespace Audio { void Init() {} void Quit() {} void Mute() {} void Unmute() {} bool isValid() { return false; } }
namespace Mixer { void SetChannels( const int ) {} int getChannelCount() { return 0; }
int Play( const uint8_t *, const uint32_t, const bool, const std::optional<std::pair<int16_t, uint8_t>> ) { return -1; }
void setVolume( const int ) {} void setPosition( const int, const int16_t, const uint8_t ) {} void Stop( const int ) {} bool isPlaying( const int ) { return false; } }
namespace Music { bool Play( const uint64_t, const PlaybackMode ) { return true; } void Play( const uint64_t, const std::vector<uint8_t> &, const PlaybackMode ) {}
void Play( const uint64_t, const std::string &, const PlaybackMode ) {} void setVolume( const int ) {} void SetFadeInMs( const int ) {} void Stop() {} bool isPlaying() { return false; }
void setMidiSoundFonts( const ListFiles & ) {} void setMidiTimidityCfg( const std::string & ) {} }
