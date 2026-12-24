/*
 * pico-heroes3 - what the campaigns' files do not say: where their maps' regions lie, which films and voices tell of them, and
 * what the pictures of the bonuses are called. From VCMI's config (GPL-2.0-or-later); a part of campaign.cpp.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

struct Region
{
    char part[3]; /* of its pictures' names */
    int16_t x, y;
};
struct Land /* a campaign's map */
{
    char pre[3]; /* its pictures' names begin so */
    uint8_t stages;
    Region region[STAGES];
};
const Land LANDS[20] = {
    { "G1", 3, { { "A", 57, 314 }, { "B", 137, 309 }, { "C", 44, 163 } } },
    { "G2", 4, { { "A", 56, 90 }, { "B", 316, 49 }, { "C", 54, 378 }, { "D", 151, 126 } } },
    { "G3", 3, { { "A", 289, 376 }, { "B", 60, 147 }, { "C", 131, 202 } } },
    { "E1", 7, { { "A", 270, 332 }, { "B", 138, 113 }, { "C", 26, 70 }, { "P1", 256, 127 }, { "P2", 57, 314 }, { "P3", 137, 310 }, { "P4", 44, 163 } } },
    { "E2", 4, { { "A", 131, 202 }, { "B", 60, 145 }, { "C", 92, 261 }, { "D", 218, 307 } } },
    { "N1", 3, { { "A", 42, 94 }, { "B", 309, 290 }, { "CD", 188, 202 } } },
    { "S1", 3, { { "A", 263, 199 }, { "B", 182, 210 }, { "C", 82, 152 } } },
    { "BR", 4, { { "A", 18, 233 }, { "B", 125, 381 }, { "C", 224, 357 }, { "D", 192, 320 } } },
    { "IS", 4, { { "A", 294, 399 }, { "B", 183, 293 }, { "C", 40, 92 }, { "D", 294, 398 } } },
    { "KR", 4, { { "A", 148, 323 }, { "B", 192, 235 }, { "C", 136, 158 }, { "D", 87, 107 } } },
    { "NI", 4, { { "A", 118, 111 }, { "B", 223, 145 }, { "C", 320, 213 }, { "D", 233, 250 } } },
    { "TA", 3, { { "A", 228, 233 }, { "B", 147, 194 }, { "C", 112, 97 } } },
    { "AR", 8, { { "A", 135, 238 }, { "B", 135, 121 }, { "C", 206, 155 }, { "D", 105, 397 }, { "E", 109, 275 }, { "F", 158, 188 }, { "G", 200, 261 }, { "H", 232, 197 } } },
    { "HS", 4, { { "A", 141, 326 }, { "B", 238, 275 }, { "C", 22, 161 }, { "D", 5, 9 } } },
    { "BB", 5, { { "A", 167, 342 }, { "B", 217, 263 }, { "C", 0, 71 }, { "D", 291, 79 }, { "E", 316, 199 } } },
    { "NB", 4, { { "A", 6, 292 }, { "B", 161, 334 }, { "C", 63, 195 }, { "D", 56, 46 } } },
    { "EL", 4, { { "A", 11, 73 }, { "B", 0, 241 }, { "C", 254, 34 }, { "D", 91, 144 } } },
    { "RN", 4, { { "A", 84, 319 }, { "B", 194, 275 }, { "C", 67, 185 }, { "D", 77, 30 } } },
    { "UA", 12, { { "A", 157, 409 }, { "B", 62, 346 }, { "C", 8, 8 }, { "D", 206, 1 }, { "E", 132, 357 }, { "F", 184, 83 }, { "G", 159, 263 }, { "H", 108, 173 }, { "I", 55, 127 }, { "J", 9, 252 }, { "K", 210, 176 }, { "L", 260, 210 } } },
    { "SP", 4, { { "A", 7, 295 }, { "B", 44, 141 }, { "C", 141, 21 }, { "D", 243, 156 } } },
};
/* by the format's numbers; those with a + go on with a second one that begins again and again: +1, +2 or +b */
const char FILMS[101][10] = {
    "GOOD1A", "GOOD1B", "GOOD1C", "EVIL1A", "EVIL1B", "EVIL1C", "NEUTRALA", "NEUTRALB", "NEUTRALC", "GOOD2A",
    "GOOD2B", "GOOD2C", "GOOD2D", "EVIL2A", "EVIL2AP1", "EVIL2B", "EVIL2C", "EVIL2D", "GOOD3A", "GOOD3B",
    "GOOD3C", "SECRETA", "SECRETB", "SECRETC", "H3ABab1", "H3ABab2", "H3ABab3", "H3ABab4", "H3ABab5", "H3ABab6",
    "H3ABab7", "H3ABab8", "H3ABab9", "H3ABdb1", "H3ABdb2", "H3ABdb3", "H3ABdb4", "H3ABdb5", "H3ABds1", "H3ABds2",
    "H3ABds3", "H3ABds4", "H3ABds5", "H3ABfl1", "H3ABfl2", "H3ABfl3", "H3ABfl4", "H3ABfl5", "H3ABfw1", "H3ABfw2",
    "H3ABfw3", "H3ABfw4", "H3ABfw5", "H3ABpf1", "H3ABpf2", "H3ABpf3", "H3ABpf4", "H3x2_BBa", "H3x2_BBb", "H3x2_BBc",
    "H3x2_BBd", "H3x2_BBe", "H3x2_BBf", "H3x2_Ela", "H3x2_Elb", "H3x2_Elc", "H3x2_Eld", "H3x2_Ele", "H3x2_HSa", "EVIL2C",
    "H3x2_HSc", "H3x2_HSd", "H3x2_HSe", "H3x2_NBa", "H3x2_NBb", "H3x2_Nbc", "H3x2_Nbd", "H3x2_Nbe", "H3x2_RNa", "H3x2_RNb",
    "H3x2_RNc", "H3x2_RNd", "H3x2_RNe1", "H3x2_SPa", "H3x2_SPb", "H3x2_SPc", "H3x2_SPd", "H3x2_SPe", "H3x2_UAa", "H3x2_UAb",
    "H3x2_UAc", "H3x2_UAd", "H3x2_UAe", "H3x2_UAf", "H3x2_UAg", "H3x2_UAh", "H3x2_UAi", "H3x2_UAj", "H3x2_UAk", "H3x2_UAl",
    "H3x2_UAm",
};
struct Known /* a campaign */
{
    char file[9], picture[9];
    uint8_t set;
    int16_t x, y;
    uint8_t needs;      /* bits: those of its set that are to be won before */
    const char * voice; /* one for each scenario, then those of the epilogues with their numbers */
};
const Known KNOWN[CAMPAIGNS] = {
    { "GOOD1", "CAMPGD1S", 0, 90, 72, 0x0, "G1A G1B G1C" },
    { "EVIL1", "CAMPEV1S", 0, 539, 72, 0x0, "E1A E1B E1C" },
    { "GOOD2", "CAMPGD2S", 0, 43, 245, 0xb, "G2A G2B G2C G2D" },
    { "NEUTRAL1", "CAMPNEUS", 0, 313, 244, 0x0, "N1A N1B N1C_D" },
    { "EVIL2", "CAMPEV2S", 0, 586, 244, 0xb, "E2A E2B E2C E2D 0E2AE" },
    { "GOOD3", "CAMPGD3S", 0, 34, 417, 0x14, "G3A G3B G3C" },
    { "SECRET1", "CAMPSCTS", 0, 404, 414, 0x20, "S1A S1B S1C" },
    { "AB", "CAMP1AB7", 1, 90, 72, 0x0, "ABvoAB1 ABvoAB2 ABvoAB3 ABvoAB4 ABvoAB5 ABvoAB6 ABvoAB7 ABvoAB8 7ABvoAB9" },
    { "BLOOD", "CAMP1DB2", 1, 539, 72, 0x0, "ABvoDB1 ABvoDB2 ABvoDB3 ABvoDB4 3ABvoDB5" },
    { "SLAYER", "CAMP1DS1", 1, 43, 245, 0x0, "ABvoDS2 ABvoDS3 ABvoDS4 ABvoDS1 2ABvoDS5" },
    { "FESTIVAL", "CAMP1FL3", 1, 313, 244, 0x0, "ABvoFL4 ABvoFL3 ABvoFL2 ABvoFL1 0ABvoFL5" },
    { "FIRE", "CAMP1PF2", 1, 586, 244, 0x0, "ABvoPF1 ABvoPF2 ABvoPF3 2ABvoPF4" },
    { "FOOL", "CAMP1FW1", 1, 33, 417, 0x1f, "ABvoFW1 ABvoFW3 ABvoFW4 ABvoFW2 2ABvoFW5" },
    { "GEM", "CAMPNB1", 2, 90, 72, 0x0, "H3x2NBa H3x2NBb H3x2NBc H3x2NBd 3H3x2NBe" },
    { "GELU", "CAMPEL1", 2, 539, 72, 0x0, "H3x2ELa H3x2ELb H3x2ELc H3x2ELd 3H3x2ELe" },
    { "CRAG", "CAMPHS1", 2, 43, 245, 0x0, "H3x2HSa H3x2HSb H3x2HSc H3x2HSd 3H3x2HSe" },
    { "SANDRO", "CAMPRN1", 2, 313, 244, 0x17, "H3x2RNa H3x2RNb H3x2RNc H3x2RNd 3H3x2RNe" },
    { "YOG", "CAMPBB1", 2, 586, 244, 0x0, "H3x2BBa H3x2BBb H3x2BBc H3x2BBd H3x2BBe 4H3x2BBf" },
    { "FINAL", "CAMPUA1", 2, 34, 417, 0x8, "H3x2UAa H3x2UAb H3x2UAc H3x2UAd H3x2UAe H3x2UAf H3x2UAg H3x2UAh H3x2UAi H3x2UAj H3x2UAk H3x2UAl bH3x2UAm" },
    { "SECRET", "CAMPSP1", 2, 404, 414, 0x20, "H3x2SPa H3x2Spb H3x2Spc H3x2Spd 3H3x2Spe" },
};
struct Built /* a building that is a bonus */
{
    uint8_t campaign, stage, number; /* the maps' */
    uint8_t town, id; /* Building */
    char picture[9];
};
const Built BUILDS[] = {
    { 1, 1, 11, 5, 0, "BoDmage1" },
    { 1, 1, 20, 5, SPECIAL_4, "BoDacad" },
    { 1, 1, 28, 5, DWELLING + 2, "BoDbeh1" },
    { 2, 3, 11, 0, 0, "BoCsMag1" },
    { 2, 3, 13, 0, 2, "BoCsMag3" },
    { 4, 0, 20, 4, SPECIAL_3, "BoNskelT" },
    { 4, 1, 19, 4, SPECIAL_2, "BoNnecro" },
    { 4, 1, 24, 4, HORDE_1, "BoNskelH" },
    { 6, 2, 13, 1, 2, "BoRMag3" },
    { 7, 3, 29, 3, DWELLING_UP + 2, "BoIHnd2" },
    { 7, 4, 35, 0, DWELLING_UP + 4, "BoCsMon2" },
    { 7, 5, 35, 1, DWELLING_UP + 4, "BoRTre2" },
    { 8, 0, 28, 5, DWELLING + 2, "BoDbeh1" },
    { 8, 2, 34, 5, DWELLING + 4, "BoDmino1" },
    { 9, 0, 34, 2, DWELLING + 4, "BoTGen1" },
    { 9, 1, 14, 2, 3, "BoTGld4" },
    { 9, 1, 34, 2, DWELLING + 4, "BoTGen1" },
    { 10, 0, 32, 6, DWELLING_UP + 3, "BoSogre2" },
    { 10, 1, 37, 6, DWELLING + 5, "BoScyc1" },
    { 13, 0, 11, 1, 0, "BoRMag1" },
    { 13, 1, 7, 1, BLACKSMITH, "BoRAid" },
    { 13, 2, 0, 1, TOWN_HALL, "BoRHal2" },
    { 15, 1, 29, 6, DWELLING_UP + 2, "BoSorc2" },
    { 15, 3, 31, 0, DWELLING + 3, "BoCsSwd1" },
    { 16, 3, 4, 4, CITADEL, "BoNcast2" },
    { 17, 1, 4, 6, CITADEL, "BoScas2" },
    { 17, 1, 31, 6, DWELLING + 3, "BoSogre1" },
    { 18, 1, 12, 0, 1, "BoCsMag2" },
    { 18, 3, 28, 1, DWELLING + 2, "BoRElf1" },
};
