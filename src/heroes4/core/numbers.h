/*
 * pico-heroes - see h4.h: how the files of the maps number creatures, spells and heroes' portraits. They count them by the alphabet, as the game's program
 * does, and those of the additions after all others; the tables of the archives have another order: creatures by their towns, spells by their schools. The
 * orders are read from the program's own list of keywords; map.cpp and World::christen() translate, and all behind them knows the tables only.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <cstdint>

namespace h4
{
    /* the row of table.creatures, headings not counted (World::creature()) */
    inline constexpr uint8_t CREATURE_ROW[74] = {
        49, 31, 27,  0, 40,  4, 10, 23, 34, 15, 32, 24, 29, 38, 21, 22, 65, 59, 50,  8, 46, 56, 51, 16,
        63, 17, 33, 61, 53, 60, 35, 11, 19, 12, 43, 62, 57,  5, 36,  6, 30, 18, 64,  9, 37, 39,  1, 25,
        58, 28,  2, 47, 41, 13, 26, 44, 42, 66,  3,  7, 54, 20, 52, 48, 45, 14, 55, 67, 68, 69, 70, 71,
        72, 73,
    };
    /* the row of table.spells that is not empty (World::spell()) */
    inline constexpr uint8_t SPELL_ROW[188] = {
          0,  45,  46, 138,  31, 176, 183, 158,  72, 115,  73, 184,  19,   1,   2,  34,  84,  32, 185,  25,  74,  13, 168,  36,
         60,  37,  33, 160, 161,  97, 109,  85,  98, 153,  47,  75,  54,  71,   4,  14,  76,  20,   3,  21,   5,  15, 169, 177,
        128, 186,  35, 116, 188, 110,  66,   6,  86, 117,  77,  87,  88,  78, 190, 170, 171,  26,  27,   7,  48,  22, 118,   8,
        162,  55,  23, 129,   9,  16,  38,  89,  99,  56,  57, 178, 102,  28, 147, 139, 100,  29, 179, 103, 104, 105, 106,  24,
        189, 148,  61, 107,  62,  49,  17,  79, 119, 172, 191,  39, 120, 159,  58,  40,  41, 173, 108, 163, 111,  90,  91,  92,
         93,  94,  10, 130,  59,  42,  67, 180,  43, 112,  30, 101, 165, 113, 131, 146,  68, 114, 174,  82,  11,  50,  44, 132,
         95,  51,  12,  18,  96, 192, 175, 121,  70, 122, 166, 134, 137, 140,  83, 133,  63, 151, 154, 141, 155, 142, 149, 143,
        123, 124, 156, 157, 135, 125, 136, 150, 144, 126, 181, 127,  52, 182,  64, 167, 145,  53, 187, 152,
    };
    /* the hash of the portrait's keyword (Store::hash), as Hero::face has it */
    inline constexpr uint32_t PORTRAIT_FACE[312] = {
        0xee07ddea, 0x63b5916f, 0xaf096478, 0xd3fea7ae, 0x9c2c106a, 0xf8230be2, 0xefcccfaa, 0x7190f8e2, 0xe4a0c0be, 0xcb013216, 0xd3c47ff3, 0x49a9511b,
        0x8e766eac, 0x2a0636d9, 0xe4f421b8, 0xfc89aae2, 0xb3ff0857, 0x56ae4c95, 0x78138aba, 0x700778c7, 0x9709d39c, 0x0d448e1d, 0xeb7f6fb8, 0x60215719,
        0x202d29f1, 0x53cd3117, 0xd52dce51, 0x6b0c1f5c, 0x2b17ac7f, 0x39243dd4, 0x1a2463f9, 0xbc7c5b0e, 0xc52abc4a, 0x6ea767be, 0xcbd85ba0, 0x94a11428,
        0x28dc9e7c, 0xa69b94b5, 0x425b61ab, 0x1753ed82, 0xfea4c335, 0x1aa0cb31, 0x56c06470, 0x168ffb28, 0x3d1faa96, 0x9768b841, 0x89e7ef6a, 0xfbeea034,
        0x07ccc623, 0x00b6bb7b, 0x43b36f10, 0x22717b61, 0x1972c87f, 0x3d7c5216, 0xb7f18af5, 0xd5f86440, 0xb8b8cdb8, 0x5df61e7f, 0xce65195b, 0xd47e1ed6,
        0x1427bb6d, 0x4e9208f2, 0xa4c6bb48, 0x13420f03, 0xa08285c6, 0xfc30b607, 0xe6713ffa, 0x285375b6, 0x6de3aaf2, 0x60c41844, 0x15479aa9, 0x17d4a93d,
        0x8a23851c, 0x05033d87, 0x172391dd, 0xb9d33700, 0xa64c4e81, 0x4c558e79, 0xc7edb801, 0x142b4fc1, 0xdf25780b, 0xe61f412b, 0x56ff30da, 0x2c7b124e,
        0x2d0ce5c4, 0xc2f6742e, 0xc3a94667, 0x8617b36f, 0x54023bc8, 0x9ff5d3b1, 0x92c868b6, 0x0c306a70, 0x52e830e2, 0x5ce307b5, 0xa076b4a2, 0x2a549b41,
        0x35572b80, 0xb5df2b27, 0x6e173e18, 0xa38e6f30, 0x92b75048, 0xfc6db749, 0xaed4861e, 0x2a90802f, 0x655eea98, 0x584496a9, 0x41716fe2, 0xf3ada44e,
        0x2ac4c728, 0x5c7cc061, 0x195423d8, 0x9626cbaf, 0x024345be, 0x4c3d00ca, 0x8bfa8ced, 0xb24d2ab9, 0xe0b6428b, 0x728a9bc3, 0x2ea33823, 0x9c53b908,
        0xbc575462, 0x528fca71, 0x356f610d, 0x5400c168, 0x06afb257, 0x7a7cc676, 0x633b02c8, 0xd26a960d, 0x1555bb50, 0xa10b4a3a, 0x975ed054, 0xd352798f,
        0xf05d2efd, 0x403be37f, 0x77ec75ad, 0x0033d507, 0xfa57015f, 0xc95555e5, 0xb4ebcf11, 0x16bca51c, 0x5270361b, 0xb472c0f2, 0xf1a92cda, 0x4a2e74d6,
        0x23cd1291, 0xdce6227a, 0xb2be00fe, 0x7a28a9f5, 0x4c77bdc0, 0x40423ce9, 0x495c5fdd, 0x4e573d42, 0xa6f70b94, 0x3d82471c, 0xf2a9326d, 0xae52bd5c,
        0xc4f6b673, 0xe098811e, 0x60696ad1, 0x3799adae, 0x21ec11bc, 0x8cf0dc78, 0x5ed90228, 0xa89bae67, 0x8b8c2972, 0xa38c316a, 0x80125048, 0xd9cb19d7,
        0x42b8ba92, 0xc8f8fcd1, 0xde38c39f, 0xbebee6d0, 0xb9a1174f, 0x37f03440, 0xf82ca83d, 0x3347b46e, 0x4501d114, 0x2b820528, 0x63d2de49, 0x33637075,
        0x4cb0ea6f, 0xe6efbd22, 0x2e458a2f, 0xbdc090cb, 0x94031451, 0x59068d62, 0x4ee767a4, 0x5b0cb25c, 0x865b19bd, 0x43352f04, 0xe5c2407a, 0x33707ce3,
        0x2a08bc06, 0xd97fa67a, 0x8b62684b, 0x7d4de9a6, 0xf840acce, 0x9f2d64ef, 0x9fd06c84, 0x2a9889d2, 0x56c00802, 0xce64c284, 0x6cee47b8, 0x1d73bf81,
        0x805de68c, 0x1cdf66d9, 0xe53a9d6c, 0xe6c311fd, 0x1018d45d, 0x9b824f91, 0x53b72114, 0x6827ed78, 0xa22e3f51, 0xd7836f61, 0x4d02922c, 0x9d389149,
        0x937ecdc2, 0x81d40e80, 0xd171e328, 0x80d496a5, 0xea33f972, 0xf0a50a96, 0x09f0c8d6, 0x79c4efc8, 0xb47e8033, 0xf4d91ff9, 0xbdd41106, 0x4c410448,
        0x1c13e0eb, 0xfd4c9ef5, 0x15bfecab, 0x9cb8081b, 0x7976874c, 0x4e640cf6, 0xa668f752, 0x9f58fb1e, 0x373919c7, 0xe7472311, 0x0dcec5cb, 0x862ede84,
        0xeab8f683, 0x05a3a7ce, 0xfb7232d9, 0x36ef1640, 0x8e0bfe9c, 0x18b73ce8, 0x83263edc, 0x1b4f7a1e, 0xf4a74cb6, 0x11cab41c, 0xc1582792, 0xc21686b3,
        0xe8890484, 0x9b49ae1d, 0x2d8768a6, 0x48b2fe59, 0x648eec74, 0x81029984, 0x7017eaf7, 0xa54aa97c, 0xac1d0acf, 0xb2abd576, 0x6935f303, 0xe684c122,
        0xafc948e3, 0xb8b422f1, 0xba70be6a, 0x3f5e1c9d, 0x15ea292f, 0x7d5c7caa, 0xb91571e1, 0x892a3ee2, 0x85ad6ff3, 0xd2eb0d8c, 0xfd143a04, 0x732416b1,
        0x52eebe67, 0x9003ceb5, 0xba4481d5, 0x983ec6e8, 0xa8d33618, 0x4afff2dc, 0xe44ea1a5, 0x62791c89, 0x0c6cc2db, 0xb13260d8, 0x4b2b00f6, 0x7515dce3,
        0x6c34c011, 0x673b5d6a, 0x3fbc105f, 0x99fbe7b2, 0x6772c683, 0x62f80c12, 0xb3d69d48, 0xb16932b3, 0x794513fb, 0x3b4df328, 0x6f7814a3, 0xc6b5099d,
        0xfd4e500d, 0xe3eb06ed, 0xb89fb500, 0xaa20e76e, 0x43899d4c, 0x7f9d4964, 0xec09b039, 0xfea9b2b8, 0x009003f7, 0xef555c87, 0x97b72e95, 0x6505dfb5,
    };
}
