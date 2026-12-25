// DOWNHILL - the air over an open mountain. Camera drones: now and then one comes in beside the rider, hangs off to one side for a
// while and goes on again; two more hang over the gorge and the village. Machines too: a patrol snowmobile beside a run, parked
// snowmobiles at the camps, the harbour and the mine, a white and blue helicopter that comes up the valley and circles once, and a
// parked one whose rotor turns up now and then and blows snow. Only CO.open plans any of it (planLife calls planAir, which does
// nothing elsewhere), so every other map is planned, drawn and played as before. Included by Life.h after Dressing.h; the shapes are
// LifeB pieces drawn through Life's put(), which culls them.
#pragma once

static const float kDroneScale = 1.5f; // the drone's shapes, as drawn, against the 0.6 m they are built to
static const double kFlyTime = 58, kFlyCycle = 90; // a helicopter's flight takes this long; one starts every 90 s, give or take 15

struct AirDrone {
    V3 p{};                                 // centre of the body
    float yaw = 0, pitch = 0, roll = 0, rotor = 0;
    bool hover = false, on = false, leaving = false;
    float side = 1, lat = 10, ahead = 4, up = 5; // its place beside the rider: off to one side, ahead, above
    double until = 0;                       // when it starts to go
    double came = -1e9;                     // when it last came in
    V3 base{};                              // a hovering one: the middle of its drift
    float seed = 0;
};
struct AirPick {
    float z;
    bool feature; // a gorge or a big jump
};
// a snowmobile: parked where it stands, or patrolling up and down beside a run
struct AirSnow {
    V3 p{};                       // parked: its place on the snow
    float yaw = 0, pitch = 0, roll = 0, seed = 0;
    bool patrol = false;
    int run = 0;                  // patrol: the way it keeps beside
    float side = 1;               // patrol: which side of that way
    float out = 4.6f;             // patrol: how far its centre is out from the way's edge, 4.6 m or more
    float za = 0, zb = 0;         // patrol: the stretch, from za (up the hill) to zb (down it)
    float v = 9;                  // patrol: metres a second, 27 to 36 km/h
};
// a helicopter: one that comes up the valley and circles once, or one parked with its rotor turning now and then
struct AirCopter {
    bool fly = true;
    V3 p{};                       // parked: where its body is
    float yaw = 0, pitch = 0, roll = 0, seed = 0;
    V3 e{}, c{}, x{}, p0{};       // flying: in from e, round c once at radius r from p0, out to x
    float r = 90, l1 = 0, l2 = 0, l3 = 0;
    double cycle = 70, cycleOff = 0; // parked: how often its rotor is turned up, and where in that cycle it starts
};
struct AirPose {
    V3 p{};
    float yaw = 0, pitch = 0, roll = 0;
    bool moving = false;
};
struct AirPlan {
    std::vector<AirDrone> d;   // the hovering ones first, then the one that comes in on a rider (always last)
    std::vector<AirPick> picks; // in order along the run
    std::vector<size_t> plain, feat; // the picks that are, and are not, features
    size_t nextPick = 0;
    int useIdx = -1;            // the one pick this ride may use: one ride in three, most often a gorge or a big jump, or -1
    uint rides = 0, rideSeed = 0;
    float lastZ = 1e9f;
    double lastCame = -1e9;
    V3 shot{};                  // where the rider's drone was last drawn: for the tests
    bool shotOn = false;
    std::vector<AirSnow> snow;  // snowmobiles, patrolling or parked
    std::vector<AirCopter> copt; // helicopters
};

// the turn the shader makes for a pose: roll, then pitch, then yaw (Shaders.metal lifeTurn)
static V3 airTurn(V3 v, float yaw, float pitch, float roll) {
    float c = std::cos(roll), s = std::sin(roll);
    v = v3(v.x * c - v.y * s, v.x * s + v.y * c, v.z);
    c = std::cos(pitch);
    s = std::sin(pitch);
    v = v3(v.x, v.y * c + v.z * s, v.z * c - v.y * s);
    c = std::cos(yaw);
    s = std::sin(yaw);
    return v3(v.x * c + v.z * s, v.y, v.z * c - v.x * s);
}

// ---------------------------------------------------------------- the shapes, built about their own centres
static void droneMesh(Mesh& m) { // 0.6 m across, dark, forward along +z
    LifeB b{m};
    b.cube(0, 0, 0, .075f, .028f, .09f, PT_BLACK);       // the body
    b.cube(0, .035f, .04f, .05f, .022f, .035f, PT_SLATE); // the battery, a little forward and up
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            const V3 r = v3(sx * .21f, .045f, sz * .21f);
            b.rod(v3(0, .0f, 0), r, .012f, .012f, 5, PT_SLATE);      // arm
            b.cube(r.x, r.y - .02f, r.z, .035f, .02f, .035f, PT_BLACK); // motor
        }
    for (int sx = -1; sx <= 1; sx += 2) { // skids, on their struts
        b.rod(v3(sx * .12f, -.13f, -.14f), v3(sx * .12f, -.13f, .14f), .009f, .009f, 4, PT_SLATE);
        for (float z : {-.06f, .06f})
            b.rod(v3(sx * .05f, -.02f, z), v3(sx * .12f, -.13f, z), .007f, .007f, 4, PT_SLATE);
    }
    b.rod(v3(0, -.02f, .07f), v3(0, -.11f, .08f), .012f, .012f, 5, PT_SLATE); // the gimbal's stalk
}
// A blur of thin blades at spread angles, so that a turning rotor is seen through: from r0 to r1 out, half a width w, at height y
static void airSlivers(LifeB& b, float y, float r0, float r1, float w, int n, int col) {
    for (int i = 0; i < n; i++) {
        const float a = PI * ((float)i + .5f) / (float)n; // across the hub, so each is two
        const V3 d = v3(std::cos(a), 0, std::sin(a)), c = v3(-d.z, 0, d.x);
        for (float s : {-1.f, 1.f})
            b.box(v3(0, y, 0) + d * (s * .5f * (r0 + r1)), d * (.5f * (r1 - r0)), v3(0, .002f, 0), c * w, col);
    }
}
static void droneRotorMesh(Mesh& m) { // a rotor centred on its own origin, turning about it: LA_ROTOR with the phase as the angle
    LifeB b{m};
    b.begin();
    b.cube(0, .012f, 0, .125f, .003f, .011f, PT_BLACK); // the two blades
    airSlivers(b, .012f, .02f, .125f, .0025f, 4, PT_SLATE);
    b.cube(0, .012f, 0, .014f, .008f, .014f, PT_SLATE); // the hub
    b.end(LA_ROTOR, 0, 0);
}
static void droneCamMesh(Mesh& m) { // the camera ball on its gimbal: its origin is the ball, the lens looks along +z
    LifeB b{m};
    b.ball(v3(0, 0, 0), .045f, PT_BLACK);
    b.rod(v3(0, 0, .02f), v3(0, 0, .10f), .03f, .026f, 6, PT_SLATE);
    b.ball(v3(0, 0, .11f), .02f, PT_NAVY);
}
static void droneLampMesh(Mesh& m, int col) { // a navigation lamp: a ball 16 mm across, before the drone's scale
    LifeB b{m};
    b.ball(v3(0, 0, 0), .008f, col);
}
// about 3 m long, forward along +z, on the snow at y = 0: two skis, a tracked rear, a red cowl, a windscreen, a seat and bars,
// and on the patrol's a rider in red with a white helmet
static void snowmoMesh(Mesh& m, bool rider) {
    LifeB b{m};
    for (float s : {-1.f, 1.f}) {
        const float x = s * .46f;
        b.cube(x, .1f, .98f, .075f, .065f, .52f, PT_SLATE); // the ski, deep enough that the drifts drawn near the camera do not bury it
        b.box(v3(x, .18f, 1.6f), v3(.075f, 0, 0), v3(0, .022f, -.014f), v3(0, .07f, .11f), PT_SLATE); // its tip turned up
        b.rod(v3(x, .15f, .9f), v3(x, .28f, .92f), .035f, .03f, 5, PT_BLACK);                        // the spindle
        b.rod(v3(x, .28f, .92f), v3(s * .2f, .52f, .82f), .03f, .03f, 5, PT_BLACK);                  // and the two arms that hold it
        b.rod(v3(x, .22f, .92f), v3(s * .2f, .3f, .7f), .025f, .025f, 4, PT_BLACK);
        b.cube(s * .37f, .3f, -.3f, .09f, .02f, .55f, PT_SLATE); // the running board
        b.cube(s * .29f, .38f, -.75f, .015f, .09f, .72f, PT_RED); // the side of the tunnel
    }
    // the track: a long belt round two wheels, with its lugs
    b.cube(0, .2f, -.82f, .25f, .17f, .52f, PT_BLACK);
    for (float z : {-1.34f, -.3f})
        b.drum(v3(-.25f, .2f, z), v3(.25f, .2f, z), .18f, 10, PT_BLACK);
    for (float z = -1.32f; z < -.26f; z += .13f) {
        b.cube(0, .385f, z, .26f, .012f, .02f, PT_SLATE);
        b.cube(0, .016f, z, .26f, .016f, .02f, PT_SLATE);
    }
    b.cube(0, .46f, -.8f, .3f, .05f, .72f, PT_RED);   // the top of the tunnel
    b.cube(0, .44f, .18f, .27f, .13f, .36f, PT_BLACK); // the engine's side panels
    b.cube(0, .55f, .7f, .31f, .17f, .36f, PT_RED);    // the cowl
    b.box(v3(0, .5f, 1.16f), v3(.25f, 0, 0), v3(0, .11f, -.02f), v3(0, -.09f, .2f), PT_RED); // its nose, sloping down
    b.box(v3(0, .76f, .6f), v3(.24f, 0, 0), v3(0, .05f, -.01f), v3(0, -.05f, .25f), PT_RED); // the hood above it
    b.box(v3(0, .97f, .46f), v3(.25f, 0, 0), v3(0, .16f, -.11f), v3(0, .009f, .013f), PT_NAVY); // the windscreen, raked back
    b.rod(v3(-.26f, 1.135f, .345f), v3(.26f, 1.135f, .345f), .012f, .012f, 4, PT_BLACK);      // and its rim
    for (float s : {-1.f, 1.f})
        b.rod(v3(s * .26f, .81f, .57f), v3(s * .26f, 1.135f, .345f), .012f, .012f, 4, PT_BLACK);
    b.cube(0, .63f, -.55f, .17f, .12f, .55f, PT_BLACK); // the seat
    b.cube(0, .72f, -1.14f, .17f, .12f, .06f, PT_BLACK); // its backrest
    b.rod(v3(-.3f, .56f, -1.5f), v3(.3f, .56f, -1.5f), .022f, .022f, 5, PT_SLATE); // the rear rail
    for (float s : {-1.f, 1.f})
        b.rod(v3(s * .28f, .5f, -1.2f), v3(s * .28f, .56f, -1.5f), .022f, .022f, 5, PT_SLATE);
    b.rod(v3(0, .7f, .32f), v3(0, .99f, .2f), .045f, .04f, 6, PT_BLACK);            // the steering post
    b.rod(v3(-.36f, 1.01f, .17f), v3(.36f, 1.01f, .17f), .022f, .022f, 5, PT_SLATE); // the bars
    for (float s : {-1.f, 1.f})
        b.rod(v3(s * .28f, 1.01f, .17f), v3(s * .42f, 1.01f, .17f), .032f, .032f, 6, PT_BLACK);
    b.cube(0, .56f, 1.33f, .11f, .045f, .03f, PT_LAMP);      // the headlight
    b.cube(0, .47f, -1.54f, .1f, .035f, .02f, PT_REDLAMP); // the tail light
    if (!rider)
        return;
    b.body({v3(0, .76f, -.46f), v3(0, 1.02f, -.38f), v3(0, 1.3f, -.24f), v3(0, 1.4f, -.2f)}, {.17f, .19f, .22f, .09f}, 9, PT_RED); // jacket
    for (float s : {-1.f, 1.f}) {
        b.rod(v3(s * .13f, .8f, -.48f), v3(s * .27f, .74f, -.02f), .1f, .085f, 7, PT_NAVY); // thigh
        b.rod(v3(s * .27f, .74f, -.02f), v3(s * .36f, .39f, .12f), .08f, .065f, 7, PT_NAVY); // shin
        b.cube(s * .37f, .37f, .17f, .075f, .06f, .14f, PT_BLACK);                        // boot
        b.body({v3(s * .2f, 1.3f, -.24f), v3(s * .34f, 1.1f, -.08f), v3(s * .34f, 1.02f, .15f)}, {.085f, .06f, .048f}, 7, PT_RED);
        b.ball(v3(s * .34f, 1.02f, .17f), .06f, PT_BLACK); // glove
    }
    b.ball(v3(0, 1.55f, -.16f), .17f, PT_WHITE);        // the helmet
    b.cube(0, 1.56f, -.005f, .12f, .048f, .03f, PT_BLACK); // its visor
}
// a light helicopter, forward along +z, skids 1.62 below its centre: cabin with windows, tail boom, fin, the tail rotor on its own
// hub at the boom's end. Its own shape, so that the helicopter of the drop maps (Life.h heliMesh) stays as it is
static void airHeliRotors(Mesh& m) { // the blades, apart from the rest: a parked one's body stands still and only these are posed
    LifeB b{m};
    b.begin();
    b.cube(.3f, .42f, -5.45f, .014f, .78f, .06f, PT_BLACK);
    b.cube(.3f, .42f, -5.45f, .014f, .06f, .78f, PT_BLACK);
    b.end(LA_TAILROTOR, .42f, -5.45f);
    b.begin();
    b.cube(0, 1.38f, 0, 5.1f, .018f, .11f, PT_BLACK);
    b.cube(0, 1.38f, 0, .11f, .018f, 5.1f, PT_BLACK);
    b.end(LA_ROTOR, 1.38f, 0);
}
static void airHeliMesh(Mesh& m, int body, int boom) {
    LifeB b{m};
    const std::vector<V3> spine = {v3(0, .05f, -1.6f), v3(0, -.05f, -.9f), v3(0, -.1f, 0), v3(0, -.12f, .9f), v3(0, -.22f, 1.55f), v3(0, -.38f, 2.15f)};
    b.body(spine, {.42f, .9f, 1.04f, 1.0f, .72f, .14f}, 14, body);
    // the glazing: a great rounded screen over the nose, standing just proud of the skin
    b.body({v3(0, .1f, .75f), v3(0, .07f, 1.3f), v3(0, -.05f, 1.8f), v3(0, -.25f, 2.12f)}, {.8f, .76f, .5f, .1f}, 14, PT_NAVY);
    b.rod(v3(0, .9f, .72f), v3(0, .4f, 1.83f), .035f, .035f, 5, body); // the post down the middle of it
    for (float s : {-1.f, 1.f}) {
        for (int w = 0; w < 2; w++) { // two side windows in frames, on each side
            const float z = w ? .36f : -.44f, x = w ? .97f : .935f; // flat on the round of the cabin
            b.box(v3(s * x, .25f, z), v3(s * .032f, .011f, 0), v3(-s * .078f, .226f, 0), v3(0, 0, .31f), PT_NAVY);
        }
        b.box(v3(s * .99f, -.32f, -.02f), v3(s * .03f, 0, 0), v3(0, .06f, 0), v3(0, 0, .95f), PT_WHITE == body ? PT_NAVY : PT_WHITE); // the stripe
        b.box(v3(s * 1.04f, -.1f, .76f), v3(s * .02f, 0, 0), v3(0, .025f, 0), v3(0, 0, .07f), PT_BLACK); // the door's handle
        b.rod(v3(s * .95f, -1.55f, -1.2f), v3(s * .95f, -1.55f, 1.6f), .07f, .07f, 6, PT_SLATE);          // the skid
        b.rod(v3(s * .95f, -1.55f, 1.6f), v3(s * .95f, -1.36f, 1.95f), .07f, .06f, 6, PT_SLATE);          // turned up in front
        for (float z : {-.6f, .7f})
            b.rod(v3(s * .95f, -1.55f, z), v3(s * .55f, -.82f, z * .85f), .055f, .055f, 5, PT_SLATE);
        b.cube(s * .5f, .39f, -4.3f, .48f, .03f, .2f, boom); // the tailplane
        b.cube(s * .98f, .39f, -4.34f, .03f, .26f, .2f, boom);
    }
    b.body({v3(0, .5f, -1.0f), v3(0, .88f, -.6f), v3(0, .92f, .35f), v3(0, .7f, .8f)}, {.2f, .42f, .4f, .15f}, 10, body); // the engine's hood
    b.rod(v3(0, .7f, -1.0f), v3(0, .76f, -1.35f), .13f, .11f, 8, PT_BLACK);                                              // exhaust
    b.rod(v3(0, .12f, -1.4f), v3(0, .42f, -5.45f), .34f, .12f, 9, boom);
    b.box(v3(0, 1.02f, -5.62f), v3(.045f, 0, 0), v3(0, .66f, -.24f), v3(0, 0, .28f), PT_WHITE == body ? PT_NAVY : PT_WHITE); // the fin, swept
    b.box(v3(0, -.03f, -5.45f), v3(.035f, 0, 0), v3(0, .36f, .09f), v3(0, 0, .17f), body);                                  // and under the boom
    b.drum(v3(-.1f, .42f, -5.45f), v3(.3f, .42f, -5.45f), .1f, 8, PT_SLATE); // the tail rotor's gearbox and hub
    b.rod(v3(0, .9f, 0), v3(0, 1.36f, 0), .1f, .07f, 8, PT_SLATE); // the mast
    b.drum(v3(0, 1.33f, 0), v3(0, 1.44f, 0), .2f, 10, PT_SLATE);
    b.cube(0, -1.13f, .2f, .12f, .06f, .12f, PT_BEACON);
}
static void heliDiscMesh(Mesh& m) { // the blur of the rotors at speed, in the helicopter's own frame: thin blades at spread angles
    LifeB b{m};
    b.begin();
    for (int q = 0; q < 4; q++) // behind each blade, three more, thinner the further round: the smear of a turning rotor
        for (int i = 1; i <= 3; i++) {
            const float a = .5f * PI * (float)q - .13f * (float)i;
            const V3 d = v3(std::sin(a), 0, std::cos(a));
            b.box(v3(0, 1.38f, 0) + d * 2.8f, d * 2.3f, v3(0, .002f, 0), v3(-d.z, 0, d.x) * (.05f - .013f * (float)i), PT_SLATE);
        }
    b.end(LA_ROTOR, 1.38f, 0);
    b.begin();
    for (int i = 0; i < 6; i++) { // the tail's, in its own plane
        const float a = PI * ((float)i + .5f) / 6;
        const V3 d = v3(0, std::cos(a), std::sin(a));
        b.box(v3(.3f, .42f, -5.45f), v3(.003f, 0, 0), d * .76f, v3(0, -d.z, d.y) * .008f, PT_STEEL);
    }
    b.end(LA_TAILROTOR, .42f, -5.45f);
}
static void heliLightMesh(Mesh& m) { // the two lights that blink: red on top of the mast, white on the tail fin
    LifeB b{m};
    b.ball(v3(0, 1.49f, 0), .06f, PT_REDLAMP);
    b.ball(v3(0, 1.72f, -5.72f), .055f, PT_LAMP);
}

// What never moves is laid into the standing geometry (LM_STATIC) where it is, as the lift's towers are: drawn by chunks, and in the
// sun's still map, so that it throws a shadow on the snow. A mesh built about its own centre, posed as lifeTurn would
static V3 airNormal(uint32_t a) { // oct() undone
    float x = (float)(int16_t)(a & 0xffffu) / 32767.f, y = (float)(int16_t)(a >> 16) / 32767.f;
    const float z = 1 - std::fabs(x) - std::fabs(y);
    if (z < 0) {
        const float ox = x;
        x = (1 - std::fabs(y)) * (x >= 0 ? 1.f : -1.f);
        y = (1 - std::fabs(ox)) * (y >= 0 ? 1.f : -1.f);
    }
    return norm(v3(x, y, z));
}
static void airStand(Life& L, const Mesh& part, V3 p, float yaw, float pitch, float roll, float rad) {
    Mesh& m = L.mesh[LM_STATIC];
    const uint32_t base = (uint32_t)m.v.size(), from = (uint32_t)m.i.size();
    for (MV q : part.v) {
        const V3 at = p + airTurn(v3(q.p[0], q.p[1], q.p[2]), yaw, pitch, roll);
        q.p[0] = at.x, q.p[1] = at.y, q.p[2] = at.z;
        q.n = oct(airTurn(airNormal(q.n), yaw, pitch, roll));
        m.v.push_back(q);
    }
    for (uint32_t i : part.i)
        m.i.push_back(base + i);
    L.chunks.push_back({from, (uint32_t)(m.i.size() - from), p, rad});
}

// ---------------------------------------------------------------- keeping them in the air
static bool airHangs(const World& W, V3 p) { // over the snow, clear of trunks and rocks, and not in a cave
    if (p.y < W.H(p.x, p.z) + 2.2f || W.inCave(p) > .05f)
        return false;
    if (W.bins.empty())
        return true;
    const int last = (int)W.bins.size() - 1, k0 = std::clamp((int)((p.z + 60) / 8), 0, last);
    for (int k = std::max(0, k0 - 2); k <= std::min(last, k0 + 2); k++)
        for (int i : W.bins[(size_t)k]) {
            const Obst& o = W.obst[(size_t)i];
            if (std::hypot(p.x - o.x, p.z - o.z) < o.r + 1.6f && p.y < o.y + o.h + 1.f)
                return false;
        }
    return true;
}
// out of any trunk or rock it is in, over the roof of a tunnel and up over the snow; each with a few centimetres to spare, so that
// rounding does not leave it just inside. Called after the last thing that moves it
static void airPush(const World& W, V3& p) {
    if (!W.bins.empty()) {
        const int last = (int)W.bins.size() - 1, k0 = std::clamp((int)((p.z + 60) / 8), 0, last);
        for (int pass = 0, moved = 1; pass < 4 && moved; pass++) { // out of one may be into the next
            moved = 0;
            for (int k = std::max(0, k0 - 2); k <= std::min(last, k0 + 2); k++)
                for (int i : W.bins[(size_t)k]) {
                    const Obst& o = W.obst[(size_t)i];
                    float dx = p.x - o.x, dz = p.z - o.z, d = std::hypot(dx, dz);
                    if (d < o.r + 1.6f && p.y < o.y + o.h + 1.f) {
                        if (d < 1e-3f)
                            dx = 1, dz = 0, d = 1;
                        p.x = o.x + dx / d * (o.r + 1.65f);
                        p.z = o.z + dz / d * (o.r + 1.65f);
                        moved = 1;
                    }
                }
        }
    }
    float d;
    if (const int c = W.inCave(p) > .02f ? W.caveAt(p.x, p.z, d) : -1; c >= 0)
        p.y = W.caves[(size_t)c].top(p.z, d) + .5f;
    p.y = mx(p.y, W.H(p.x, p.z) + 2.25f);
}
static void airAside(V3 eye, V3 rider, V3& p) { // never between the camera and the rider: 3.2 m clear of the line from one to the other
    const V3 b = rider + UP * .9f, ab = b - eye;
    const float n2 = dot(ab, ab);
    if (n2 < 1e-4f)
        return;
    const float t = sat(dot(p - eye, ab) / n2), need = 3.2f;
    const V3 q = eye + ab * t, o = p - q;
    const float d = len(o);
    if (d >= need)
        return;
    V3 n = d > 1e-3f ? o * (1 / d) : cross(ab, UP);
    if (len(n) < 1e-3f)
        n = v3(1, 0, 0);
    p = q + norm(n) * need;
}

// ---------------------------------------------------------------- what is drawn
template <class Put> static void airShow(const AirDrone& d, V3 rider, double now, Put put) {
    // the shapes are built at 0.6 m; they are drawn at 1.5 times that, so that a drone reads at 10 m (0.9 m across)
    const float K = kDroneScale;
    const LifePose body{d.p, d.yaw, d.pitch, d.roll, 0, 0, 0};
    put((int)LM_DRONE, body, body, d.seed, K, 1.1f * K, 260.f);
    for (int k = 0; k < 4; k++) { // four rotors, each turning about its own centre
        const V3 o = v3(k & 1 ? .21f : -.21f, .045f, k & 2 ? .21f : -.21f);
        const LifePose r{d.p + airTurn(o * K, d.yaw, d.pitch, d.roll), d.yaw, d.pitch, d.roll, d.rotor, 0, 0};
        put((int)LM_DRONEROT, r, r, d.seed + (float)k, K, .2f * K, 260.f);
    }
    // red under the left front motor and green under the right: small and bright, blinking about once a second
    if (std::fmod(now, 1.0) < .5)
        for (int s = -1; s <= 1; s += 2) {
            const LifePose l{d.p + airTurn(v3(s * .21f, -.006f, .21f) * K, d.yaw, d.pitch, d.roll), 0, 0, 0, 0, 0, 0};
            put(s < 0 ? (int)LM_DRONELAMPRED : (int)LM_DRONELAMPGREEN, l, l, 0, K, .1f * K, 220.f);
        }
    const V3 g = d.p + airTurn(v3(0, -.12f, .08f) * K, d.yaw, d.pitch, d.roll);
    const V3 aim = rider + UP * .9f - g;
    const float h = std::hypot(aim.x, aim.z);
    const LifePose c{g, std::atan2(aim.x, aim.z), std::atan2(aim.y, h), 0, 0, 0, 0}; // the ball looks at the rider
    put((int)LM_DRONECAM, c, c, d.seed, K, .2f * K, 240.f);
}

// ---------------------------------------------------------------- the snow under a machine
static float airCeil(const World& W, float x, float z) { // the highest ground about a point: a helicopter keeps clear of its rim
    float h = W.H(x, z);
    for (float k = -18; k <= 18; k += 36) {
        h = mx(h, W.H(x + k, z));
        h = mx(h, W.H(x, z + k));
    }
    return h;
}
// how a machine lies on the snow: its pitch and roll from the ground under its ends and sides, and the height that sets it there.
// Pitch is positive nose up and roll positive right side up, the way lifeTurn turns a pose
static void airRest(const World& W, V3 c, float yaw, float along, float across, float drop, V3& p, float& pitch, float& roll) {
    const float s = std::sin(yaw), k = std::cos(yaw);
    auto H = [&](float a, float b) { return W.H(c.x + s * a + k * b, c.z + k * a - s * b); }; // a along the heading, b across
    const float hf = (H(along, -across) + H(along, across)) * .5f, hb = (H(-along, -across) + H(-along, across)) * .5f;
    const float hr = (H(along, across) + H(-along, across)) * .5f, hl = (H(along, -across) + H(-along, -across)) * .5f;
    pitch = std::atan2(hf - hb, 2 * along);
    roll = std::atan2(hr - hl, 2 * across);
    p = v3(c.x, (hf + hb) * .5f + drop * std::cos(pitch) * std::cos(roll), c.z);
}
static bool airClearOfRuns(const World& W, float x, float z, float gap) { // at least gap metres off the edge of every way near z
    const Open& O = W.open;
    for (int i = 0; i < (int)O.ways.size(); i++) {
        const auto& w = O.ways[(size_t)i];
        if (z < w.z0 - 30 || z > w.z1 + 30)
            continue;
        if (std::fabs(x - O.x(i, z)) - O.half(i, z) < gap)
            return false;
    }
    return true;
}
// a place a machine may stand: on the mountain, clear of runs, trunks and rocks, the kickers and the gates, and level enough for its footprint
static bool airFree(const World& W, float x, float z, float gap, float slope, float h) {
    if (z < 30 || z > Z_FINISH - 30 || std::fabs(x - W.xc(z)) > CO.side - 30)
        return false;
    if (W.inCave(v3(x, W.H(x, z), z)) > .05f || !sceneryClear(W, x, z, h) || !airClearOfRuns(W, x, z, gap))
        return false;
    for (int i = 0; i < NGATE; i++)
        if (std::fabs(z - W.gates[(size_t)i].z) < 9 && std::fabs(x - W.gates[(size_t)i].x) < 8 + h)
            return false;
    for (auto& k : KICKS)
        if (z > k.z - k.L - 6 && z < k.z + 42 && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + 4 + h)
            return false;
    return std::fabs(W.H(x + h, z) - W.H(x - h, z)) < 2 * h * slope && std::fabs(W.H(x, z + h) - W.H(x, z - h)) < 2 * h * slope;
}
// nobody already standing within so many metres (the finish crowd, those behind the nets, the patrol; Company.h's come later and
// keep off the machines themselves)
static bool airNoFolk(const Life& L, float x, float z, float room) {
    for (const auto& p : L.people)
        if (std::hypot(p.p.x - x, p.p.z - z) < room)
            return false;
    return true;
}
// the first spot found, spiralling out from the middle, that is free and at least apart from every one taken
static bool airSpot(const World& W, float cx, float cz, float rad, float gap, float slope, float h, float apart, const std::vector<V3>& taken, V3& out, const Life& L) {
    for (float r = 0; r <= rad; r += 2.f)
        for (int a = 0; a < (r < 1.f ? 1 : 16); a++) {
            const float th = a * 2 * PI / 16, x = cx + r * std::cos(th), z = cz + r * std::sin(th);
            if (!airFree(W, x, z, gap, slope, h) || !airNoFolk(L, x, z, h + 1.f) || signNear(L, x, z, h + 1.2f)) // 3 m for a snowmobile, 5 for a helicopter
                continue;
            bool near = false;
            for (const V3& t : taken)
                near |= std::hypot(t.x - x, t.z - z) < apart;
            if (near)
                continue;
            out = v3(x, W.H(x, z), z);
            return true;
        }
    return false;
}

// ---------------------------------------------------------------- where the machines are, at a time
// the patrol: up the hill beside its way, stopping a few seconds at each end, always 4.6 m out from its centre line
static AirPose airPatrolAt(const World& W, const AirSnow& m, double t) {
    const Open& O = W.open;
    const float T = (m.zb - m.za) / m.v, S = 8;
    const double C = 2.0 * (T + S);
    const double u = std::fmod(t + m.seed * C, C);
    float z = m.zb;
    bool up = true;
    AirPose a;
    if (u < S)
        z = m.zb, up = true, a.moving = false;
    else if (u < S + T)
        z = m.zb - m.v * (float)(u - S), up = true, a.moving = true;
    else if (u < 2 * S + T)
        z = m.za, up = false, a.moving = false;
    else
        z = m.za + m.v * (float)(u - 2 * S - T), up = false, a.moving = true;
    const float x = O.x(m.run, z) + m.side * (O.half(m.run, z) + m.out);
    const float base = O.yaw(m.run, z); // the way runs down the hill along this heading
    a.yaw = up ? base + PI : base;
    airRest(W, v3(x, 0, z), a.yaw, 1.45f, .4f, 0, a.p, a.pitch, a.roll);
    return a;
}
// the patrol's road is clear: 4 m off every way, and no trunk, rock or cave on it
static bool airPatrolOK(const World& W, const AirSnow& m) {
    const Open& O = W.open;
    for (float z = m.za; z <= m.zb; z += 6) {
        const float x = O.x(m.run, z) + m.side * (O.half(m.run, z) + m.out);
        if (!airClearOfRuns(W, x, z, 4.f) || !sceneryClear(W, x, z, 1.f) || W.inCave(v3(x, W.H(x, z), z)) > .05f)
            return false;
    }
    for (float z = m.za; z <= m.zb && W.life; z += 1)
        if (signNear(*W.life, O.x(m.run, z) + m.side * (O.half(m.run, z) + m.out), z, 2.4f))
            return false;
    return true;
}
// the helicopter that comes up the valley: a time of its start, from the schedule of the day; it is in the air for kFlyTime seconds
static double airFlyStart(double k) { return kFlyCycle * k + 15.0 * (2.0 * u01(hashu((uint)(int)k * 2654435761u + 0x4c4fu)) - 1.0); }
static AirPose airFlyAt(const World& W, const AirCopter& h, double tau) {
    const float total = h.l1 + h.l2 + h.l3, s = std::clamp((float)(tau / kFlyTime) * total, 0.f, total);
    AirPose a;
    if (s < h.l1) { // in, from above the valley
        const float f = s / h.l1;
        a.p = mixv(h.e, h.p0, f);
        const V3 d = h.p0 - h.e;
        a.yaw = std::atan2(d.x, d.z), a.pitch = -.06f;
    } else if (s < h.l1 + h.l2) { // once round, banked
        const float th = std::atan2(h.p0.z - h.c.z, h.p0.x - h.c.x) + (s - h.l1) / h.r;
        a.p = v3(h.c.x + h.r * std::cos(th), 0, h.c.z + h.r * std::sin(th));
        a.yaw = std::atan2(-std::sin(th), std::cos(th)), a.roll = -.25f;
    } else { // on, out and up the valley
        const float f = (s - h.l1 - h.l2) / h.l3;
        a.p = mixv(h.p0, h.x, f);
        const V3 d = h.x - h.p0;
        a.yaw = std::atan2(d.x, d.z), a.pitch = -.06f;
    }
    a.p.y = airCeil(W, a.p.x, a.p.z) + 35; // 35 m over the highest ground about it, never less than 25 m over the ground under it
    a.moving = true;
    return a;
}
// the parked helicopter's rotor: slow all the time, and wound up to speed for a few seconds in each cycle, when it blows the snow
static float airRotorE(float v) { return 26.f * sat(v / 4) * (1.f - sat((v - 9) / 3)); } // extra turn in rad/s, v seconds into the wind-up
static double airRotorI(float v) { // the turn it has made by then, in radians
    double sum = 0;
    const int n = 64;
    for (int i = 0; i < n; i++)
        sum += .5 * (airRotorE(v * i / n) + airRotorE(v * (i + 1) / n)) * v / n;
    return sum;
}
struct AirSpin {
    double phase;
    float w;
};
static AirSpin airSpinAt(const AirCopter& h, double t) {
    const double a = t + h.cycleOff, n = std::floor(a / h.cycle), u = a - n * h.cycle;
    const float v = std::clamp((float)(u - 20.0), 0.f, 14.f);
    AirSpin s;
    s.phase = std::fmod(2.0 * t + n * airRotorI(14) + airRotorI(v), 2 * PI);
    s.w = 2 + airRotorE(v);
    return s;
}

// ---------------------------------------------------------------- planning: once, from the course
static void planMachines(const World& W, const Life& L, AirPlan& A) {
    Rng R{lifeSeed() ^ 0x5c0a5u};
    const Open& O = W.open;
    const bool larch = CO.id == "larkface", fall = CO.id.compare(0, 8, "longfall") == 0;
    std::vector<V3> taken; // where the parked ones stand, so that none is in another's place
    auto parkSnow = [&](V3 at) {
        AirSnow m;
        m.seed = R.r(0, 1);
        airRest(W, at, m.yaw = R.r(-PI, PI), 1.45f, .4f, 0, m.p, m.pitch, m.roll);
        A.snow.push_back(m);
        taken.push_back(m.p);
    };
    auto parkSnowNear = [&](float cx, float cz, float rad, int n) {
        for (int k = 0; k < n; k++) {
            V3 at;
            // the second of a pair stands by the first, where there is room
            if ((k && !taken.empty() && airSpot(W, taken.back().x, taken.back().z, 14, 5.5f, .35f, 2, 3.2f, taken, at, L)) || airSpot(W, cx, cz, rad, 5.5f, .35f, 2, 6, taken, at, L)) {
                parkSnow(at);
                if (k) // and faces much the same way
                    A.snow.back().yaw = A.snow[A.snow.size() - 2].yaw + R.r(-.25f, .25f), airRest(W, at, A.snow.back().yaw, 1.45f, .4f, 0, A.snow.back().p, A.snow.back().pitch, A.snow.back().roll);
            }
        }
    };
    if (larch) {
        // a helicopter stands beside the start, on level snow off the runs
        V3 at;
        if (airSpot(W, W.xc(40), 40, 80, 12, .16f, 4, 14, taken, at, L)) {
            AirCopter h;
            h.fly = false, h.seed = R.r(0, 1);
            h.yaw = R.r(-PI, PI);
            airRest(W, at, h.yaw, 1.4f, .95f, 1.62f, h.p, h.pitch, h.roll);
            h.cycle = 70 + 20 * R.r(0, 1), h.cycleOff = R.r(0, 1) * h.cycle;
            A.copt.push_back(h);
            taken.push_back(h.p);
        }
        // the patrol: up and down beside Long Mile, on whichever side is clear
        // the way it keeps beside: Long Mile if it has room, else the first that has, on the side and at the nearest offset that is clear
        int first = 0;
        for (int i = 0; i < (int)O.ways.size(); i++)
            if (O.ways[(size_t)i].name == "Long Mile")
                first = i;
        bool patrolled = false;
        for (int j = 0; j < (int)O.ways.size() && !patrolled; j++) {
            const int run = (first + j) % (int)O.ways.size();
            const auto& w = O.ways[(size_t)run];
            const float top = std::max(w.z0 + 300, 300.f), foot = w.z1 - 200;
            // the longest stretch, as near the top as may be, with no trunk, run or sign on it
            for (float span : {2400.f, 1600.f, 900.f})
                for (float za = top; za + std::min(span, foot - top) <= foot && !patrolled; za += 150) {
                    const float zb = std::min(za + span, foot);
                    if (zb - za < 800)
                        break;
                    for (float out : {4.6f, 6.f, 8.f, 10.f, 13.f, 16.f}) {
                        for (float side : {1.f, -1.f}) {
                            AirSnow m;
                            m.patrol = true, m.run = run, m.side = side, m.out = out, m.za = za, m.zb = zb, m.v = 7.5f + 2.5f * R.r(0, 1), m.seed = R.r(0, 1);
                            if (airPatrolOK(W, m)) {
                                A.snow.push_back(m);
                                patrolled = true;
                                break;
                            }
                        }
                        if (patrolled)
                            break;
                    }
                }
        }
        parkSnowNear(W.xc(60), 60, 90, 2);   // the top camp
        parkSnowNear(W.xc(6200), 6200, 90, 2); // the finish
    }
    if (fall) {
        // camps: the drop points of each stage, or the camp it starts from when it has none
        std::vector<V3> camps;
        for (auto& d : CO.dropAts)
            camps.push_back(v3(d.x, 0, d.z));
        if (camps.empty() && CO.stage > 1)
            camps.push_back(v3(W.xc(CAMP_Z), 0, CAMP_Z));
        if (CO.id == "longfall") { // the first camp: a helicopter stands there, on level snow, or at the next camp if the first has none
            V3 at;
            bool placed = false;
            for (const V3& c : camps) {
                if (placed || !airSpot(W, c.x, c.z, 70, 12, .2f, 4, 14, taken, at, L))
                    continue;
                AirCopter h;
                h.fly = false, h.seed = R.r(0, 1);
                h.yaw = R.r(-PI, PI);
                airRest(W, at, h.yaw, 1.4f, .95f, 1.62f, h.p, h.pitch, h.roll);
                h.cycle = 70 + 20 * R.r(0, 1), h.cycleOff = R.r(0, 1) * h.cycle;
                A.copt.push_back(h);
                taken.push_back(h.p);
                placed = true;
            }
        }
        for (const V3& c : camps)
            parkSnowNear(c.x, c.z, 40, 2);
        if (CO.id == "longfall3") { // the harbour at the finish, and the old mine
            for (auto& f : CO.features)
                if (f.name == "Sea Woods Harbour")
                    parkSnowNear(f.x, f.z, 160, 2);
            // the old mine: on its level pad, at the end away from the winding house, the ore track and the headframe's long legs
            for (auto& q : CO.marks)
                if (q.kind == MK_MINE) {
                    const float yaw = q.yaw;
                    const V3 f = headOf(yaw), r = rightOf(yaw);
                    int k = 0;
                    for (float d : {-3.f, .5f, 4.f}) {
                        const V3 at = v3(q.x + f.x * 14 + r.x * d, 0, q.z + f.z * 14 + r.z * d);
                        if (k == 2 || !sceneryClear(W, at.x, at.z, 1.f) || !airNoFolk(L, at.x, at.z, 3.f))
                            continue;
                        AirSnow m;
                        m.seed = R.r(0, 1);
                        airRest(W, at, m.yaw = yaw + R.r(-.2f, .2f), 1.45f, .4f, 0, m.p, m.pitch, m.roll);
                        A.snow.push_back(m);
                        taken.push_back(m.p);
                        k++;
                    }
                }
        }
    }
    if (CO.open) { // one helicopter comes up the valley on every open mountain: over the first gorge, else over the summit
        AirCopter h;
        h.fly = true, h.seed = R.r(0, 1);
        V3 c{};
        if (!CO.gorges.empty()) {
            const auto& q = CO.gorges[0];
            c = v3(.5f * (q.x0 + q.x1), 0, q.z + .5f * q.gap);
        } else {
            float hi = -1e9f;
            for (float z = 120; z < Z_FINISH * .5f; z += 40)
                for (float x = -CO.side + 120; x < CO.side - 120; x += 40)
                    if (W.H(x, z) > hi)
                        hi = W.H(x, z), c = v3(x, 0, z);
        }
        h.c = c, h.r = 90;
        h.e = v3(c.x + 180, 0, std::min(c.z + 650, Z_FINISH - 20.f));
        h.x = v3(c.x + 180, 0, std::max(c.z - 650, 20.f));
        const V3 d = norm(v3(h.e.x - c.x, 0, h.e.z - c.z));
        h.p0 = c + d * h.r;
        h.l1 = len(h.p0 - h.e), h.l2 = 2 * PI * h.r, h.l3 = len(h.x - h.p0);
        A.copt.push_back(h);
    }
}
static void planAir(World& W, Life& L) {
    if (!CO.open || CO.mode == MODE_PIPE)
        return;
    auto A = std::make_shared<AirPlan>();
    droneMesh(L.mesh[LM_DRONE]);
    droneRotorMesh(L.mesh[LM_DRONEROT]);
    droneCamMesh(L.mesh[LM_DRONECAM]);
    droneLampMesh(L.mesh[LM_DRONELAMPRED], PT_REDLAMP);
    droneLampMesh(L.mesh[LM_DRONELAMPGREEN], PT_GREENLAMP);
    snowmoMesh(L.mesh[LM_SNOWMO], true);
    airHeliMesh(L.mesh[LM_HELI2], PT_WHITE, PT_NAVY);
    airHeliRotors(L.mesh[LM_HELI2]);
    airHeliRotors(L.mesh[LM_HELIPARK]);
    heliDiscMesh(L.mesh[LM_HELIDISC]);
    heliLightMesh(L.mesh[LM_HELILIGHT]);
    Rng R{lifeSeed() ^ 0xa17u};
    auto hover = [&](V3 at) {
        AirDrone d;
        d.hover = true, d.on = true, d.base = at, d.seed = R();
        A->d.push_back(d);
    };
    if (!CO.gorges.empty()) { // over the first gorge, eighteen metres above its nearer rim
        const auto& q = CO.gorges[0];
        const float x = .5f * (q.x0 + q.x1), z = q.z + .5f * q.gap;
        hover(v3(x, mx(W.H(q.x0 + 4, z), W.H(q.x1 - 4, z)) + 18, z));
    }
    if (!CO.groups.empty()) { // over the first group of people at a village or a camp
        const auto& g = CO.groups[0];
        hover(v3(g.x, W.H(g.x, g.z) + 14, g.z));
    }
    AirDrone pick;
    pick.seed = R();
    A->d.push_back(pick);
    // where a rider may be picked up: the gorges and the big jumps, then now and then between
    for (auto& q : CO.gorges)
        A->picks.push_back({q.z - 80, true});
    for (auto& k : KICKS)
        if (k.h >= 2.f)
            A->picks.push_back({k.z - 40, true});
    for (float z = 220 + R.r(0, 80); z < Z_FINISH - 160; z += R.r(230, 320))
        A->picks.push_back({z, false});
    std::sort(A->picks.begin(), A->picks.end(), [](const AirPick& a, const AirPick& b) { return a.z < b.z; });
    for (size_t i = 0; i < A->picks.size(); i++)
        (A->picks[i].feature ? A->feat : A->plain).push_back(i);
    planMachines(W, L, *A);
    Mesh sled, red;
    snowmoMesh(sled, false);
    airHeliMesh(red, PT_RED, PT_RED);
    for (const AirSnow& m : A->snow)
        if (!m.patrol)
            airStand(L, sled, m.p, m.yaw, m.pitch, m.roll, 2.5f);
    for (const AirCopter& h : A->copt)
        if (!h.fly)
            airStand(L, red, h.p, h.yaw, h.pitch, h.roll, 7.f);
    L.air = A;
}

// ---------------------------------------------------------------- every frame
template <class Put>
static void airFrame(const World& W, AirPlan& A, LifeSounds& snd, float countdown, V3 eye, V3 right, V3 player, float speed, double now, float dt, Put put) {
    if (player.z < A.lastZ - 30) { // a fresh start: a new ride, and new rolls for it
        A.rides++;
        A.rideSeed = hashu(A.rides * 2654435761u + 12345u);
        A.useIdx = -1;
        if (u01(hashu(A.rideSeed ^ 0x3au)) < 1.f / 3) { // this ride gets one: three in five times at a gorge or a big jump, if there are any
            const bool feature = u01(hashu(A.rideSeed ^ 0x55u)) < .6f;
            const std::vector<size_t>& pool = feature && !A.feat.empty() ? A.feat : A.plain;
            if (!pool.empty())
                A.useIdx = (int)pool[hashu(A.rideSeed ^ 0x77u) % pool.size()];
        }
        A.nextPick = 0;
        A.lastCame = -1e9;
        A.d.back().on = false;
    }
    A.lastZ = player.z;
    const V3 rt = norm(v3(right.x, 0, right.z));
    const V3 fwd = norm(v3(player.x - eye.x, 0, player.z - eye.z));
    AirDrone& pick = A.d.back();
    // ---- who comes in now: the next place along the run that has come near the rider
    while (A.nextPick < A.picks.size() && countdown < 0) {
        const size_t idx = A.nextPick;
        const AirPick q = A.picks[idx];
        if (player.z < q.z - 60)
            break;
        A.nextPick++;
        if (player.z > q.z + 25)
            continue;
        if ((int)idx != A.useIdx || pick.on || speed < 6 || now - A.lastCame < 20 || W.inCave(player) > .05f)
            continue;
        // on whichever side of him has room; if neither, not this time
        for (float s : {1.f, -1.f}) {
            AirDrone d;
            d.on = true, d.side = s, d.lat = 8 + 6 * u01(hashu(A.rideSeed + (uint)idx * 31u)), d.ahead = 3 + 6 * u01(hashu(A.rideSeed + (uint)idx * 37u));
            d.up = 4 + 3 * u01(hashu(A.rideSeed + (uint)idx * 41u)), d.until = now + 15 + 10 * u01(hashu(A.rideSeed + (uint)idx * 43u));
            d.seed = u01(hashu(A.rideSeed + (uint)idx * 47u));
            d.p = player + rt * (s * d.lat) + fwd * d.ahead + UP * (d.up + 5);
            if (!airHangs(W, d.p))
                continue;
            d.yaw = std::atan2(player.x - d.p.x, player.z - d.p.z);
            pick = d;
            A.lastCame = now;
            break;
        }
    }
    // ---- the hovering ones: a slow drift over the gorge and the village, turning to the rider
    for (size_t i = 0; i < A.d.size(); i++) {
        AirDrone& d = A.d[i];
        if (!d.hover)
            continue;
        const float s = d.seed * 6.283f;
        d.p = d.base + v3(std::sin((float)now * .21f + s) * 2.4f, std::sin((float)now * .37f + s * .5f) * .35f, std::cos((float)now * .17f + s) * 2.4f);
        airPush(W, d.p);
        airAside(eye, player, d.p);
        airPush(W, d.p);
        d.yaw += wrapA(std::atan2(player.x - d.p.x, player.z - d.p.z) - d.yaw) * std::min(1.f, dt * 1.2f);
        d.rotor = std::fmod(d.rotor + dt * 90.f, 2 * PI);
        airShow(d, player, now, put);
        const float dist = len(d.p - eye);
        if (dist < snd.drone.dist)
            snd.drone = {dist, std::max(-1.f, std::min(1.f, dot(d.p - eye, right) / mx(1.f, dist)))};
    }
    // ---- the one that came in: eases after the rider with lag, tilts into what it does, and goes on after its time
    A.shotOn = false;
    if (pick.on) {
        if (!pick.leaving && (now >= pick.until || W.inCave(pick.p) > .05f))
            pick.leaving = true;
        const V3 T = pick.leaving ? player + rt * (pick.side * (pick.lat + 26)) + UP * (pick.up + 26) : player + rt * (pick.side * pick.lat) + fwd * pick.ahead + UP * pick.up;
        const V3 prev = pick.p;
        if (dt > 0)
            pick.p = pick.p + (T - pick.p) * (1 - std::exp(-dt * 2.2f));
        airPush(W, pick.p);
        airAside(eye, player, pick.p);
        airPush(W, pick.p);
        const V3 v = dt > 0 ? (pick.p - prev) * (1 / dt) : V3{};
        pick.yaw += wrapA(std::atan2(player.x - pick.p.x, player.z - pick.p.z) - pick.yaw) * std::min(1.f, dt * 2.5f);
        const float sp = std::hypot(v.x, v.z);
        pick.pitch += (-sat(sp / 12) * .22f - pick.pitch) * std::min(1.f, dt * 3);
        pick.roll += (std::max(-.28f, std::min(.28f, dot(v, rt) * .02f)) - pick.roll) * std::min(1.f, dt * 3);
        pick.rotor = std::fmod(pick.rotor + dt * 90.f, 2 * PI);
        if (pick.leaving && (len(pick.p - player) > 150 || now > pick.until + 10))
            pick.on = false;
        if (pick.on) {
            airShow(pick, player, now, put);
            A.shot = pick.p, A.shotOn = true;
            const float dist = len(pick.p - eye);
            if (dist < snd.drone.dist)
                snd.drone = {dist, std::max(-1.f, std::min(1.f, dot(pick.p - eye, right) / mx(1.f, dist)))};
        }
    }
}

// the snowmobiles and helicopters: each frame, from the plan and the time alone, so that they are the same on every load
template <class Put, class Puff>
static void airMachines(const World& W, AirPlan& A, LifeSounds& snd, V3 eye, V3 right, double now, float dt, Put put, Puff puff) {
    auto near = [&](LifeSound& s, V3 p) {
        const float d = len(p - eye);
        if (d < s.dist)
            s = {d, std::max(-1.f, std::min(1.f, dot(p - eye, right) / mx(1.f, d)))};
    };
    // ---- snowmobiles
    for (const AirSnow& m : A.snow) {
        if (!m.patrol) // it stands: drawn with the rest of what stands (airStand)
            continue;
        const AirPose a = airPatrolAt(W, m, now), b = airPatrolAt(W, m, now - dt);
        const LifePose c{a.p, a.yaw, a.pitch, a.roll, 0, 0, 0}, w{b.p, b.yaw, b.pitch, b.roll, 0, 0, 0};
        put((int)LM_SNOWMO, c, w, m.seed, 1.f, 2.5f, 240.f);
        if (a.moving) {
            near(snd.snowmobile, a.p);
            const V3 f = v3(std::sin(a.yaw), 0, std::cos(a.yaw));
            for (int k = 0; k < 3; k++) { // the snow it throws up behind it
                const float age = (float)std::fmod(now * .9 + k / 3.0 + m.seed, 1.0);
                puff(a.p - f * (.9f + 3.2f * age) + UP * (.25f + .5f * age), .3f + .9f * age, .5f * (1 - age), k * 1.3f, 90.f);
            }
        }
    }
    // ---- helicopters: the white and blue one comes up the valley every minute and a half or so, the parked one turns its rotor now and then
    for (const AirCopter& h : A.copt) {
        if (h.fly) {
            const double n = std::floor(now / kFlyCycle);
            for (double k = n - 1; k <= n + 1; k++) {
                const double t0 = airFlyStart(k), tau = now - t0;
                if (tau < 0 || tau >= kFlyTime)
                    continue;
                const AirPose a = airFlyAt(W, h, tau), b = airFlyAt(W, h, tau - dt);
                const float ph = (float)std::fmod(now * 31.0, 2 * PI), pw = (float)std::fmod((now - dt) * 31.0, 2 * PI);
                const LifePose c{a.p, a.yaw, a.pitch, a.roll, ph, 0, 0}, w{b.p, b.yaw, b.pitch, b.roll, pw, 0, 0};
                put((int)LM_HELI2, c, w, h.seed, 1.f, 9.f, 900.f);
                put((int)LM_HELIDISC, c, w, h.seed, 1.f, 9.f, 900.f);
                if (std::fmod(now, 1.0) < .5) // the lights blink about once a second
                    put((int)LM_HELILIGHT, c, w, h.seed, 1.f, 9.f, 900.f);
                near(snd.heli, a.p);
                break;
            }
        } else {
            const AirSpin s = airSpinAt(h, now), sw = airSpinAt(h, now - dt);
            const LifePose c{h.p, h.yaw, h.pitch, h.roll, (float)s.phase, 0, 0}, w{h.p, h.yaw, h.pitch, h.roll, (float)sw.phase, 0, 0};
            put((int)LM_HELIPARK, c, w, h.seed, 1.f, 9.f, 900.f);
            if (s.w >= 12) // the blur of the disc, once it is turning fast
                put((int)LM_HELIDISC, c, w, h.seed, 1.f, 9.f, 900.f);
            const float strength = sat((s.w - 10) / 6); // snow only when the rotor is at speed
            if (strength > 0) {
                near(snd.heli, h.p);
                for (int k = 0; k < 14; k++) {
                    const float age = (float)std::fmod(now * 1.3 + k / 14.0, 1.0), a = k * 2.4f, rr = 2 + 7 * age;
                    const V3 q = v3(h.p.x + std::cos(a) * rr, 0, h.p.z + std::sin(a) * rr);
                    puff(v3(q.x, W.H(q.x, q.z) + .3f + .8f * age, q.z), .5f + 1.4f * age, .45f * (1 - age) * strength, k * 1.3f, 80.f);
                }
            }
        }
    }
}
