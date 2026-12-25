// DOWNHILL - what the figure wears: the cut of each garment, the colourways, the ready-made outfits, the other riders' own kit,
// and how all of it is packed for the shader (FrameU suit and wear). The sponsors are Sponsors.h's made-up firms and nobody
// else's. No GPU and no window in here.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "Field.h"
#include "Sponsors.h"

// ---------------------------------------------------------------- cuts. The first of each is the figure as it was first built
enum { TOP_SHELL, TOP_ANORAK, TOP_PANEL, TOP_PUFFER, TOP_HOODIE, TOP_FLANNEL, NTOP };
enum { LEGS_CARGO, LEGS_BIB, LEGS_SLIM, LEGS_KNEES, NLEGS };
enum { HEAD_HELMET, HEAD_TWOTONE, HEAD_PEAK, HEAD_STRIPES, HEAD_BEANIE, HEAD_BOBBLE, HEAD_HOOD, NHEAD };
enum { BAG_PACK, BAG_NONE, BAG_SMALL, BAG_ROLL, BAG_BUM, NBAGCUT };
enum { PAT_PLAIN, PAT_CAMO, PAT_STRIPES, PAT_PLAID, PAT_TOPO, PAT_FADE, PAT_PATCH, NPAT };
enum { GLOVE_PLAIN, GLOVE_LEATHER, GLOVE_BANDED, NGLOVE };
enum { BOOT_LACED, BOOT_DIAL, BOOT_TRAINER, NBOOTCUT };
// parts of a garment, for the shader (the same numbers are in Shaders.metal). Arms and forearms: + 1 for the trailing one
enum { PT_NONE, PT_CHEST, PT_TAIL, PT_SHOULDERS, PT_ARM, PT_ARM2, PT_FORE, PT_FORE2, PT_CUFF, PT_HOOD, PT_THIGH, PT_KNEE, PT_SHIN, PT_SEAT, PT_POCKET, PT_FACE, PT_PACK, PT_PACK_TOP, PT_PACK_FRONT, PT_BULGE };
struct Cut { // as much of it as changes the shape
    int top = 0, legs = 0, head = 0, bag = 0;
};

// ---------------------------------------------------------------- the pieces on the rail. Colours as seen on the page, 0xRRGGBB
struct TopItem {
    const char* name;
    int style, pat;
    uint32_t main, second, third;
    int need, count;
};
static const TopItem TOPS[] = {
    {"Forest shell", TOP_SHELL, PAT_PLAIN, 0x1f5a46, 0x123528, 0xe6b23c, J_FREE, 0},
    {"Sand anorak", TOP_ANORAK, PAT_PLAIN, 0xb98d52, 0x1d2740, 0x141418, J_FREE, 0},
    {"Sage anorak", TOP_ANORAK, PAT_PLAIN, 0x9fbfa8, 0x7ea08a, 0x1c1c20, J_FREE, 0},
    {"Red and black panels", TOP_PANEL, PAT_PLAIN, 0xc0182c, 0x17171b, 0xf2f2f0, J_FREE, 0},
    {"Teal and gold panels", TOP_PANEL, PAT_PLAIN, 0x17635c, 0xe3c07a, 0x0f2a28, J_FREE, 0},
    {"Stone and navy panels", TOP_PANEL, PAT_PLAIN, 0xd9d2c2, 0x1c2644, 0x101018, J_FREE, 0},
    {"Black puffer", TOP_PUFFER, PAT_PLAIN, 0x25262c, 0x3a3c44, 0x9a9ca4, J_FREE, 0},
    {"Tangerine puffer", TOP_PUFFER, PAT_PLAIN, 0xf0701c, 0x8a2f12, 0xfbe6c4, J_FREE, 0},
    {"Charcoal park hoodie", TOP_HOODIE, PAT_PLAIN, 0x43454e, 0x23242a, 0xe8e6e0, J_FREE, 0},
    {"Lilac park hoodie", TOP_HOODIE, PAT_PLAIN, 0xb5a0dc, 0x6c55a0, 0xfaf7ff, J_FREE, 0},
    {"Candy stripe hoodie", TOP_HOODIE, PAT_STRIPES, 0xf2ead8, 0xd2405a, 0x2a8a86, J_FREE, 0},
    {"Red flannel", TOP_FLANNEL, PAT_PLAID, 0xb32a24, 0x3b3d46, 0x14100f, J_FREE, 0},
    {"Blue flannel", TOP_FLANNEL, PAT_PLAID, 0x2c5f9e, 0x8d8f96, 0x0e1424, J_FREE, 0},
    {"Grey camo anorak", TOP_ANORAK, PAT_CAMO, 0x747880, 0x3c4048, 0xb8bcc2, J_FREE, 0},
    {"Woodland camo shell", TOP_SHELL, PAT_CAMO, 0x6b7038, 0x39401f, 0xa89a68, J_MEDALS, 6},
    {"Contour shell", TOP_SHELL, PAT_TOPO, 0xeeede8, 0x2b7d8c, 0x161a22, J_GOALS, 10},
    {"Sunset fade shell", TOP_SHELL, PAT_FADE, 0xf4a02c, 0x8a2a86, 0x1e1030, J_FREE, 0},
    {"Cow patch puffer", TOP_PUFFER, PAT_PATCH, 0xf6f2ee, 0x1a1a1e, 0xe0558c, J_SNOWMEN, 8},
    {"Gold leaf puffer", TOP_PUFFER, PAT_PLAIN, 0xd9a92c, 0x141414, 0xfff0b0, J_GOLDS, 4},
};
static const int NTOPS = (int)(sizeof TOPS / sizeof *TOPS);

struct LegItem {
    const char* name;
    int style, pat;
    uint32_t main, second;
    int need, count;
};
static const LegItem LEGS[] = {
    {"Black cargos", LEGS_CARGO, PAT_PLAIN, 0x25262b, 0x3a3b42, J_FREE, 0},
    {"Khaki cargos", LEGS_CARGO, PAT_PLAIN, 0x8a7a50, 0x5e5236, J_FREE, 0},
    {"Camo cargos", LEGS_CARGO, PAT_CAMO, 0x5d6238, 0x2e3320, J_FREE, 0},
    {"Cream bib", LEGS_BIB, PAT_PLAIN, 0xe4dcc6, 0x9a9690, J_FREE, 0},
    {"Black bib", LEGS_BIB, PAT_PLAIN, 0x1b1c21, 0xe8782a, J_FREE, 0},
    {"Navy slims", LEGS_SLIM, PAT_PLAIN, 0x1d2c52, 0x7f93c4, J_FREE, 0},
    {"Ticking stripe slims", LEGS_SLIM, PAT_STRIPES, 0x8b9096, 0x2e3036, J_FREE, 0},
    {"Black and tan knees", LEGS_KNEES, PAT_PLAIN, 0x202126, 0xb58a4c, J_FREE, 0},
    {"Green and cream knees", LEGS_KNEES, PAT_PLAIN, 0x17564a, 0xe2cc94, J_FREE, 0},
    {"Loud tartan", LEGS_CARGO, PAT_PLAID, 0x2a6a4a, 0xd8b02c, J_MEDALS, 5},
};
static const int NLEGITEMS = (int)(sizeof LEGS / sizeof *LEGS);

struct HeadItem {
    const char* name;
    int style;
    uint32_t main, second;
    int need, count;
};
static const HeadItem HEADS[] = {
    {"White helmet", HEAD_HELMET, 0xe8eaec, 0x2a2b30, J_FREE, 0},
    {"Two-tone helmet", HEAD_TWOTONE, 0x1c1d22, 0xf06a1e, J_FREE, 0},
    {"Red peaked helmet", HEAD_PEAK, 0xc22030, 0x18181c, J_FREE, 0},
    {"Striped helmet", HEAD_STRIPES, 0x1c2c58, 0xf4d23c, J_FREE, 0},
    {"Mustard beanie", HEAD_BEANIE, 0xc4941c, 0x8a6410, J_FREE, 0},
    {"Teal beanie", HEAD_BEANIE, 0x1d7a74, 0xe8e4d8, J_FREE, 0},
    {"Cream bobble hat", HEAD_BOBBLE, 0xe9e2d0, 0xb8283a, J_FREE, 0},
    {"Slate bobble hat", HEAD_BOBBLE, 0x41454e, 0x7fd0c0, J_FREE, 0},
    {"Hood up", HEAD_HOOD, 0, 0, J_FREE, 0},
    {"Gold helmet", HEAD_STRIPES, 0xd4a52a, 0x141414, J_GOLDS, 6},
};
static const int NHEADS = (int)(sizeof HEADS / sizeof *HEADS);

struct GoggleItem {
    const char* name;
    uint32_t lens, frame;
    int need, count;
};
static const GoggleItem GOGGLES[] = {
    {"Smoke lens", 0x3a2c18, 0x16161a, J_FREE, 0},   {"Teal mirror", 0x20d6c0, 0xf0f0ee, J_FREE, 0},
    {"Orange mirror", 0xff8a10, 0x17171b, J_FREE, 0}, {"Violet mirror", 0x8a52f0, 0x2a2a34, J_FREE, 0},
    {"Silver mirror", 0xd8e4f0, 0x1c2c58, J_FREE, 0}, {"Rose mirror", 0xff6a9a, 0xf6f2e8, J_FREE, 0},
    {"Gold mirror", 0xffc828, 0xc22030, J_MEDALS, 8},
};
static const int NGOGGLE = (int)(sizeof GOGGLES / sizeof *GOGGLES);

struct BootItem {
    const char* name;
    int style;
    uint32_t main, trim; // the upper; the sole, laces and flashes
    int need, count;
};
static const BootItem BOOTITEMS[] = {
    {"Black lace-ups", BOOT_LACED, 0x3c3c42, 0x26262a, J_FREE, 0},   {"White lace-ups", BOOT_LACED, 0xe6e6e2, 0x3a3c44, J_FREE, 0},
    {"Tan work boots", BOOT_LACED, 0xa8743a, 0xeadfc4, J_FREE, 0},   {"Blue dial boots", BOOT_DIAL, 0x24407a, 0xf08a24, J_FREE, 0},
    {"Grey dial boots", BOOT_DIAL, 0x72767e, 0x2ad0b0, J_FREE, 0},   {"Red trainer boots", BOOT_TRAINER, 0xc42a30, 0xf4f2ec, J_FREE, 0},
    {"Purple trainer boots", BOOT_TRAINER, 0x55328c, 0xd8f040, J_FREE, 0},
};
static const int NBOOTS = (int)(sizeof BOOTITEMS / sizeof *BOOTITEMS);

struct GloveItem {
    const char* name;
    int style;
    uint32_t main, palm;
    int need, count;
};
static const GloveItem GLOVES[] = {
    {"Black gloves", GLOVE_PLAIN, 0x333236, 0x333236, J_FREE, 0},  {"Tan palm mitts", GLOVE_LEATHER, 0x222228, 0xb4844a, J_FREE, 0},
    {"White mitts", GLOVE_BANDED, 0xe8e6e0, 0x2a2a30, J_FREE, 0},  {"Red mitts", GLOVE_BANDED, 0xb4202c, 0xf2efe6, J_FREE, 0},
    {"Teal mitts", GLOVE_LEATHER, 0x17786e, 0x1c1c20, J_FREE, 0},  {"Gold palm mitts", GLOVE_LEATHER, 0x141416, 0xe0b030, J_GOLDS, 2},
};
static const int NGLOVES = (int)(sizeof GLOVES / sizeof *GLOVES);

struct BagItem {
    const char* name;
    int style;
    uint32_t main, second;
    int need, count;
};
static const BagItem BAGS[] = {
    {"Day pack", BAG_PACK, 0x363840, 0x5a5c64, J_FREE, 0},        {"No bag", BAG_NONE, 0x363840, 0x5a5c64, J_FREE, 0},
    {"Small black pack", BAG_SMALL, 0x202126, 0xf06a1e, J_FREE, 0}, {"Small coral pack", BAG_SMALL, 0xee6a58, 0xf6e8d0, J_FREE, 0},
    {"Olive day pack", BAG_PACK, 0x646a34, 0xd8b868, J_FREE, 0},  {"Sand roll-top", BAG_ROLL, 0xc4a870, 0x2a2a30, J_FREE, 0},
    {"Black roll-top", BAG_ROLL, 0x1c1d22, 0x2ad0b0, J_FREE, 0},  {"Red bum bag", BAG_BUM, 0xbc2430, 0xf2f0ea, J_FREE, 0},
    {"Blue bum bag", BAG_BUM, 0x2458b0, 0xf4d23c, J_FREE, 0},
};
static const int NBAGS = (int)(sizeof BAGS / sizeof *BAGS);

static const int NGRAPHIC = 4; // a board's own art, or one of three others
static const char* const GRAPHIC_NAMES[NGRAPHIC] = {"The board's own", "Contour lines", "Paint splatter", "Geometric"};

// ---------------------------------------------------------------- a whole outfit: a cut and colourway for the top and legs, and the rest
// from the rail. The three main colours (jacket, trousers, helmet) are the suit's
struct Outfit {
    int top, pat;
    uint32_t second, third;
    int legs, legPat;
    uint32_t legSecond;
    int head;
    uint32_t headSecond;
    int goggle, boots, gloves, bag; // on the rail
    int sponsor, sticker;           // on the clothes and on the board; -1 none
};
// one to each jacket of JACKETS, in its order: the jacket chosen is the outfit
static const Outfit OUTFITS[NJACKET] = {
    {TOP_SHELL, PAT_PLAIN, 0x2a2a30, 0x1c1c20, LEGS_CARGO, PAT_PLAIN, 0x3a3b42, HEAD_HELMET, 0x2a2b30, 0, 0, 0, 0, -1, SP_SOUTHFACE},                    // Orange
    {TOP_ANORAK, PAT_PLAIN, 0x0f3a3a, 0xe8e4d8, LEGS_BIB, PAT_PLAIN, 0x8a8e96, HEAD_BEANIE, 0xe8e4d8, 2, 2, 1, 1, SP_SOAKLEY, SP_SOAKLEY},              // Teal
    {TOP_PANEL, PAT_PLAIN, 0x17171b, 0xf2f2f0, LEGS_KNEES, PAT_PLAIN, 0x17171b, HEAD_HELMET, 0xf2f2f0, 4, 0, 0, 0, SP_PINKCOW, SP_PINKCOW},             // Crimson
    {TOP_SHELL, PAT_PLAIN, 0xd8b868, 0x0c1430, LEGS_CARGO, PAT_PLAIN, 0x6a5630, HEAD_STRIPES, 0xd8b868, 2, 2, 1, 4, SP_SLOWSILVER, SP_ROLAX},           // Navy
    {TOP_ANORAK, PAT_CAMO, 0x2e3618, 0xa89a68, LEGS_CARGO, PAT_PLAIN, 0x2a2a2a, HEAD_BEANIE, 0x2e3618, 0, 2, 1, 5, SP_FLATAGONIA, SP_FLATAGONIA},       // Olive
    {TOP_HOODIE, PAT_PLAIN, 0x17181c, 0xe8e6e0, LEGS_SLIM, PAT_PLAIN, 0x8a8e96, HEAD_BOBBLE, 0xf06a1e, 1, 5, 0, 2, SP_BLURTON, SP_BLURTON},             // Charcoal
    {TOP_PUFFER, PAT_PLAIN, 0x23242a, 0x6a5008, LEGS_CARGO, PAT_PLAIN, 0x3a3b42, HEAD_TWOTONE, 0x17171b, 3, 0, 1, 2, SP_WOBBLERONE, SP_WOBBLERONE},     // Sunflower
    {TOP_PANEL, PAT_PLAIN, 0xf2ead8, 0x1f4a40, LEGS_SLIM, PAT_PLAIN, 0x9fd8c0, HEAD_BOBBLE, 0x1f4a40, 5, 1, 2, 3, SP_SLOWPRO, SP_SLOWPRO},              // Mint
    {TOP_HOODIE, PAT_STRIPES, 0xd8c0f0, 0xf0a828, LEGS_CARGO, PAT_PLAIN, 0x3a2a4a, HEAD_BEANIE, 0xf0a828, 6, 6, 4, 6, SP_BLURTON, SP_LOBSTER},          // Plum
    {TOP_SHELL, PAT_TOPO, 0x2c6c98, 0x14305a, LEGS_BIB, PAT_PLAIN, 0x6a88a8, HEAD_TWOTONE, 0x2c6c98, 4, 4, 2, 1, SP_NOTAYETI, SP_NOTAYETI},             // Glacier
    {TOP_PUFFER, PAT_PLAIN, 0x8a2a44, 0xfbe6e0, LEGS_KNEES, PAT_PLAIN, 0x8a2a44, HEAD_BOBBLE, 0xfbe6e0, 5, 1, 2, 7, SP_PINKCOW, SP_SALMONE},            // Rose
    {TOP_PANEL, PAT_PLAIN, 0xd4a52a, 0xfff0b0, LEGS_KNEES, PAT_PLAIN, 0x141416, HEAD_PEAK, 0x141416, 6, 0, 5, 2, SP_ROLAX, SP_ROLAX},                    // Black and gold
    {TOP_PANEL, PAT_PLAIN, 0xf2f2f0, 0x1c1c22, LEGS_CARGO, PAT_PLAIN, 0x9a9ca4, HEAD_STRIPES, 0xf06a1e, 2, 5, 1, 4, SP_SOUTHFACE, SP_SOUTHFACE},        // Summit
    {TOP_SHELL, PAT_FADE, 0x5a2a9a, 0x2ad0b0, LEGS_BIB, PAT_PLAIN, 0x2ad0b0, HEAD_HOOD, 0, 3, 3, 4, 6, SP_VOLCALM, SP_VOLCALM},                         // Midnight
    {TOP_ANORAK, PAT_PLAIN, 0xc4c8d0, 0xd4a52a, LEGS_CARGO, PAT_PLAIN, 0x9a9ca4, HEAD_PEAK, 0xd4a52a, 6, 1, 2, 5, SP_SALMONE, SP_CARAVANS},             // White out
    {TOP_PUFFER, PAT_PLAIN, 0xf2f2f0, 0x1c1c22, LEGS_SLIM, PAT_PLAIN, 0x8a1810, HEAD_TWOTONE, 0xd8301c, 2, 5, 3, 7, SP_SKIDONT, SP_SKIDONT},            // Signal red
    {TOP_PANEL, PAT_PLAIN, 0xd4a52a, 0x1c2c58, LEGS_KNEES, PAT_PLAIN, 0x1c2c58, HEAD_STRIPES, 0x1c2c58, 6, 1, 5, 2, SP_HOWDI, SP_HOWDI},                // Champion
    {TOP_SHELL, PAT_PLAIN, 0xf2f2f0, 0x1c1c22, LEGS_BIB, PAT_PLAIN, 0x8a8e96, HEAD_HELMET, 0xf2f2f0, 4, 0, 3, 4, SP_CARAVANS, SP_CARAVANS},             // Instructor
};

// ---------------------------------------------------------------- everyone else, by name. Their own colours stay the base
struct Named {
    const char* name;
    Outfit o;
};
static const Named NAMED[] = {
    {"Mika", {TOP_SHELL, PAT_STRIPES, 0xd8dce0, 0x0a1a48, LEGS_KNEES, PAT_PLAIN, 0x1650b0, HEAD_STRIPES, 0x1650b0, 4, 1, 0, 1, SP_SOAKLEY, SP_SOAKLEY}},
    {"Yuna", {TOP_HOODIE, PAT_PLAIN, 0x1c1826, 0xffd0e0, LEGS_SLIM, PAT_PLAIN, 0xc82a6a, HEAD_BOBBLE, 0xffd0e0, 5, 6, 2, 3, SP_PINKCOW, SP_PINKCOW}},
    {"Bastien", {TOP_FLANNEL, PAT_PLAID, 0x6a5a3a, 0x0c2a14, LEGS_CARGO, PAT_PLAIN, 0x4a3a24, HEAD_BEANIE, 0xe2cc94, 2, 2, 1, 5, SP_WOBBLERONE, SP_WOBBLERONE}},
    {"Dax", {TOP_PANEL, PAT_PLAIN, 0x141418, 0x17307a, LEGS_CARGO, PAT_CAMO, 0x0c1a3a, HEAD_PEAK, 0xe8b020, 3, 3, 1, 2, SP_LOBSTER, SP_LOBSTER}},
    {"Ingrid", {TOP_PUFFER, PAT_PLAIN, 0xc8b8f0, 0x2a1048, LEGS_BIB, PAT_PLAIN, 0x6c55a0, HEAD_TWOTONE, 0xc8b8f0, 4, 4, 4, 4, SP_NOTAYETI, SP_NOTAYETI}},
    {"Tama", {TOP_ANORAK, PAT_TOPO, 0x2ad0a0, 0xf0f0e8, LEGS_CARGO, PAT_PLAIN, 0x0a2420, HEAD_HOOD, 0, 1, 0, 4, 6, SP_FLATAGONIA, SP_FLATAGONIA}},
    {"Noor", {TOP_ANORAK, PAT_PLAIN, 0x7a1228, 0x2a1014, LEGS_BIB, PAT_PLAIN, 0xd9d2c2, HEAD_BOBBLE, 0xe9e2d0, 0, 2, 1, 1, SP_CARAVANS, SP_CARAVANS}},
    {"Rafa", {TOP_PANEL, PAT_PLAIN, 0x17171b, 0xf4d23c, LEGS_SLIM, PAT_PLAIN, 0x8a7a5a, HEAD_TWOTONE, 0xf0701c, 2, 5, 0, 7, SP_SKIDONT, SP_SKIDONT}},
    {"Petra", {TOP_SHELL, PAT_FADE, 0xd8404a, 0xf2f2f0, LEGS_KNEES, PAT_PLAIN, 0x17171b, HEAD_STRIPES, 0xc22030, 1, 1, 3, 2, SP_SALMONE, SP_SALMONE}},
    {"Kofi", {TOP_SHELL, PAT_PATCH, 0x1c1c22, 0xf06a1e, LEGS_CARGO, PAT_PLAIN, 0x3a3b42, HEAD_HELMET, 0x1c1c22, 3, 6, 0, 0, SP_BLURTON, SP_BLURTON}},
    {"Luca", {TOP_PANEL, PAT_PLAIN, 0x1a7a4a, 0xc22030, LEGS_SLIM, PAT_STRIPES, 0xd8dce0, HEAD_PEAK, 0xf2f2f0, 6, 1, 2, 8, SP_ROLAX, SP_ROLAX}},
    {"Freya", {TOP_FLANNEL, PAT_PLAID, 0x2a4a34, 0x10200f, LEGS_CARGO, PAT_PLAIN, 0x4a6a44, HEAD_BOBBLE, 0xd8b868, 0, 2, 3, 5, SP_HOWDI, SP_HOWDI}},
    {"Nico", {TOP_HOODIE, PAT_STRIPES, 0xf2f2f0, 0xf4d23c, LEGS_KNEES, PAT_PLAIN, 0x1c2c58, HEAD_BEANIE, 0xf2f2f0, 4, 3, 4, 3, SP_SLOWSILVER, SP_SLOWSILVER}},
    {"Sanne", {TOP_PUFFER, PAT_PLAIN, 0x1d2c52, 0xf2f2f0, LEGS_BIB, PAT_PLAIN, 0x2458b0, HEAD_HELMET, 0x1c2c58, 2, 1, 2, 2, SP_SLOWPRO, SP_SLOWPRO}},
    {"Arjun", {TOP_SHELL, PAT_TOPO, 0xd4a52a, 0xf2e8c0, LEGS_CARGO, PAT_PLAIN, 0x6a5008, HEAD_TWOTONE, 0x3a1a70, 6, 4, 5, 6, SP_VOLCALM, SP_VOLCALM}},
    {"Olek", {TOP_ANORAK, PAT_CAMO, 0x2e3618, 0x8a7a50, LEGS_KNEES, PAT_PLAIN, 0x3c4020, HEAD_HOOD, 0, 0, 2, 0, 4, SP_WOBBLERONE, SP_HOWDI}},
    {"Ghost", {TOP_HOODIE, PAT_PLAIN, 0xbcd8ee, 0xf2f8ff, LEGS_SLIM, PAT_PLAIN, 0x9ab8d8, HEAD_HOOD, 0, 4, 1, 2, 1, -1, -1}},
    {"Maren", {TOP_PUFFER, PAT_PATCH, 0xc22030, 0xe8b020, LEGS_SLIM, PAT_PLAIN, 0xe8b020, HEAD_STRIPES, 0xc22030, 2, 5, 3, 1, SP_LOBSTER, SP_SKIDONT}},
};
static const int NNAMED = (int)(sizeof NAMED / sizeof *NAMED);
static const Outfit* namedOutfit(const char* name) {
    for (const Named& n : NAMED)
        if (!std::strcmp(n.name, name))
            return &n.o;
    return nullptr;
}

// ---------------------------------------------------------------- the player's own changes: 0 is as the outfit has it
enum { PC_TOP, PC_LEGS, PC_HEAD, PC_GOGGLES, PC_BOOTS, PC_GLOVES, PC_BAG, PC_SPONSOR, PC_STICKER, PC_GRAPHIC, NPIECE };
static const char* const PIECE_NAMES[NPIECE] = {"Top", "Trousers", "Head", "Goggles", "Boots", "Gloves", "Bag", "Clothes logo", "Board stickers", "Board graphic"};
static const char* const PIECE_KEYS[NPIECE - 1] = {"wearTop", "wearLegs", "wearHead", "wearGoggles", "wearBoots", "wearGloves", "wearBag", "wearSponsor", "wearSticker"};
static int pieceCount(int p) { // how many choices, "as the outfit" among them
    const int n[NPIECE] = {NTOPS + 1, NLEGITEMS + 1, NHEADS + 1, NGOGGLE + 1, NBOOTS + 1, NGLOVES + 1, NBAGS + 1, NSPONSOR + 2, NSPONSOR + 2, NGRAPHIC};
    return n[std::clamp(p, 0, NPIECE - 1)];
}
static void pieceNeed(int p, int v, int& need, int& count) {
    need = J_FREE, count = 0;
    if (p > PC_BAG || v <= 0 || v >= pieceCount(p))
        return;
    const int i = v - 1;
    auto of = [&](int n, int c) { need = n, count = c; };
    switch (p) {
    case PC_TOP: of(TOPS[i].need, TOPS[i].count); break;
    case PC_LEGS: of(LEGS[i].need, LEGS[i].count); break;
    case PC_HEAD: of(HEADS[i].need, HEADS[i].count); break;
    case PC_GOGGLES: of(GOGGLES[i].need, GOGGLES[i].count); break;
    case PC_BOOTS: of(BOOTITEMS[i].need, BOOTITEMS[i].count); break;
    case PC_GLOVES: of(GLOVES[i].need, GLOVES[i].count); break;
    case PC_BAG: of(BAGS[i].need, BAGS[i].count); break;
    }
}
static bool pieceOpen(const Tally& t, int p, int v) {
    int need, count;
    pieceNeed(p, v, need, count);
    return v >= 0 && v < pieceCount(p) && t.has(need, count);
}
static std::string pieceName(int p, int v) {
    if (p == PC_GRAPHIC)
        return GRAPHIC_NAMES[std::clamp(v, 0, NGRAPHIC - 1)];
    if (v <= 0 || v >= pieceCount(p))
        return "As the outfit";
    const int i = v - 1;
    switch (p) {
    case PC_TOP: return TOPS[i].name;
    case PC_LEGS: return LEGS[i].name;
    case PC_HEAD: return HEADS[i].name;
    case PC_GOGGLES: return GOGGLES[i].name;
    case PC_BOOTS: return BOOTITEMS[i].name;
    case PC_GLOVES: return GLOVES[i].name;
    case PC_BAG: return BAGS[i].name;
    }
    return i == 0 ? "None" : SPONSORS[i - 1].name;
}
struct Pieces {
    int v[PC_GRAPHIC] = {};
    int graphic[8] = {}; // board by board
    void load(const ReadInt& read) {
        for (int p = 0; p < PC_GRAPHIC; p++) {
            const int n = read(PIECE_KEYS[p], 0);
            v[p] = n >= 0 && n < pieceCount(p) ? n : 0;
        }
        for (int b = 0; b < 8; b++) {
            const int n = read("graphic" + std::to_string(b), 0);
            graphic[b] = n >= 0 && n < NGRAPHIC ? n : 0;
        }
    }
    void save(const WriteInt& write) const {
        for (int p = 0; p < PC_GRAPHIC; p++)
            write(PIECE_KEYS[p], v[p]);
        for (int b = 0; b < 8; b++)
            write("graphic" + std::to_string(b), graphic[b]);
    }
};

// ---------------------------------------------------------------- dressed: everything settled, and packed for the GPU
struct Dress {
    int top, pat, legs, legPat, head, glove, boot, bag, sponsor, sticker, graphic;
    uint32_t topSecond, topThird, legSecond, headSecond, lens, frame, bootMain, bootTrim, gloveMain, glovePalm, bagMain, bagSecond;
    Suit suit;     // linear: jacket, trousers, helmet
    bool goldBase; // the board's plain base left golden
};
static F4 linearRGB(uint32_t c) {
    auto f = [](uint32_t v) { return std::pow((v & 255) / 255.f, 2.2f); };
    return {f(c >> 16), f(c >> 8), f(c), 1};
}
static const Suit ORANGE_SUIT = {{.70f, .130f, .022f, 1}, {.040f, .041f, .046f, 1}, {.030f, .031f, .034f, 1}}; // the colours the shader had before there was a choice
static Dress dressed(const Outfit& o, const Suit& base) {
    const bool orange = base.jacket.w == 0;
    Dress d;
    d.top = o.top, d.pat = o.pat, d.topSecond = o.second, d.topThird = o.third;
    d.legs = o.legs, d.legPat = o.legPat, d.legSecond = o.legSecond;
    d.head = o.head, d.headSecond = o.headSecond;
    const GoggleItem& g = GOGGLES[o.goggle];
    d.lens = g.lens, d.frame = g.frame;
    const BootItem& b = BOOTITEMS[o.boots];
    d.boot = b.style, d.bootMain = b.main, d.bootTrim = b.trim;
    const GloveItem& h = GLOVES[o.gloves];
    d.glove = h.style, d.gloveMain = h.main, d.glovePalm = h.palm;
    const BagItem& k = BAGS[o.bag];
    d.bag = k.style, d.bagMain = k.main, d.bagSecond = k.second;
    d.sponsor = o.sponsor, d.sticker = o.sticker, d.graphic = 0;
    d.suit = orange ? ORANGE_SUIT : base;
    d.goldBase = orange;
    return d;
}
// the outfit with the player's own changes over it
static Dress dressed(const Outfit& o, const Suit& base, const Pieces& p) {
    Dress d = dressed(o, base);
    auto at = [&](int k) { return p.v[k] > 0 && p.v[k] < pieceCount(k) ? p.v[k] - 1 : -1; };
    if (int i = at(PC_TOP); i >= 0) {
        const TopItem& t = TOPS[i];
        d.top = t.style, d.pat = t.pat, d.suit.jacket = linearRGB(t.main), d.topSecond = t.second, d.topThird = t.third;
    }
    if (int i = at(PC_LEGS); i >= 0) {
        const LegItem& t = LEGS[i];
        d.legs = t.style, d.legPat = t.pat, d.suit.pants = linearRGB(t.main), d.legSecond = t.second;
    }
    if (int i = at(PC_HEAD); i >= 0) {
        const HeadItem& t = HEADS[i];
        d.head = t.style;
        if (t.style != HEAD_HOOD)
            d.suit.helmet = linearRGB(t.main), d.headSecond = t.second;
    }
    if (int i = at(PC_GOGGLES); i >= 0)
        d.lens = GOGGLES[i].lens, d.frame = GOGGLES[i].frame;
    if (int i = at(PC_BOOTS); i >= 0)
        d.boot = BOOTITEMS[i].style, d.bootMain = BOOTITEMS[i].main, d.bootTrim = BOOTITEMS[i].trim;
    if (int i = at(PC_GLOVES); i >= 0)
        d.glove = GLOVES[i].style, d.gloveMain = GLOVES[i].main, d.glovePalm = GLOVES[i].palm;
    if (int i = at(PC_BAG); i >= 0)
        d.bag = BAGS[i].style, d.bagMain = BAGS[i].main, d.bagSecond = BAGS[i].second;
    if (int i = at(PC_SPONSOR); i >= 0)
        d.sponsor = i - 1;
    if (int i = at(PC_STICKER); i >= 0)
        d.sticker = i - 1;
    return d;
}
struct Worn {
    Suit suit{}; // all zero with wear[3].w zero: the figure as it was first made
    F4 wear[4] = {};
    Cut cut;
};
static Worn pack(const Dress& d) {
    Worn w;
    w.suit = d.suit;
    w.suit.jacket.w = w.suit.pants.w = w.suit.helmet.w = 1;
    w.cut = {d.top, d.legs, d.head, d.bag};
    const uint32_t a = (uint32_t)(d.top | d.pat << 3 | d.legs << 6 | d.legPat << 8 | d.head << 11 | d.glove << 14 | d.bag << 16 | d.boot << 19),
                   b = (uint32_t)((d.sponsor + 1) | (d.sticker + 1) << 5 | d.graphic << 10);
    // each number is a whole one under 2^24, which a float holds exactly
    w.wear[0] = {(float)d.topSecond, (float)d.topThird, (float)d.legSecond, (float)a};
    w.wear[1] = {(float)d.lens, (float)d.frame, (float)d.headSecond, (float)b};
    w.wear[2] = {(float)d.bootMain, (float)d.bootTrim, (float)d.gloveMain, (float)d.glovePalm};
    w.wear[3] = {(float)d.bagMain, (float)d.bagSecond, d.goldBase ? 1.f : 0.f, 1};
    return w;
}
