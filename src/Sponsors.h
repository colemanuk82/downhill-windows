// DOWNHILL - the firms that pay for all this. Every one of them is made up, with its own name, colours and mark (windows/Ads.h draws
// them). None is connected with, or endorsed by, any real company. One list, used by the boards, ramps, races, clothes and menus.
#pragma once
#include <cstdint>
#include <string>

struct Sponsor {
    const char *name, *sells, *line; // as it is written on a board, what they make, and what they say about it
    const char *race;                // the race they put their name to
    float face[3], ink[3], third[3]; // the board, its lettering and a second colour, as seen on the page (sRGB)
};
enum SponsorId { SP_SOUTHFACE, SP_PINKCOW, SP_BLURTON, SP_LOBSTER, SP_SLOWPRO, SP_SOAKLEY, SP_SLOWSILVER, SP_CARAVANS,
                 SP_SALMONE, SP_FLATAGONIA, SP_SKIDONT, SP_WOBBLERONE, SP_ROLAX, SP_NOTAYETI, SP_VOLCALM, SP_HOWDI, NSPONSOR };
static const Sponsor SPONSORS[NSPONSOR] = {
    {"SOUTH FACE", "Outerwear", "The warm side of the mountain", "South Face Sundowner", {.96f, .55f, .16f}, {.18f, .10f, .22f}, {1.f, .88f, .60f}},
    {"PINK COW", "Energy drink", "Moo juice for big air", "Pink Cow Stampede", {.68f, .93f, .84f}, {.83f, .16f, .45f}, {1.f, .66f, .78f}},
    {"BLURTON", "Boards", "Ride first. Shout later.", "Blurton Shout Out", {.40f, .20f, .62f}, {1.f, .90f, .25f}, {.98f, .97f, .94f}},
    {"LOBSTER", "Energy drink", "Grab a claw", "Lobster Pinch", {.07f, .13f, .30f}, {1.f, .45f, .36f}, {.98f, .93f, .86f}},
    {"SLOWPRO", "Cameras", "Every fall, forever", "SlowPro Highlights", {.95f, .94f, .88f}, {.20f, .42f, .24f}, {.86f, .56f, .20f}},
    {"SOAKLEY", "Goggles", "Now with more fog", "Soakley Whiteout", {.12f, .52f, .66f}, {.96f, .98f, 1.f}, {.62f, .87f, .94f}},
    {"SLOWSILVER", "Clothing", "Get there eventually", "Slowsilver Sprint", {.79f, .81f, .84f}, {.26f, .20f, .44f}, {.98f, .74f, .30f}},
    {"CARAVANS", "Boots", "A home for your feet", "Caravans Convoy", {.98f, .90f, .72f}, {.14f, .42f, .44f}, {.90f, .38f, .24f}},
    {"SALMONE", "Bindings", "Always upstream", "Salmone Upstream", {.98f, .60f, .50f}, {.10f, .20f, .32f}, {.99f, .93f, .88f}},
    {"FLATAGONIA", "Trousers", "Made for gentle hills", "Flatagonia Vertical", {.55f, .74f, .40f}, {.13f, .22f, .14f}, {.97f, .94f, .80f}},
    {"SKIDON'T", "Snowmobiles", "Mostly stops", "Skidon't Derby", {.98f, .82f, .12f}, {.12f, .12f, .13f}, {.86f, .20f, .14f}},
    {"WOBBLERONE", "Chocolate", "Mind the peaks", "Wobblerone Peaks Cup", {.36f, .19f, .13f}, {.98f, .86f, .62f}, {.30f, .72f, .70f}},
    {"ROLAX", "Watches", "Roughly on time", "Rolax Late Classic", {.16f, .20f, .22f}, {.93f, .78f, .56f}, {.80f, .36f, .30f}},
    {"NOT A YETI", "Cool boxes", "Please stop asking", "Not A Yeti Invitational", {.45f, .66f, .90f}, {.10f, .14f, .30f}, {.98f, .99f, 1.f}},
    {"VOLCALM", "Clothing", "Cool under pressure", "Volcalm Eruption", {.22f, .24f, .27f}, {.98f, .62f, .52f}, {.62f, .80f, .74f}},
    {"HOWDI", "Cars", "Handles like a pony", "Howdi Rodeo", {.74f, .26f, .18f}, {.99f, .93f, .80f}, {.28f, .16f, .12f}},
};
// What the picture of all their artwork holds (M_AD: var = the code / 255, uv across it with v down)
enum { AD_WIDE = 0,   // + sponsor: a whole board, 4 to 1
       AD_MARK = 16,  // the mark alone, square, clear round it
       AD_WORD = 32,  // the name alone, 4 to 1, clear round it
       AD_RACE = 48,  // a race banner, 8 to 1: mark, race name, mark
       AD_SHAPE = 64, // a board cut to the firm's own outline, 4 to 1, clear round it: no square board behind it
       AD_POSTER = 80, // square: the mark over the name
       NAD = 96 };

// Who puts their name to a mountain: most of its boards are theirs, and its race is named for them. Ours are dealt out by hand so
// that neighbours in the list differ and every firm gets one; a mountain added later is dealt by its name. Nothing of it is saved
static int titleSponsor(const std::string& id) {
    static const struct {
        const char* id;
        int firm;
    } OURS[] = {{"halden", SP_SOUTHFACE},    {"bruson", SP_PINKCOW},       {"amberwood", SP_LOBSTER},     {"saasblue", SP_SOAKLEY},
                {"moonpipe", SP_BLURTON},    {"grindelwald", SP_WOBBLERONE}, {"skyhook", SP_SLOWPRO},     {"zermatt", SP_ROLAX},
                {"scrapyard", SP_SKIDONT},   {"lantern", SP_CARAVANS},     {"ladole", SP_FLATAGONIA},     {"saasblack", SP_NOTAYETI},
                {"gulch", SP_VOLCALM},       {"larkface", SP_SALMONE},     {"longfall", SP_HOWDI},        {"longfall2", SP_SLOWSILVER},
                {"longfall3", SP_PINKCOW},   {"cedarchute", SP_SLOWSILVER}, {"cedarladder", SP_BLURTON},  {"chamoisstair", SP_WOBBLERONE},
                {"larchbends", SP_LOBSTER},  {"longnight", SP_NOTAYETI},   {"powderbirch", SP_SOUTHFACE}, {"ravenspines", SP_VOLCALM},
                {"schistribs", SP_HOWDI}};
    for (auto& o : OURS)
        if (id == o.id)
            return o.firm;
    uint32_t h = 2166136261u;
    for (char c : id)
        h = (h ^ (uint32_t)(unsigned char)c) * 16777619u;
    return (int)(h % NSPONSOR);
}
static const char* raceName(const std::string& id) { return SPONSORS[titleSponsor(id)].race; }
