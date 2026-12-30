/*
 * pico-heroes - whose pictures are made before the main menu: the board does it (app/main.cpp), and the test of a card that has none yet (h4map -first).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include "arena.h"
#include "atlas.h"
#include "begin.h"
#include "book.h"
#include "film.h"
#include "files.h"
#include "front.h"
#include "lesson.h"
#include "muster.h"
#include "options.h"
#include "realm.h"
#include "renown.h"
#include "sheet.h"
#include "skills.h"
#include "smith.h"
#include "trail.h"
#include "yard.h"

namespace h4
{
    inline constexpr bool ( *PREPARE[] )( Pack & ) = { Notice::prepare, Panel::prepare, Arena::prepare, Book::prepare, Files::prepare, Begin::prepare, Front::prepare, Pointers::prepare, Options::prepare, Atlas::prepare, Scroll::prepare,
                                                       Choice::prepare, Lesson::prepare, Sheet::prepare, Muster::prepare, Realm::prepare, Renown::prepare, Trail::prepare, Smith::prepare, Yard::prepare, Cinema::prepare };
}
