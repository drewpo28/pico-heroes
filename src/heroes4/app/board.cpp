/*
 * pico-heroes - see board.h. What the settings do is as in src/heroes3/app/board.cpp and src/heroes2/src/port/board.cpp; the clocks and the
 * date are their very code. New clocks are confirmed on the start page, for the board begins there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "board.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "../../heroes3/app/input.h"
#include "../../heroes3/board/receive.h"
#include "../../heroes3/board/screen.h"
#include "../../heroes3/board/speaker.h"
#include "../core/board.h"
#include "../core/sound.h"
#include "frank/platform.h"
#include "frank/psram.h"
#include "frank/storage.h"
#include "h2clock.h"
#include "h2shared.h"
#include "h2speed.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"

BoardIs boardIs = { 0, 1, 5, 5, 0 };

namespace
{
    const h2sharedLine LINES[] = { { "fps line", &boardIs.figures, 0, 1 }, { "card icon", &boardIs.icon, 0, 1 }, { "brightness", &boardIs.brightness, 1, 9 }, { "mouse speed", &boardIs.mouse, 1, 9 }, { "hdmi sound", &boardIs.hdmi, 0, 1 } };
    enum Item
    {
        FIGURES,
        CARD,
        BRIGHTNESS,
        MOUSE,
        SOUND,
        SPEED,
        DATE,
        INFORMATION,
        RESTART,
        FLASHING,
        ITEMS
    };
    /* English, then Russian */
    const char * const NAME[ITEMS][2] = { { "FPS Line", "Строка FPS" }, { "Card Icon", "Значок карты" }, { "Brightness", "Яркость" }, { "Mouse Speed", "Скорость мыши" }, { "Sound Output", "Вывод звука" }, { "Frequency", "Частоты" }, { "Date", "Дата" }, { "Information", "Сведения" }, { "Restart", "Перезагрузка" }, { "USB Update", "Прошивка по USB" } };
    const char * const HELP[ITEMS][2] = {
        { "Show frames per second, processor load and memory at the top of the map and of the towns. F12 does the same for a while.", "Показывать вверху карты и городов кадры в секунду, загрузку процессора и память. F12 делает то же на время." },
        { "Show a memory card in the corner while the card is read (blue) or written (red).", "Показывать в углу карту памяти, пока с неё читают (синяя) или на неё пишут (красная)." },
        { "Make the picture lighter or darker. The mouse wheel goes both ways.", "Сделать картинку светлее или темнее. Колесо мыши меняет в обе стороны." },
        { "Make the mouse pointer faster or slower. The mouse wheel goes both ways.", "Сделать указатель мыши быстрее или медленнее. Колесо мыши меняет в обе стороны." },
        { "Where the sound goes: the board's own output, or the HDMI cable if the board can do it.", "Куда идёт звук: на выход самой платы или в кабель HDMI, если плата это умеет." },
        { "Set the clocks of the processor, the flash and the PSRAM. The board restarts with them, and goes back to these if they do not work.", "Частоты процессора, флеш-памяти и PSRAM. Плата перезапустится с новыми и вернётся к прежним, если они не подойдут." },
        { "Set the date and time that saved games are marked with. After power off the time goes on from the last save.", "Дата и время, которыми помечаются сохранения. После выключения время продолжается с последнего сохранения." },
        { "Show the board, the firmware, the memory and the card.", "Плата, прошивка, память и карта." },
        { "Start the board anew. What was not saved is lost.", "Запустить плату заново. Несохранённая игра пропадёт." },
        { "Restart the board to take a new firmware over its USB cable, as with the BOOTSEL button.", "Перезапустить плату, чтобы записать прошивку по кабелю USB, как с кнопкой BOOTSEL." },
    };
    constexpr const char *TITLE[2] = { "Board settings", "Настройки платы" }, *OKAY[2] = { "OK", "OK" }, *CANCEL[2] = { "Cancel", "Отмена" };

    int tongue;
    h4::Board window H3_COLD;
    h4::Say say H3_COLD;
    h4::Board::Line line[h4::Board::LINES] H3_COLD;
    char title[56], yes[24], no[24];

    /* the game's letters: cp1251 */
    void told( const char * from, char * to, const size_t room )
    {
        char * const end = to + room - 1;
        for ( ; *from && to < end; ++from ) {
            const uint8_t c = static_cast<uint8_t>( *from );
            if ( c < 0x80 ) {
                *to++ = static_cast<char>( c );
                continue;
            }
            const int v = ( c & 31 ) << 6 | ( static_cast<uint8_t>( *++from ) & 63 );
            *to++ = static_cast<char>( v == 0x451 ? 0xB8 : v == 0x401 ? 0xA8 : v - 0x410 + 0xC0 );
        }
        *to = 0;
    }
    const char * of( const char * const ( &s )[2] )
    {
        return s[tongue];
    }
    void name( const int i, const char * const s )
    {
        told( s, line[i].name, sizeof line[i].name );
    }
    void fill( const char * const s, const int many, const bool two )
    {
        told( s, title, sizeof title );
        told( of( OKAY ), yes, sizeof yes );
        told( of( CANCEL ), no, sizeof no );
        window.fill( title, line, many, yes, two ? no : nullptr );
    }

    struct Act
    {
        enum What : uint8_t { TICK, PICK, STEP, CANCEL, HELPS } what;
        int item, step;
    };
    void lives()
    {
        h3::alive();
        screenAlive();
        h4::soundFeed();
        if ( receive() )
            window.all();
        inputPoll( true );
        screenPointer( true, input.x * 4 / 5, input.y * 4 / 5 );
        sleep_ms( 4 );
    }
    Act wait()
    {
        lives();
        const int at = window.at( input.x * 4 / 5, input.y * 4 / 5 );
        if ( input.moved && at >= 0 && at < h4::Board::YES )
            window.choose( at );
        for ( int i = 0; i < input.keyCount; ++i ) {
            const uint8_t k = input.keys[i];
            if ( k == KEY_ESC )
                return { Act::CANCEL, 0, 0 };
            if ( k == KEY_UP || k == KEY_DOWN )
                window.choose( window.chosen() + ( k == KEY_UP ? -1 : 1 ) );
            else if ( k == KEY_LEFT || k == KEY_RIGHT )
                return { Act::STEP, window.chosen(), k == KEY_LEFT ? -1 : 1 };
            else if ( k == KEY_ENTER || k == KEY_SPACE )
                return { Act::PICK, window.chosen(), 0 };
        }
        if ( input.wheel && at >= 0 && at < h4::Board::YES )
            return { Act::STEP, at, input.wheel > 0 ? 1 : -1 };
        if ( input.ask && at >= 0 && at < h4::Board::YES )
            return { Act::HELPS, at, 0 };
        if ( input.click && at >= 0 ) {
            h4::sound( "miscellaneous.button" );
            return { at == h4::Board::NO ? Act::CANCEL : Act::PICK, at, 0 };
        }
        return { Act::TICK, 0, 0 };
    }
    bool ask( const char * const title_, const char * const text, const bool asks = false )
    {
        memset( static_cast<void *>( &say ), 0, sizeof say );
        say.kind = asks ? h4::Say::ASKS : h4::Say::TELLS;
        say.x = h4::SHOW_W / 2, say.y = h4::SHOW_H / 2;
        told( title_, say.title, sizeof say.title );
        told( text, say.text, sizeof say.text );
        if ( !window.ask( say ) ) {
            printf( "h4: %s\n", h4::lastError );
            return false;
        }
        int is = -1;
        while ( !window.answers( is ) ) {
            lives();
            const int x = input.x * 4 / 5, y = input.y * 4 / 5;
            window.point( x, y );
            is = -1;
            for ( int i = 0; i < input.keyCount && is < 0; ++i )
                if ( const uint8_t k = input.keys[i]; k == KEY_ENTER || k == KEY_ESC || k == KEY_SPACE )
                    is = window.keyed( k != KEY_ESC );
            if ( is < 0 && input.click )
                is = window.clicked( x, y );
        }
        h4::sound( "miscellaneous.button" );
        return is > 0;
    }

    void apply()
    {
        screenIcon( boardIs.icon );
        screenBrightness( boardIs.brightness );
        inputMouseSpeed( boardIs.mouse );
    }
    bool save()
    {
        screenCard( true );
        return h2sharedWrite( LINES, std::size( LINES ) );
    }

    void clocks()
    {
        static const char * const PART[3][2] = { { "Processor", "Процессор" }, { "Flash", "Флеш-память" }, { "PSRAM", "PSRAM" } };
        static const char * const ABOUT[3][2] = {
            { "The clock of the processor: 252 MHz is the usual one. A faster one makes the game faster, and the board warmer.", "Частота процессора: обычная - 252 МГц. Чем она выше, тем быстрее игра и теплее плата." },
            { "The clock of the flash, where the program is.", "Частота флеш-памяти, где лежит программа." },
            { "The clock of the PSRAM, where the map and the pictures are.", "Частота PSRAM, где лежат карта и картинки." } };
        const char * const what = of( NAME[SPEED] );
        if ( !h2speedCanKeep() ) {
            static const char * const SMALL[2] = { "This board's flash is smaller than 16 MB: there is no room to keep the choice.", "Флеш-память этой платы меньше 16 МБ: выбор негде сохранить." };
            ask( what, of( SMALL ) );
            return;
        }
        h2speed wanted = h2speedNow();
        const auto tell = [&] {
            const int mhz[3] = { wanted.cpu, wanted.cpu / wanted.flash, wanted.cpu / wanted.psram };
            char s[24];
            for ( int i = 0; i < 3; ++i ) {
                snprintf( s, sizeof s, tongue ? "%d МГц" : "%d MHz", mhz[i] );
                told( s, line[i].value, sizeof line[i].value );
            }
        };
        for ( int i = 0; i < 3; ++i )
            name( i, of( PART[i] ) );
        tell();
        fill( what, 3, true );
        window.all();
        for ( ;; ) {
            const Act a = wait();
            if ( a.what == Act::TICK )
                continue;
            if ( a.what == Act::CANCEL )
                return;
            if ( a.what == Act::HELPS ) {
                ask( of( PART[a.item] ), of( ABOUT[a.item] ) );
                continue;
            }
            if ( a.item == h4::Board::YES ) {
                if ( wanted == h2speedNow() )
                    return;
                static const char * const SURE[2] = { "Restart the board with these clocks now? You will be asked to confirm them. If you cannot, switch the board off and on: the clocks of now come back.",
                                                      "Перезапустить плату с этими частотами? На стартовом экране их надо будет подтвердить. Если не получится, выключите и включите плату: вернутся нынешние." };
                if ( !ask( what, of( SURE ), true ) )
                    continue;
                save();
                if ( h2speedTry( wanted ) )
                    frank_reboot_clean( false );
                static const char * const FAILS[2] = { "The choice could not be written to the flash.", "Не удалось записать выбор во флеш-память." };
                ask( what, of( FAILS ) );
                return;
            }
            const bool click = a.what == Act::PICK;
            const int step = click ? 1 : a.step;
            if ( a.item == 0 )
                wanted = h2speedNextCpu( wanted, step, click );
            else if ( a.item == 1 )
                wanted.flash = h2speedNextDivider( wanted, wanted.flash, step, click );
            else
                wanted.psram = h2speedNextDivider( wanted, wanted.psram, step, click );
            tell();
            for ( int i = 0; i < 3; ++i )
                window.again( i );
        }
    }

    bool date()
    {
        static const char * const PART[5][2] = { { "Day", "День" }, { "Month", "Месяц" }, { "Year", "Год" }, { "Hour", "Час" }, { "Minute", "Минута" } };
        static constexpr int LEAST[5] = { 1, 1, 2000, 0, 0 }, MOST[5] = { 31, 12, 2099, 23, 59 };
        const tm now = h2clockGet();
        int is[5] = { now.tm_mday, now.tm_mon + 1, now.tm_year + 1900, now.tm_hour, now.tm_min };
        const auto tell = [&]( const int i ) { snprintf( line[i].value, sizeof line[i].value, i == 2 ? "%d" : "%02d", is[i] ); };
        for ( int i = 0; i < 5; ++i ) {
            is[i] = std::clamp( is[i], LEAST[i], MOST[i] );
            name( i, of( PART[i] ) );
            tell( i );
        }
        fill( of( NAME[DATE] ), 5, true );
        window.all();
        for ( ;; ) {
            const Act a = wait();
            if ( a.what == Act::CANCEL )
                return false;
            if ( a.what == Act::TICK || a.what == Act::HELPS )
                continue;
            if ( a.item == h4::Board::YES ) {
                h2clockSet( is[2], is[1], is[0], is[3], is[4] );
                return true;
            }
            int & v = is[a.item];
            v += a.what == Act::PICK ? 1 : a.step;
            v = v > MOST[a.item] ? LEAST[a.item] : v < LEAST[a.item] ? MOST[a.item] : v;
            tell( a.item );
            window.again( a.item );
        }
    }

    void information()
    {
        DWORD clusters = 0;
        FATFS * fs = nullptr;
        char card[48] = "?";
        if ( f_getfree( "", &clusters, &fs ) == FR_OK )
            snprintf( card, sizeof card, tongue ? "%.1f из %.1f ГБ свободно" : "%.1f of %.1f GB free", static_cast<double>( static_cast<uint64_t>( clusters ) * fs->csize ) / 2097152, static_cast<double>( static_cast<uint64_t>( fs->n_fatent - 2 ) * fs->csize ) / 2097152 );
        const unsigned up = static_cast<unsigned>( time_us_64() / 1000000 );
        const h2speed s = h2speedNow();
        static char text[600] H3_COLD;
        snprintf( text, sizeof text,
                  tongue ? "%s\nПрошивка %s, %s\nПроцессор: %u МГц\nФлеш-память: %u МГц, PSRAM: %u МГц\nПамять: %.1f из %.1f МБ\nКарта: %s\nРаботает %u:%02u:%02u" : "%s\nFirmware %s, %s\nProcessor: %u MHz\nFlash: %u MHz, PSRAM: %u MHz\nMemory: %.1f of %.1f MB\nCard: %s\nRunning for %u:%02u:%02u",
                  FW_BOARD, FW_VERSION, __DATE__, static_cast<unsigned>( clock_get_hz( clk_sys ) / 1000000 ), static_cast<unsigned>( s.cpu / s.flash ), static_cast<unsigned>( s.cpu / s.psram ), ( frank_psram_size() - frank_psram_free() ) / 1048576.0, frank_psram_size() / 1048576.0, card, up / 3600, up / 60 % 60, up % 60 );
        ask( of( NAME[INFORMATION] ), text );
    }

    void value( const int i )
    {
        static const char * const SWITCH[2][2] = { { "Off", "Выкл" }, { "On", "Вкл" } }, *const OUT[2][2] = { { "Board", "Плата" }, { "HDMI", "HDMI" } };
        char s[32] = "";
        const tm now = h2clockGet();
        if ( i == FIGURES || i == CARD )
            snprintf( s, sizeof s, "%s", of( SWITCH[( i == CARD ? boardIs.icon : boardIs.figures ) != 0] ) );
        else if ( i == BRIGHTNESS || i == MOUSE )
            snprintf( s, sizeof s, "%d", i == MOUSE ? boardIs.mouse : boardIs.brightness );
        else if ( i == SOUND )
            snprintf( s, sizeof s, "%s", of( OUT[boardIs.hdmi && speakerHasHdmi()] ) );
        else if ( i == SPEED )
            snprintf( s, sizeof s, tongue ? "%d МГц" : "%d MHz", h2speedNow().cpu );
        else if ( i == DATE )
            snprintf( s, sizeof s, "%02d.%02d.%04d", now.tm_mday, now.tm_mon + 1, now.tm_year + 1900 );
        told( s, line[i].value, sizeof line[i].value );
    }
    void lines()
    {
        for ( int i = 0; i < ITEMS; ++i )
            name( i, of( NAME[i] ) ), value( i );
        fill( of( TITLE ), ITEMS, false );
    }
}

void boardLoad()
{
    h2sharedRead( LINES, std::size( LINES ) );
    h2clockStart( "/pico-heroes/heroes4", "/pico-heroes" );
    apply();
}

bool boardShow( h4::Pack & pack, uint16_t * const canvas, const bool russian, void ( *const darkens )(), void ( *const settles )() )
{
    tongue = russian;
    lines();
    if ( !h3::paletteBegin() || !window.open( pack, title, line, ITEMS, yes, nullptr, h3screen, canvas ) ) {
        window.close();
        h3::paletteEnd( true );
        return false;
    }
    window.all();
    h4::Notice::count( pack, canvas );
    darkens();
    h3::paletteEnd( true );
    window.all();
    settles();
    bool changed = false;
    for ( ;; ) {
        const Act a = wait();
        if ( a.what == Act::TICK )
            continue;
        if ( a.what == Act::CANCEL || a.item == h4::Board::YES )
            break;
        if ( a.what == Act::HELPS ) {
            ask( of( NAME[a.item] ), of( HELP[a.item] ) );
            continue;
        }
        /* a click goes round, the wheel stops at the ends */
        const bool click = a.what == Act::PICK;
        const auto next = [&]( const int v ) { return click ? v % 9 + 1 : std::clamp( v + a.step, 1, 9 ); };
        bool other = a.item < SOUND;
        switch ( a.item ) {
        case FIGURES:
            boardIs.figures = !boardIs.figures;
            break;
        case CARD:
            boardIs.icon = !boardIs.icon;
            break;
        case BRIGHTNESS:
            boardIs.brightness = next( boardIs.brightness );
            break;
        case MOUSE:
            boardIs.mouse = next( boardIs.mouse );
            break;
        case SOUND:
            if ( speakerHasHdmi() ) {
                boardIs.hdmi = !boardIs.hdmi;
                other = true;
                speakerStart( boardIs.hdmi, h4::soundMix );
            }
            else if ( click ) {
                static const char * const NONE[2] = { "This board, or the picture it gives now, has no sound over the HDMI cable: the sound goes to the board's own output.", "У этой платы или у её нынешней картинки нет звука по кабелю HDMI: он идёт на выход самой платы." };
                ask( of( NAME[SOUND] ), of( NONE ) );
            }
            break;
        case SPEED:
        case DATE:
            if ( click ) {
                a.item == SPEED ? clocks() : static_cast<void>( changed = date() || changed );
                lines();
                window.choose( a.item );
                window.all();
            }
            break;
        case INFORMATION:
            if ( click )
                information();
            break;
        case RESTART:
        case FLASHING: {
            static const char * const SURE[2][2] = { { "Restart the board now? What was not saved is lost.", "Перезапустить плату сейчас? Несохранённая игра пропадёт." }, { "Restart the board as a USB disk now? Connect it to a computer and copy a new firmware (.uf2) to that disk.", "Перезапустить плату как диск USB? Подключите её к компьютеру и скопируйте на этот диск новую прошивку (.uf2)." } };
            if ( click && ask( of( NAME[a.item] ), of( SURE[a.item == FLASHING] ), true ) ) {
                if ( changed )
                    save();
                frank_reboot_clean( a.item == FLASHING );
            }
            break;
        }
        default:
            break;
        }
        if ( other ) {
            changed = true;
            apply();
            value( a.item );
            window.again( a.item );
        }
    }
    window.close();
    if ( changed && !save() )
        printf( "h4: the settings were not written\n" );
    input.click = input.ask = false;
    input.keyCount = 0;
    return true;
}
