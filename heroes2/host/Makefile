# pico-heroes2 - the memory bench. Run through host/build.sh.
# SPDX-License-Identifier: GPL-2.0-or-later
O ?= build-host
S := fheroes2/src
SRC := $(filter-out $(S)/engine/audio.cpp $(S)/fheroes2/game/fheroes2.cpp %/driver.c %/smk2avi.c,\
	$(shell find $(S)/engine $(S)/fheroes2 $(S)/thirdparty -name '*.cpp' -o -path '*thirdparty*' -name '*.c')) $(wildcard host/*.cpp)
OBJ := $(addprefix $(O)/,$(addsuffix .o,$(SRC)))
DEF := -DWITH_DEBUG -DH2_BENCH=1 -DH2_NO_AUTOSAVE=1
INC := -Isrc/port -I$(S)/engine -I$(S)/thirdparty/libsmacker $(addprefix -I,$(shell find $(S)/fheroes2 -type d)) -Ihost \
	-idirafter /usr/include/SDL2 -idirafter /usr/include/x86_64-linux-gnu
FLAGS := -O1 -fno-omit-frame-pointer -g -w -MMD -MP

all: $(OBJ)
$(O)/%.cpp.o: %.cpp
	@mkdir -p $(dir $@)
	host/cxx32.sh -std=gnu++17 $(FLAGS) $(DEF) $(INC) -c $< -o $@
$(O)/%.c.o: %.c
	@mkdir -p $(dir $@)
	host/cxx32.sh -x c $(FLAGS) $(INC) -c $< -o $@
-include $(OBJ:.o=.d)
