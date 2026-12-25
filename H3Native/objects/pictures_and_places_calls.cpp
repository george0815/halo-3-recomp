// Medium-sized functions from many places: what a part of the picture shows and which light it gets, textures that the graphics
// chip reads, objects of the map that appear, and memory in blocks of fixed sizes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/depth_drawing.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"
#include "types/graphics_names.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace actions = h3::native::actions;
namespace motor_tasks = h3::native::motor_tasks;

// The console's
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);

PPC_EXTERN_FUNC(sub_820800C8);  // large_memset
PPC_EXTERN_FUNC(sub_82081228);  // atan2
PPC_EXTERN_FUNC(sub_82081708);
PPC_EXTERN_FUNC(sub_82088800);  // game_option_pair_value
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8209A6A8);
PPC_EXTERN_FUNC(sub_820A7860);  // game_is_network_client
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
PPC_EXTERN_FUNC(sub_820B33D8);
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid
PPC_EXTERN_FUNC(sub_820B4630);  // actor_get_charge_properties
PPC_EXTERN_FUNC(sub_820B47C8);  // prop_is_attached
PPC_EXTERN_FUNC(sub_820B5D30);  // unit_rider_in_seat
PPC_EXTERN_FUNC(sub_820C1510);  // cluster_is_visible
PPC_EXTERN_FUNC(sub_820D4F60);
PPC_EXTERN_FUNC(sub_820D5040);  // squad_actors_iterator_next
PPC_EXTERN_FUNC(sub_820D5140);  // actor_find_command_script
PPC_EXTERN_FUNC(sub_820D93F8);  // vector3d_normalize_with_fallback
PPC_EXTERN_FUNC(sub_820DA3D8);
PPC_EXTERN_FUNC(sub_820DD8D8);
PPC_EXTERN_FUNC(sub_820E2C20);  // object_wake
PPC_EXTERN_FUNC(sub_820E3620);
PPC_EXTERN_FUNC(sub_820E3EC8);  // object_set_active
PPC_EXTERN_FUNC(sub_820F08C0);
PPC_EXTERN_FUNC(sub_820FC560);
PPC_EXTERN_FUNC(sub_820FCF30);  // object_markers_get
PPC_EXTERN_FUNC(sub_82102240);
PPC_EXTERN_FUNC(sub_82103AE8);  // pool_block_allocate
PPC_EXTERN_FUNC(sub_82105678);  // shapes_touch
PPC_EXTERN_FUNC(sub_82105B40);
PPC_EXTERN_FUNC(sub_8211FB90);  // actor_get_perception_ranges
PPC_EXTERN_FUNC(sub_82142B98);  // effect_parameters_set_real_source
PPC_EXTERN_FUNC(sub_82142CD8);  // effect_parameters_refresh
PPC_EXTERN_FUNC(sub_821434A0);
PPC_EXTERN_FUNC(sub_82148518);
PPC_EXTERN_FUNC(sub_8214A108);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82152228);
PPC_EXTERN_FUNC(sub_82152328);
PPC_EXTERN_FUNC(sub_82152610);  // particle_system_lists_build
PPC_EXTERN_FUNC(sub_82153E00);
PPC_EXTERN_FUNC(sub_8215FAC0);
PPC_EXTERN_FUNC(sub_8215FD00);
PPC_EXTERN_FUNC(sub_82162958);
PPC_EXTERN_FUNC(sub_82163258);
PPC_EXTERN_FUNC(sub_821638F8);
PPC_EXTERN_FUNC(sub_82164F90);
PPC_EXTERN_FUNC(sub_82167A60);
PPC_EXTERN_FUNC(sub_82167F60);
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168598);
PPC_EXTERN_FUNC(sub_8216C730);
PPC_EXTERN_FUNC(sub_8216CA48);
PPC_EXTERN_FUNC(sub_82170A18);
PPC_EXTERN_FUNC(sub_82171508);
PPC_EXTERN_FUNC(sub_82171F30);
PPC_EXTERN_FUNC(sub_82174580);
PPC_EXTERN_FUNC(sub_82175948);
PPC_EXTERN_FUNC(sub_82176D70);
PPC_EXTERN_FUNC(sub_82191288);
PPC_EXTERN_FUNC(sub_82192768);
PPC_EXTERN_FUNC(sub_8219EC48);
PPC_EXTERN_FUNC(sub_821BF5E8);
PPC_EXTERN_FUNC(sub_821E5BF0);
PPC_EXTERN_FUNC(sub_8220AF70);
PPC_EXTERN_FUNC(sub_822605B0);
PPC_EXTERN_FUNC(sub_82262790);  // contact_bodies_are_special
PPC_EXTERN_FUNC(sub_82277EE8);  // engine_has_teams
PPC_EXTERN_FUNC(sub_82301180);  // cinematic_get_scene
PPC_EXTERN_FUNC(sub_82317420);
PPC_EXTERN_FUNC(sub_82318200);  // object_flag_20000_free
PPC_EXTERN_FUNC(sub_82318760);
PPC_EXTERN_FUNC(sub_82318F30);
PPC_EXTERN_FUNC(sub_823195B0);
PPC_EXTERN_FUNC(sub_8231BB18);
PPC_EXTERN_FUNC(sub_8231C6F8);  // object_set_point
PPC_EXTERN_FUNC(sub_8231EC30);
PPC_EXTERN_FUNC(sub_8232A060);
PPC_EXTERN_FUNC(sub_8232E920);
PPC_EXTERN_FUNC(sub_8233E620);
PPC_EXTERN_FUNC(sub_823549A8);
PPC_EXTERN_FUNC(sub_82355EC8);  // motor_find_slot_of_action
PPC_EXTERN_FUNC(sub_8235AF70);  // unit_limit_lipsync_to_mouth_only
PPC_EXTERN_FUNC(sub_8235C440);
PPC_EXTERN_FUNC(sub_8235CDA0);
PPC_EXTERN_FUNC(sub_8237E9A8);  // unit_holster_weapon
PPC_EXTERN_FUNC(sub_82384E48);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_8244C170);
PPC_EXTERN_FUNC(sub_8244E660);
PPC_EXTERN_FUNC(sub_82457040);
PPC_EXTERN_FUNC(sub_82484E90);
PPC_EXTERN_FUNC(sub_8248DD88);
PPC_EXTERN_FUNC(sub_8248DE58);
PPC_EXTERN_FUNC(sub_8248DF28);
PPC_EXTERN_FUNC(sub_824E4CB0);
PPC_EXTERN_FUNC(sub_824FBA58);  // command_script_order_begin
PPC_EXTERN_FUNC(sub_8251E6D0);
PPC_EXTERN_FUNC(sub_8254F518);
PPC_EXTERN_FUNC(sub_82577E80);  // object_permitted_in
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_8259F080);
PPC_EXTERN_FUNC(sub_8259F9E0);
PPC_EXTERN_FUNC(sub_8259FE40);
PPC_EXTERN_FUNC(sub_825A31F0);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825AA870);
PPC_EXTERN_FUNC(sub_82625D40);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    namespace entry_points = h3::native::entry_points;
    using h3::native::Call;
    using h3::native::Whole;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kScriptThreads = 108;    // slot: the threads that run the level's scripts, 1316 bytes each
    constexpr uint32_t kSettings = 0x827CF604;   // the address of the game's own settings
    constexpr uint32_t kLevel = 0x827CFF08;      // the address of the level's main data
    constexpr uint32_t kSize = 0x8273A248;       // the picture's {width, height}
    constexpr uint32_t kLastTextures = 0x8273A1D8;  // which texture was chosen last, for each of the 26 places
    constexpr uint32_t kLastArea = 0x830F5D20, kNoArea = 0x8273A160;  // {is known, tag, which, ..}: what was drawn last
    constexpr uint32_t kQueries = 0x830F5D70;    // what the graphics chip was asked
    constexpr uint32_t kSteps = 0x8281DC68;      // {.., +30856 how many objects, +30860 which step of the picture, ...}
    constexpr uint32_t kDrawnParts = 0x827BB5F8; // {.., +1032 how many, +1036 what they are sorted by}
    constexpr uint32_t kChosenColors = 0x82745CB4;  // which of the level's settings for the colors
    constexpr uint32_t kIsKnown = 0x828C46EB, kObject = 0x82738D1C, kColor = 0x82825FA0;  // for whom models are drawn now

    // Characters, and what else can carry weapons: the types 0, 1 and 12
    constexpr uint32_t kUnits = 0x1003;
    bool IsUnit(uint32_t type) { return (ShiftBit(type) & kUnits) != 0; }

    // Is the screen split, or must everything look the same for a film?
    bool PictureIsForced(const PPCContext& ctx)
    {
        constexpr uint32_t kPicture = 184, kFilm = 124;
        const uint32_t picture = TlsSlot(ctx, kPicture);
        return (picture != 0 && Load8(picture + 5) != 0) || Load8(TlsSlot(ctx, kFilm) + 216) != 0;
    }

    // Goes on with all systems of particles of an effect, or draws them. The chip's state is set first, as far as it isn't yet.
    //   effect {.., +64 the first system}; `each` does one, and gives how many particles that were
    template <typename Each>
    uint32_t ForAllSystems(PPCContext& ctx, uint8_t* base, uint32_t effect, Each each)
    {
        constexpr uint32_t kWanted = 0x828C43AC, kSystems = 396;
        GuestFrame frame(ctx, base, 192);
        // {.., +80 a time, +108 what is wanted, +112 what is set, +116 effect, .., +124 system, ...}
        const uint32_t state = frame.Address(0), set = state + 112;
        StoreFloat(state + 80, Real(kZero));
        for (uint32_t i = 116; i <= 128; i += 4)
            Store32(state + i, 0);
        Store32(state + 108, Load32(kWanted));
        Store32(set, 0x100000);
        Call(ctx, base, sub_82142B98, state, effect);
        uint32_t count = 0;
        for (uint32_t next = Load32(effect + 64); next != kNone;)
        {
            const uint32_t system = TlsElement(ctx, kSystems, next, 96);
            if (system != Load32(state + 124))
            {
                constexpr uint32_t kOfSystem = 0x10800;  // what depends on the system must be set again
                Store32(state + 124, system);
                Store32(set, Load32(set) & ~kOfSystem);
                if (const uint32_t missing = Load32(state + 108) & kOfSystem & ~Load32(set); missing != 0)
                {
                    Call(ctx, base, sub_82142CD8, state, missing);
                    Store32(set, Load32(set) | missing);
                }
            }
            count += each(system, state);
            next = Load32(system + 16);
        }
        return count;
    }

    // One bit of 64, counted from the highest. Behind the last there is nothing
    uint64_t HighBit(uint32_t which) { return which < 64 ? uint64_t(1) << 63 >> which : 0; }
}

// Says whether nothing is drawn outside of the area that was set last.
//   In:  r3 device: +11848 the switch, +12668 the area; r4 = 1 the area counts
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82152218, device_enable_scissor, {
    const uint32_t device = ctx.r3.u32;
    Store32(device + 11848, ctx.r4.u32);
    return Call(ctx, base, sub_82152228, device, device + 12668);
})

// Reads the color that a material's texture has at one point.
//   In:  r3 material; r4 which of its textures; r5 two floats in one register: where in the texture; r6 which smaller version; r7
//        where to put the color: four numbers
//   Out: r3 = 1 there is such a texture
// (name unconfirmed)
H3_REPLACE_INT(8215F9B0, material_read_texture, {
    const uint32_t how = ctx.r6.u32, out = ctx.r7.u32;
    // The caller has left room for the registers' values
    const uint32_t point = ctx.r1.u32 + 32;
    Store64(point, ctx.r5.u64);
    GuestFrame frame(ctx, base, 64);
    const uint32_t tag = frame.Address(0), which = frame.Address(4), scale = frame.Address(16);  // {two factors, two offsets}
    ppc::FlushModeOff flushModeOff(ctx);
    // Which picture is it, and how is it laid over the surface?
    if (!True(Call(ctx, base, sub_8215FAC0, ctx.r3.u32, ctx.r4.u32, scale, tag, which)) || Load32(tag) == kNone)
        return 0;
    // Many materials repeat or move their picture: work that into the point
    for (uint32_t i = 0; i < 8; i += 4)
        StoreFloat(point + i, Single(Real(point + i) * Real(scale + i) + Real(scale + 8 + i)));
    // A texture may consist of several pictures. Never read behind the last one
    const int32_t last = int32_t(Load32(TagData(Load32(tag)) + 96)) - 1, wanted = std::max(int32_t(Load32(which)), 0);
    const uint32_t color = Call(ctx, base, sub_8215FD00, scale, Load32(tag), uint32_t(std::min(wanted, last)), point, 0u, how, 0u);
    Copy(out, color, 16);
    return 1;
})

// Works out the areas of the screen: {top, left, bottom, right}, two bytes each.
//   In:  r3 where to put the whole picture; r4 what a television surely shows of it; r5 the whole screen; r6 what surely shows
//        of that. Each may be 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82189790, screen_get_all_areas, {
    const uint32_t picture = ctx.r3.u32, sure = ctx.r4.u32, screen = ctx.r5.u32, sureScreen = ctx.r6.u32;
    // Stores one area
    const auto Put = [](uint32_t area, uint32_t top, uint32_t left, uint32_t bottom, uint32_t right) {
        Store16(area, top);
        Store16(area + 2, left);
        Store16(area + 6, right);
        Store16(area + 4, bottom);
    };
    uint32_t result = picture;
    // The picture that the game draws. Its size is fixed
    if (picture != 0)
        Put(picture, 0, 0, Load32(kSize + 4), Load32(kSize));
    if (sure != 0)
        result = Call(ctx, base, sub_82148518, sure);
    // What is seen on the television. The menus are made for 640 x 480 if it isn't a wide one
    if (screen != 0)
    {
        result = Call(ctx, base, sub_824470D0);  // the console's settings: +12 a wide screen, +16 one with many lines
        const bool wide = Load32(result + 12) != 0;
        Put(screen, 0, 0, wide ? Load32(kSize + 4) : 480, wide ? Load32(kSize) : 640);
    }
    if (sureScreen == 0)
        return result;
    // On a wide screen the same edge as above. Otherwise fixed numbers, for few and for many lines
    if (Load32(Call(ctx, base, sub_824470D0) + 12) != 0)
        return Call(ctx, base, sub_82148518, sureScreen);
    result = Call(ctx, base, sub_824470D0);
    if (Load32(result + 16) != 0)
        Put(sureScreen, 24, 32, 456, 608);
    else
        Put(sureScreen, 36, 48, 444, 592);
    return result;
})

// Prepares an object that takes part in a cutscene: it is hidden until the cutscene shows it.
//   In:  r3 cutscene; r5 which part; r6 the object
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(823018E0, cutscene_prepare_object, {
    constexpr uint32_t kStaysVisible = 3, kIsHeld = 0x200000;  // bits of the part's +72 and of +4 of the object's data
    const int32_t which = int32_t(ctx.r5.u32);
    const uint32_t object = ctx.r6.u32;
    const uint32_t scene = Call(ctx, base, sub_82301180, ctx.r3.u32);
    // There is no such cutscene, or it has no such part
    if (scene == 0 || which < 0 || which >= int32_t(Load32(scene + 60)))
        return scene;
    const uint32_t part = Load32(scene + 64) + uint32_t(which) * 116;
    if (part == 0 || object == kNone)
        return scene;
    const uint32_t data = Data(ctx, object);
    uint32_t result = scene;
    // Hide it, and let it sleep: until its first scene nothing happens to it
    if ((Load32(part + 72) & kStaysVisible) == 0)
    {
        Call(ctx, base, sub_8231BB18, object, 1u);
        result = Call(ctx, base, sub_820E3620, object, 0u);
        const uint32_t bits = Data(ctx, object) + 4;
        Store32(bits, Load32(bits) & ~kIsHeld);
    }
    if (!IsUnit(Load8(data + 154)))
        return result;
    // A character: no animation of its own, and nobody thinks for it
    Call(ctx, base, sub_823549A8, object, 2u);
    return Call(ctx, base, sub_8235AF70, object, 0u);
})

// Lets the grenades that a dead character still has fall to the ground.
//   In:  r3 character: +652 how many of each of the four kinds
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8232A7F8, unit_drop_grenades, {
    const uint32_t unit = ctx.r3.u32, counts = Data(ctx, unit) + 652;
    GuestFrame frame(ctx, base, 480);
    const uint32_t description = frame.Address(0);  // 388 bytes: of an object to be created
    uint32_t result = unit;
    for (uint32_t kind = 0; kind < 4; ++kind)
    {
        const uint32_t settings = Load32(kSettings), entry = Load32(settings + 288) + kind * 68;  // {.., +48 the object's tag}
        const uint32_t count = counts + kind;
        // The game has no such grenades
        if (Load32(settings + 284) == 0 || entry == 0)
            continue;
        while (Byte(count) > 0)
        {
            // Only the console that decides creates objects; the others are told about them
            result = Call(ctx, base, sub_820A7860);  // another console decides?
            if (!True(result))
            {
                // Create one, where the character is
                Call(ctx, base, sub_82318F30, description, Load32(entry + 48), unit, 0u);
                const uint32_t grenade = Call(ctx, base, sub_823195B0, description);
                result = grenade;
                if (grenade != kNone)
                {
                    // Treat it like any thing that the character carries, then let it fall
                    Call(ctx, base, sub_8235C440, grenade, unit);
                    Call(ctx, base, sub_8235CDA0, grenade);
                    result = Call(ctx, base, sub_8232A060, unit, grenade, 0u);
                }
            }
            // One less, even if it couldn't be created. Otherwise this would never end
            Store8(count, Load8(count) - 1);
        }
    }
    return result;
})

// Has an actor that sleeps make a sound from time to time.
//   In:  r3 actor; r4 the behavior's state {+38 how many ticks until the next time}
//   Out: r3 = 1
// (name from the game's own list of behaviors: "fall_sleep")
H3_REPLACE_INT(825481A0, behavior_fall_sleep_decide, {
    constexpr uint32_t kLine = 36, kSeconds = 0x820242D4;
    const uint32_t actor = ctx.r3.u32, wait = ctx.r4.u32 + 38;
    // It doesn't talk
    if (Short(wait) <= 0)
        return 1;
    Store16(wait, Load16(wait) - 1);
    if (Short(wait) != 0)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_8251E6D0, actor, kLine);
    // Once to twice so many seconds
    const double random = Single(double(NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16));
    const double seconds = Single(Single(random * Real(kRandomToUnit) + Real(kOne)) * Real(kSeconds));
    const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    Store16(wait, uint32_t(int32_t(Single(seconds * ticks + Real(kHalf)))));
    return 1;
})

// Says whether an object may be left alone when nothing happens to it.
//   In:  r3 object; r4 = 1 it must always be looked at
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(820E3620, object_set_always_active, {
    constexpr uint32_t kIsAlwaysActive = 2, kIsActive = 1;
    const uint32_t object = ctx.r3.u32, always = ctx.r4.u32 & 0xFF;
    if (object == kNone)
        return object;
    const uint32_t bits = Data(ctx, object) + 4;
    // Nothing changes
    if ((Load32(bits) >> 1 & 1) == always)
        return object;
    Store32(bits, always != 0 ? Load32(bits) | kIsAlwaysActive : Load32(bits) & ~kIsAlwaysActive);
    // Wake it, in case it sleeps
    if (always != 0)
    {
        Call(ctx, base, sub_820E3EC8, object);
        return Call(ctx, base, sub_820E2C20, object);
    }
    const uint32_t entry = ObjectEntry(ctx, object);
    if ((Load8(entry + 2) & kIsActive) == 0)
        return object;
    // Nobody is near any more: it goes, or it sleeps
    if (const uint32_t near = Call(ctx, base, sub_820C1510, entry + 4); True(near))
        return near;
    return True(Call(ctx, base, sub_82318200, object)) ? Call(ctx, base, sub_820FC560, object)
                                                       : Call(ctx, base, sub_82318760, object, 0u);
})

// May somebody who plays here not play this level, because the game was made for another country?
//   In:  nothing
//   Out: r3 = 1 somebody may not
// (name unconfirmed)
H3_REPLACE_INT(822400C8, players_are_blocked, {
    constexpr uint32_t kRegion = 0x8274B540, kUsers = 0x831401E8, kIsGuest = 4;
    // Ask the console only once for which country it was made
    if (Load32(kRegion) == kNone)
    {
        Call(ctx, base, sub_8259F080);
        Store32(kRegion, Call(ctx, base, sub_821BF5E8));
    }
    const int32_t region = int32_t(Load32(kRegion));
    // For which country is this level?
    int32_t wanted = 0;
    if (Load32(kLevel) != 0)
        if (const int32_t own = int32_t(Load32(Load32(kSettings) + 172)); own >= 0 && own < 12)
            wanted = own;
    bool blocked = false;
    for (uint32_t i = 0; i < 4 && !blocked; ++i)
    {
        const uint32_t user = kUsers + i * 2512;
        // Nobody plays with this controller
        if (!True(Call(ctx, base, sub_8208A4C8, user)) && (Load16(user) & kIsGuest) == 0)
            continue;
        // What do the settings of this player's account say? 1 = no, 0 = only if the countries are the same
        const uint32_t answer = Call(ctx, base, sub_82191288, user + 8);
        if (answer == 1)
            blocked = true;
        else if (answer == 0)
            blocked = wanted != region;
    }
    return blocked ? 1 : 0;
})

// Prepares all that is the same for a whole view: how bright it is, what can be seen, and the level's own colors there.
//   In:  r3 view: +72 how bright, two floats, +4 and +140 the camera, +10688 which window
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82466650, view_begin, {
    constexpr uint32_t kBrightness = 0x8281DA20, kColors = 0x827EA858, kNotChosen = 0xFFFFFFFE;
    const uint32_t view = ctx.r3.u32, camera = view + 4;
    GuestFrame frame(ctx, base, 208);
    const uint32_t cluster = frame.Address(0), wanted = frame.Address(8), used = frame.Address(16), colors = frame.Address(32);
    const uint64_t brightness = Load64(view + 72);
    // How bright the picture is: the shaders for vertices and for pixels both have to know
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    Store64(used, brightness);
    Store64(wanted, brightness);
    Call(ctx, base, sub_82151DF0, wanted);
    Store64(kBrightness + 8, brightness);
    Call(ctx, base, sub_82152178, used);
    Store64(kBrightness, brightness);
    // Where the camera is, and which part of the screen this is
    Call(ctx, base, sub_82152328, camera, view + 140);
    Call(ctx, base, sub_82152610, Load32(view + 10688));
    // In which part of the map (cluster) is the camera? The level's colors depend on that
    Call(ctx, base, sub_82153E00, view, cluster);
    const uint32_t where = Load16(cluster);
    Call(ctx, base, sub_82164F90, where, camera);
    // The colors that the level wants here
    Store32(kChosenColors, kNone);
    Store8(colors, 0);
    Call(ctx, base, sub_8258E5C0, colors + 4, 0u, 120u);
    Call(ctx, base, sub_8216C730, where, colors);
    Call(ctx, base, sub_8258E090, kColors, colors, 124u);
    Store32(kChosenColors, kNotChosen);
    const uint32_t result = Call(ctx, base, sub_8216CA48, kColors, 1u, 1u);
    // Once more if that has chosen something else
    if (Load32(kChosenColors) == kNotChosen)
        return result;
    Store32(kChosenColors, kNotChosen);
    return Call(ctx, base, sub_8216CA48, kColors, 1u, 1u);
})

// Each tick of a crate or the like: takes its place from the physics. One that shall go away does so when its time is over.
//   In:  r3 crate: +160 its body, +168 when it was last looked at, +172 bits, +356 how many ticks it still has
//   Out: r3 = 1 it changed
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820EF080, crate_update, {
    constexpr uint32_t kBodies = 0x828C425C, kIsClient = 4;
    constexpr uint32_t kFollowsBody = 0x2000, kKeepsTime = 0x200, kIsAttached = 0x100;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bits = data + 172;
    uint32_t changed = 0;
    // The physics move it: take its place from there
    if ((Load32(bits) & kFollowsBody) != 0 && Load32(data + 160) != kNone)
    {
        Call(ctx, base, sub_820F08C0, Element(Load32(kBodies), Load32(data + 160), 144), 1u);
        changed = 1;
    }
    // Look at it again in the next tick
    if ((Load32(bits) & kKeepsTime) == 0)
    {
        changed = 1;
        Store32(data + 168, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    if ((Load32(data + 4) & kIsAttached) != 0)
        Call(ctx, base, sub_820DA3D8, object);
    // Another console decides when it goes, or it stays forever
    if (Load8(TlsSlot(ctx, kGame) + 20) == kIsClient || Load32(data + 356) == kNone)
        return changed;
    const int32_t left = int32_t(Load32(data + 356)) - 1;
    Store32(data + 356, uint32_t(left));
    // Not yet
    if (left > 0)
        return changed;
    Call(ctx, base, sub_820FC560, object);
    return 0;
})

// Finds out into how many windows the screen is split.
//   In:  r3 where to put it: {how many players, how: 0 not at all, 1 one above the other, 2 side by side, 0, -1, 0}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82140778, screen_get_split, {
    constexpr uint32_t kMapping = 216;  // slot: {.., +180 how many play here}
    const uint32_t out = ctx.r3.u32;
    Store32(out + 8, 0);
    Store32(out + 12, kNone);
    Store32(out + 16, 0);
    // One window for each player at this console, 1 to 4
    const int32_t players = PictureIsForced(ctx) ? 1 : std::clamp(Short(TlsSlot(ctx, kMapping) + 180), 1, 4);
    Store32(out, uint32_t(players));
    uint32_t how = 0;
    if (players > 1)
        how = Load32(Call(ctx, base, sub_824470D0) + 12) != 0 ? 2 : 1;  // on a wide screen
    Store32(out + 4, how);
    return out;
})

// Goes on with all particles of an effect.
//   In:  r3 effect: +64 the first system, +86 how many particles; f1 how much time has passed
//   Out: r3 how many more particles there are
// (name unconfirmed)
H3_REPLACE_INT(82149ED8, effect_update_systems, {
    const uint32_t effect = ctx.r3.u32, all = effect + 86;
    const double seconds = ctx.f1.f64;
    return ForAllSystems(ctx, base, effect, [&](uint32_t system, uint32_t state) {
        ctx.f1.f64 = seconds;
        // The system creates, moves and ends its particles. What is left counts for the whole effect
        const uint32_t count = Call(ctx, base, sub_821434A0, system, 0u, state);
        Store16(all, Load16(all) + count);
        return count;
    });
})

// One step of the particles of one system, at all the places where it has some.
//   In:  r3 the particle system: +8 bits, +64 the first of its places; f1 how much time has passed
//   Out: r3 how many particles there are
// (name unconfirmed)
H3_REPLACE_INT(82149FF0, particle_system_step_places, {
    constexpr uint32_t kWasUpdated = 2;
    const uint32_t system = ctx.r3.u32;
    const double seconds = ctx.f1.f64;
    const uint32_t count = ForAllSystems(ctx, base, system, [&](uint32_t place, uint32_t state) {
        ctx.f1.f64 = seconds;
        return Call(ctx, base, sub_8214A108, place, state);
    });
    Store16(system + 8, Load16(system + 8) | kWasUpdated);
    return count;
})

// Says into which part of the picture is drawn from now on. The area outside of which nothing is drawn is forgotten.
//   In:  r3 device; r4 {left, top, width, height, nearest, farthest, +24 bits}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82168500, device_set_view_area, {
    constexpr uint32_t kWholeArea = 0x82000F84, kWholePicture = 0x820010CC;
    constexpr uint32_t kHowByKind[4] = {0, 0x8001, 0xC003, 0xC003};  // how points are kept when each is drawn more than once
    const uint32_t device = ctx.r3.u32, bits = Load32(ctx.r4.u32 + 24);
    // Points that lie next to each other can be drawn finer. How fine is in two bits of the settings
    Store32(device + 10684, kHowByKind[bits >> 16 & 3]);
    Store32(device + 10368, bits);
    // What the chip doesn't know yet
    Store64(device + 16, Load64(device + 16) | uint64_t(1) << 57);
    Store64(device + 32, Load64(device + 32) | uint64_t(1) << 36);
    Copy(device + 12668, kWholeArea, 16);
    return Call(ctx, base, sub_82168598, device, kWholePicture);
})

// Draws a part of a model, unless the graphics chip already knows that nothing of it can be seen.
//   In:  r3 64 bits that tell one drawn thing from all others; r4 to r7 which part; r8 = 1 it is drawn in any case; r9 is passed on
//   Out: r3 = 1 it can't be seen, or what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821713F0, part_draw_if_visible, {
    constexpr uint32_t kMustForget = 0x828C4838;
    const Whole key{ctx.r3.u64};
    const uint32_t a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32, always = ctx.r8.u32,
                   e = ctx.r9.u32;
    // In an earlier picture it was tested whether anything of it can be seen
    if (always == 0)
        if (const uint32_t hidden = Call(ctx, base, sub_82171508, kQueries, key, a, b, c, d, e); True(hidden))
            return hidden;
    if (Load8(kMustForget) != 0)
    {
        // Something else has changed what the chip does: nothing is known any more
        Store32(0x8281DAB8, 13);
        Store32(0x8281DAB4, 5);
        Store32(0x8281DAB0, 8);
        Store32(0x8281DAAC, 17);
        Call(ctx, base, sub_820800C8, kLastTextures, 0u, 104u);
        Store8(kMustForget, 0);
        Copy(kLastArea, kNoArea, 16);
    }
    return Call(ctx, base, sub_82174580, a, b, c, d, always, e);
})

// Waits until the picture two before this one was shown, so that the game doesn't run away from the screen.
//   In:  r3 which picture is worked on, 64 bits, 0 = don't wait
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821924C0, pictures_wait_for_screen, {
    constexpr uint32_t kShown = 0x830EA118;    // {how many pictures were shown, 64 bits, .., +20 which one was the last}
    constexpr uint32_t kMustPass = 0x828A1EF8; // a picture that must be over, 0 = none
    constexpr uint32_t kEvent = 0x8294A37C;    // the address of an event: a picture was shown
    const uint64_t picture = ctx.r3.u64;
    const int64_t wanted = picture != 0 ? int64_t(picture) - 2 : 0;
    // Only if the screen is running at all
    if (True(Call(ctx, base, sub_82088800)))
    {
        const auto Shown = [] {
            std::atomic_signal_fence(std::memory_order_seq_cst);  // another thread counts: always read it again
            return int64_t(Load64(kShown));
        };
        const auto Wait = [&] {
            if (Load32(kEvent) != 0)
                Call(ctx, base, sub_82081708, Load32(kEvent), kNone, 0u);
        };
        int64_t shown = Shown();
        while (Load32(kMustPass) != 0 && shown == int64_t(Load32(kMustPass)))
        {
            Wait();
            shown = Shown();
        }
        // The next time, this picture must be over
        Store32(kMustPass, Load32(kShown + 20));
        if (wanted > 0 && wanted - shown <= 8)  // much too far away: something is wrong, don't wait
            while (shown < wanted)
            {
                Wait();
                shown = Shown();
            }
    }
    return Call(ctx, base, sub_82192768, Whole{picture});
})

// May two bodies touch each other, as far as the physics know?
//   In:  r3 where to put the answer, one byte; r4 the filter: 8 bytes before it, its base; r5 and r6 the bodies {what it consists
//        of: +12 its kind, ...}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82262370, bodies_may_collide, {
    constexpr uint32_t kIsPhantom = 27;
    const uint32_t out = ctx.r3.u32, filter = ctx.r4.u32, own = filter - 8, first = ctx.r5.u32, second = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t answer = frame.Address(0);
    Store8(answer, 0);
    const auto IsPhantom = [](uint32_t body) { return Load32(body) != 0 && Load32(Load32(body) + 12) == kIsPhantom; };
    // Phantoms are places that only notice what is inside. Two of them never notice each other
    if (IsPhantom(first) && IsPhantom(second))
    {
        Store8(out, 0);
        return out;
    }
    // The first who knows says it; otherwise the physics' own rules count
    if (True(Call(ctx, base, sub_82105678, own, first, second, answer)) || True(Call(ctx, base, sub_82262790, first, second)) ||
        True(Call(ctx, base, sub_82105B40, own, first, second, Load32(second), answer)))
        Store8(out, Load8(answer));
    else
        Store8(out, Load8(Call(ctx, base, sub_82625D40, answer, filter, first, second)) != 0 ? 1 : 0);
    return out;
})

// The script function vs_go_to: sends all characters of a group to a place, from a script that isn't their own.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the group, = 1 wait until they are there, .., the place}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822CAF10, script_vs_go_to, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    const uint32_t thread = TlsElement(ctx, kScriptThreads, threadId, 1316);
    const uint32_t group = Load32(arguments), waits = Load8(arguments + 4);
    GuestFrame frame(ctx, base, 144);
    const uint32_t search = frame.Address(0);  // {this character, ...}
    bool any = false;
    Call(ctx, base, sub_820D4F60, group, search);
    while (Call(ctx, base, sub_820D5040, search) != 0)
    {
        // May this script give orders to the character?
        const uint32_t order = Call(ctx, base, sub_820D5140, Load32(search), threadId, 1u);
        if (order == kNone)
            continue;
        const uint32_t place = Load32(arguments + 8);
        any = true;
        // "Go to this place"
        const uint32_t goal = Call(ctx, base, sub_824FBA58, order, 1u, waits);
        StoreFloat(goal + 4, Real(kZero));
        Store32(goal + 36, place);
    }
    // The script goes on when they have arrived
    if (any && waits != 0)
    {
        Store32(thread + 32, group);
        Store32(thread + 8, uint32_t(-3));
    }
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
})

// Finds the seats near a character that somebody could take, or take somebody out of.
//   In:  r3 character; r4 which kind of seats, -1 = all; r6 = 1 only those with somebody inside, 2 only empty ones; r7 where to put
//        them, 12 bytes each {vehicle, seat, how far}
//   Out: r3 how many
// (name unconfirmed)
H3_REPLACE_INT(82577D68, unit_find_near_seats, {
    constexpr uint32_t kMost = 64, kTaken = 1, kFree = 2;
    const uint32_t kind = ctx.r4.u32, wanted = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 864);
    const uint32_t count = frame.Address(0), seats = frame.Address(16);
    Store16(count, 0);
    // First all seats that are near, at most 64
    Call(ctx, base, sub_8232E920, ctx.r3.u32, seats, count, kMost, 0u);
    const int32_t all = Short(count);
    uint32_t kept = 0;
    for (int32_t i = 0; i < all && kept < kMost; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * 12, vehicle = Load32(entry), seat = Load16(entry + 4);
        // Not the kind that is wanted
        if (!True(Call(ctx, base, sub_82577E80, vehicle, uint32_t(int32_t(int16_t(seat))), kind)))
            continue;
        if (wanted == kTaken || wanted == kFree)
        {
            const bool isTaken = Call(ctx, base, sub_820B5D30, vehicle, seat) != kNone;
            if (isTaken != (wanted == kTaken))
                continue;
        }
        // Keep it
        Copy(out + kept * 12, entry, 12);
        ++kept;
    }
    return kept;
})

// Where does somebody look who sits in a vehicle? In some seats an animation says it, otherwise the character's own eyes.
//   In:  r3 character: +16 vehicle, +424 where it looks, +582 seat; r4 where to put the position; r5 where to put the direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8209A590, unit_get_view, {
    constexpr uint32_t kViewIsAnimated = 0x80, kViewPoint = names::kPrimaryTrigger;
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32, direction = ctx.r5.u32, data = Data(ctx, object);
    // The usual answer: the eyes, and where the character looks
    Call(ctx, base, sub_8209A6A8, object, position);
    Copy(direction, data + 424, 12);
    const uint32_t vehicle = Load32(data + 16);
    // Not in a vehicle
    if (vehicle == kNone)
        return vehicle;
    const uint32_t entry = ObjectEntry(ctx, vehicle);
    // What it hangs on has no seats
    if (!IsUnit(Load8(entry + 3)))
        return vehicle;
    const uint32_t seats = Load32(TagData(Load32(Load32(entry + 12))) + 676);
    // This seat has no view of its own
    if ((Load32(seats + uint32_t(Short(data + 582)) * 228) & kViewIsAnimated) == 0)
        return vehicle;
    GuestFrame frame(ctx, base, 160);
    const uint32_t marker = frame.Address(0);  // {.., +60 a direction, .., +96 a position}
    const uint32_t found = Call(ctx, base, sub_820FCF30, vehicle, kViewPoint, marker, 1u, 0u);
    // The vehicle's model has no such point
    if (int16_t(found) == 0)
        return found;
    Copy(position, marker + 96, 12);
    Copy(direction, marker + 60, 12);
    return found;
})

// Notes that something hit something, for whoever wants to know it later: a sound, a mark, a player's score.
//   In:  r3 a handle; f1 and f2 two numbers; r6 who; r7 and r8 two bytes; r9, r10 and the ninth value: three positions or
//        directions; the tenth value: two small numbers
//   Out: r3 is what the last function leaves, or 0 = there is no room
// (name unconfirmed)
H3_REPLACE_INT(82149478, hit_note_add, {
    constexpr uint32_t kFree = 0x82A33F68, kWaiting = 0x82A33F60;  // lists that several threads may use at the same time
    constexpr uint32_t kUp = 0x8203AB18;
    // The original's registers: r3 the handle, then r4, r5, r6, r7, r8, r9; the two numbers come in registers of their own
    const uint32_t handle = ctx.r3.u32, who = ctx.r4.u32, byte1 = ctx.r5.u32, byte2 = ctx.r6.u32, first = ctx.r7.u32,
                   second = ctx.r8.u32, third = ctx.r9.u32, small = Load32(ctx.r1.u32 + 92);
    const double number1 = ctx.f1.f64, number2 = ctx.f2.f64;
    // Take a free note. Several threads do that at once, so the console has a function that can't be disturbed
    const uint32_t entry = Call(ctx, base, __imp__InterlockedPopEntrySList, kFree);
    if (entry == 0)
        return 0;
    const uint32_t note = entry + 12;
    // Copy everything, because the caller's values will be gone when the note is read
    Store32(entry + 8, handle);
    Store32(entry + 4, 0);
    Copy(note + 8, first, 12);
    Copy(note + 20, second, 12);
    Copy(note + 32, third, 12);
    StoreFloat(note + 44, number1);
    StoreFloat(note + 48, number2);
    Store32(note, who);
    Store8(note + 4, byte1);
    Store8(note + 5, byte2);
    Store16(note + 52, Load16(small));
    Store16(note + 54, Load16(small + 2));
    Call(ctx, base, sub_820D93F8, note + 20, kUp);  // makes it one long
    // Put it with those that wait
    return Call(ctx, base, sub_8259F9E0, kWaiting, entry);
})

// The settings for hiding what lies behind something else have changed, or another level began: forgets what the chip said.
//   In:  nothing
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82150DA0, hidden_tests_check_settings, {
    constexpr uint32_t kWindows = 0x828C46B4, kChoices = 0x828368D0, kMustForget = 0x828C4712;
    const uint32_t windows = kQueries + 0x4702C, isOn = kQueries + 0x47028;
    uint32_t result = ctx.r3.u32;
    const auto Forget = [&] { result = Call(ctx, base, sub_82457040, kQueries); };
    // The screen is split differently now: the answers belong to other views
    if (const uint32_t now = Load32(kWindows); now != Load32(windows))
    {
        Store32(windows, now);
        Forget();
    }
    // A player has turned this off or on in the settings
    const uint32_t wanted = PictureIsForced(ctx) ? 0 : Load32(kChoices) >> 1 & 1;
    if (wanted != Load8(isOn))
    {
        Store8(isOn, wanted);
        Forget();
    }
    // Somebody else says that they are wrong, for example after a new level was loaded
    if (Load8(kMustForget) != 0)
    {
        Forget();
        Store8(kMustForget, 0);
    }
    // Begin to count for this picture
    Store32(kQueries + 0x47020, 0);
    Store32(kQueries + 0x4713C, 0);
    return result;
})

// Chooses the texture for one of the places that shaders read from, unless it is there already.
//   In:  r3 place; r4 the address of the texture: 0 none, -1 none and it isn't sure what is there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82167948, device_choose_texture, {
    const uint32_t place = ctx.r3.u32, texture = Load32(ctx.r4.u32), last = kLastTextures + place * 4;
    const auto Set = [&](uint32_t which) {
        // The bit tells the chip which place has changed; it needs all 64 bits of its register
        const uint64_t bit = HighBit(place + 32);
        return Call(ctx, base, [](PPCContext& ctx, uint8_t* base) {
            ctx.r6.u64 = uint64_t(ctx.r6.u32) << 32 | ctx.r7.u32;
            sub_82167A60(ctx, base);
        }, Load32(kDevice), place, which, uint32_t(bit >> 32), uint32_t(bit));
    };
    // Take away what is there, and remember that this place is unknown
    if (texture == kNone)
    {
        const uint32_t result = Set(0);
        Store32(last, kNone);
        return result;
    }
    // It is there already. Telling the chip costs time, so don't
    if (Load32(last) == texture)
        return place;
    Store32(last, texture);
    return Set(texture);
})

// Creates a list of the menu: there is one for many entries, one for some, and one for few.
//   In:  r4 what the menu's skin says about it: +0 bits
//   Out: r3 the list, or 0 = no memory
// (name unconfirmed)
H3_REPLACE_INT(8248ACD0, list_widget_create, {
    constexpr uint32_t kIsLarge = 0x4000, kIsMedium = 0x2000;
    const uint32_t bits = Load32(ctx.r4.u32);
    // How large it is, its list of functions, and what prepares its entries
    const auto Create = [&](uint32_t size, uint32_t functions, GuestFunction prepareEntries) -> uint32_t {
        // Take memory for it. There may be none left
        const uint32_t widget = Call(ctx, base, sub_82484E90, size, 0u, 0u);
        if (widget == 0)
            return 0;
        // Fill in what all lists have, then what makes it one of this size
        Call(ctx, base, sub_824E4CB0, widget);
        Store32(widget, functions);
        Call(ctx, base, prepareEntries, widget + 296);
        return widget;
    };
    // The three differ in how many entries they have room for
    if ((bits & kIsLarge) != 0)
        return Create(4488, 0x8204E9C0, sub_8248DD88);
    if ((bits & kIsMedium) != 0)
        return Create(1416, 0x8204EA68, sub_8248DE58);
    return Create(584, 0x8204EB10, sub_8248DF28);
})

// Counts how long an AI character that was told to stay has seen its target; when that is over, it may go again.
//   In:  r3 character: +770 how much it knows, +834 it was told to stay, +840 the count, +1196 the target
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82503800, actor_stay_time_update, {
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), count = data + 840;
    // Nobody told it to stay
    if (Load8(data + 834) == 0)
        return actor;
    uint32_t result = actor;
    // Does it know its target well, and is the target still there?
    bool sees = false;
    if (Short(data + 770) >= 5)
    {
        result = Load32(data + 1196);
        if (result != kNone)
        {
            result = Call(ctx, base, sub_820B47C8, result);
            sees = !True(result);
        }
    }
    if (sees)
    {
        const uint32_t settings = Call(ctx, base, sub_820B4630, actor);
        if (settings == 0)
            return settings;
        ppc::FlushModeOff flushModeOff(ctx);
        const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        // It counts up while it sees the target, at most to a limit that its kind of character has
        const int32_t most = int32_t(Single(ticks * Real(settings + 92) + Real(kHalf)));
        if (Short(count) < most)
            Store16(count, Load16(count) + 1);
        return settings;
    }
    // It counts down while it doesn't. At 0 it may go again
    Store16(count, Load16(count) - 1);
    return Short(count) > 0 ? result : Call(ctx, base, sub_8254F518, actor, 0u, 0u);
})

// How far must the camera pull towards a target, so that aiming at it becomes easier?
//   In:  r3 weapon; f1 and f2 are passed on; r4 the direction to the target; r5, r6 and r7 the eyes' own directions: forward,
//        left, up; r10 and the tenth value where to put how much, for both directions
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211FA70, aim_get_pull, {
    constexpr uint32_t kLargestAngle = 0x82000974, kSmallestAngle = 0x82029240;  // 30 degrees up, 45 degrees down
    const uint32_t weapon = ctx.r3.u32, direction = ctx.r4.u32, forward = ctx.r5.u32, left = ctx.r6.u32, up = ctx.r7.u32,
                   out1 = ctx.r10.u32, out2 = Load32(ctx.r1.u32 + 84);
    const double number1 = ctx.f1.f64, number2 = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // How far the target lies in each of the eyes' directions
    const auto Along = [&](uint32_t axis) {
        const double z = Single(Real(axis + 8) * Real(direction + 8));
        return Single(Real(axis) * Real(direction) + Single(Real(axis + 4) * Real(direction + 4) + z));
    };
    // The angle of a point, seen from the middle
    const auto Angle = [&](double y, double x) {
        ctx.f1.f64 = y;
        ctx.f2.f64 = x;
        Call(ctx, base, sub_82081228);
        return Single(ctx.f1.f64);
    };
    const double x = Along(forward), y = Along(left), z = Along(up);
    const double flat = Single(std::sqrt(Single(y * y + Single(x * x))));
    const double height = Angle(z, flat);
    // Too high above the eyes, or too low: don't pull
    if (height > Real(kLargestAngle) || height < Real(kSmallestAngle))
    {
        StoreFloat(out1, Real(kZero));
        StoreFloat(out2, Real(kZero));
        return weapon;
    }
    // How far must one turn to the side for it? Then the weapon's settings say how strong the pull is
    const double turn = std::fabs(Angle(y, x));
    ctx.f1.f64 = number1;
    ctx.f2.f64 = number2;
    ctx.f3.f64 = turn;
    return Call(ctx, base, sub_8211FB90, weapon, direction, forward, left, out1, out2);
})

// Lets the graphics chip read vertices from a buffer.
//   In:  r3 device; r4 which of the places for buffers; r5 the buffer {.., +24 where, +28 how large}, or 0; r6 from which byte on; r7
//        how large a vertex is; r8 which bit says that the chip doesn't know it yet, 64 bits
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214CF40, device_set_vertex_buffer, {
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32, buffer = ctx.r5.u32, offset = ctx.r6.u32, size = ctx.r7.u32;
    const uint64_t bit = ctx.r8.u64;
    GuestFrame frame(ctx, base, 64);
    // Tell the chip where the new one is
    if (buffer != 0)
    {
        const uint32_t start = Load32(buffer + 24) + offset, bytes = Load32(buffer + 28) - offset, place = device + (17 - which) * 8;
        // The chip counts memory differently: some parts of it lie 4096 bytes further
        const uint32_t shift = ((start >> 20) + 512) & 0x1000;
        Store32(place + 1780, bytes);
        Store32(place + 1776, shift + (start & 0x1FFFFFFF));
        Store64(device + 24, Load64(device + 24) | bit);
    }
    // The buffer that was there before may only be changed when the chip has read it
    const uint32_t chosen = device + (which + 3113) * 4, before = Load32(chosen);
    uint32_t result = device;
    if (before != 0)
    {
        if (const uint32_t number = Load32(device + 10908); number != 0)
            Store32(before + 8, number);
        else if ((Load32(device + 10912) & Load32(before)) != 0)
        {
            // This list of commands will be used again: note it there
            uint32_t place = Load32(device + 13508);
            if (place >= Load32(device + 13512))
                place = Call(ctx, base, sub_825AA870, device);
            // The highest bit is whatever lies on the stack; nobody reads it
            Store32(place, (Load32(frame.Address(0)) & 0x80000000) | (before >> 2 & 0x3FFFFFFF));
            Store32(place + 4, kNone);
            Store32(device + 13508, place + 8);
            result = place;
        }
    }
    // Remember it, and how large a vertex is. If that is new, how they are read must be set again as well
    const uint32_t words = size >> 2;
    Store32(chosen, buffer);
    Store8(device + which + 12520, words);
    if (words != 0 && words != Load8(device + which + 11824))
        Store64(device + 16, Load64(device + 16) | 0x80000);
    return result;
})

// Notes for which object the next models are drawn, and which light it gets.
//   In:  f1 how bright; r4 object; r5 to r10 what is known about it, and three more values: a color, and two numbers
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821712D0, models_set_object_light, {
    constexpr uint32_t kShadersFor = 0x8273A15C;  // the object that the shaders' numbers were set for
    constexpr uint32_t kShaders = 0x82025088;     // 49 entries of 20 bytes {when it must be set: 2 = for each object, ...}
    const uint32_t object = ctx.r4.u32, number = ctx.r5.u32, second = ctx.r6.u32, stack = ctx.r1.u32;
    uint32_t result = ctx.r3.u32;
    // Note everything, even if the object is the same: the light may have changed
    Store8(kIsKnown, 1);
    StoreFloat(0x828C4708, ctx.f1.f64);
    Store32(kObject, object);
    Store16(0x827BBAA4, number);
    Store32(0x82737704, second);
    Store16(0x827BBAA8, ctx.r7.u32);
    Store32(0x8273A150, ctx.r8.u32);
    Store16(0x827BBAAC, ctx.r9.u32);
    Store32(0x8273A154, ctx.r10.u32);
    Store32(0x828C470C, Load32(stack + 108));
    Store32(0x8273A158, Load32(stack + 100));
    if (const uint32_t color = Load32(stack + 92); color != 0)
        Copy(kColor, color, 16);
    // Nothing is known about where it is
    const bool isUnknown = (number >> 8 & 0xFF) == 0xFF && second == kNone;
    if (object == kNone || isUnknown || object == Load32(kShadersFor))
        return result;
    // Set all of the shaders' numbers that depend on the object
    for (uint32_t i = 0; i < 49; ++i)
        if (Load32(kShaders + i * 20) == 2)
            result = Call(ctx, base, sub_82175948, i);
    Store32(kShadersFor, object);
    return result;
})

// Chooses all shaders and textures of a material, unless they are chosen already.
//   In:  r3 is passed on; r4 material; r5 and r7 which kind of vertices and which way of drawing; r6 which part; r8 = 1 in any case
//   Out: r3 = 1 it can be drawn
// (name unconfirmed)
H3_REPLACE_INT(82174830, material_choose, {
    const uint32_t a = ctx.r3.u32, material = ctx.r4.u32, vertices = ctx.r5.u32, part = ctx.r6.u32, way = ctx.r7.u32,
                   always = ctx.r8.u32;
    // The same as for the part drawn before? That is often so, since the parts are sorted by material
    const bool isSame = Load8(kLastArea) != 0 && Load32(kLastArea + 4) == material && Load32(kLastArea + 12) == way &&
                        Load32(kLastArea + 8) == vertices;
    if (!isSame || True(always))
    {
        // It has no shaders for this. Now it isn't known what is chosen
        if (!True(Call(ctx, base, sub_8244E660, material, vertices, part, way, always)))
        {
            Copy(kLastArea, kNoArea, 16);
            return 0;
        }
        Store32(kLastArea + 4, material);
        Store32(kLastArea + 12, way);
        Store32(kLastArea + 8, vertices);
    }
    // The textures, and the numbers of this material
    return True(Call(ctx, base, sub_82171F30, a, material, way, always, 0u)) ? 1 : 0;
})

// Prepares to draw what shines by itself.
//   In:  r3 = 1 draw it; r4 = 1 also the lights' own shine
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821764E0, scene_draw_shining, {
    const bool draws = True(ctx.r3.u32), lights = True(ctx.r4.u32);
    Call(ctx, base, sub_82168258, 1u);
    uint32_t result = Call(ctx, base, sub_82167F60);
    if (draws)
    {
        GuestFrame frame(ctx, base, 80);
        const uint32_t switches = frame.Address(0);
        // A switch for the shaders: "only what shines"
        Store32(switches, 1);
        Call(ctx, base, sub_825A31F0, Load32(kDevice), 2u, switches, 1u);
        // Numbers that the shaders read, and which of them the chip doesn't know yet
        const double one = Real(kOne), zero = Real(kZero);
        uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + 6528 + i, one);
        Store64(device + 8, Load64(device + 8) | uint64_t(1) << 55);
        device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + 5568 + i, i < 8 ? zero : one);
        Store64(device, Load64(device) | 64);
        // Now draw all parts that shine
        result = Call(ctx, base, sub_82170A18, 0u, 32u);
    }
    return lights ? Call(ctx, base, sub_82176D70, 0u) : result;
})

// Unpacks data that is packed as in a zip file, until there is no more.
//   In:  r3 the work: +4 where the data is, 0 = where it is unpacked to, +12 where to, +16 how much room, +38984 the result; r4 where to
//        put {where the unpacked data begins, how much}, or 0
//   Out: r3 = 1 it is complete
// (name unconfirmed)
H3_REPLACE_INT(822AF918, packed_data_unpack, {
    constexpr uint32_t kDone = 1, kIsRunning = 0x80;
    const uint32_t work = ctx.r3.u32, out = ctx.r4.u32, status = work + 38984, bits = work + 38980, place = work + 12,
                   room = work + 16, start = Load32(place);
    const uint32_t stream = work + 6164;  // {where the read size goes, where the written size goes, 0, 0, from, to, room, .., +32 .. }
    GuestFrame frame(ctx, base, 80);
    const uint32_t written = frame.Address(0), read = frame.Address(4);
    // Not begun yet, or not complete
    if (Load32(status) == 0)
        do
        {
            // Say from where to where, and how much room there is
            const uint32_t to = Load32(place), space = Load32(room), from = Load32(work + 4);
            Store32(read, 0);
            Store32(stream, read);
            Store32(written, space);
            Store32(stream + 8, 0);
            Store32(stream + 12, 0);
            Store8(bits, (Load8(bits) & 0x3F) | kIsRunning);
            Store32(stream + 4, written);
            Store32(stream + 16, from != 0 ? from : to);
            Store32(stream + 20, to);
            Store32(stream + 24, space);
            // Unpack a piece
            if (const uint32_t unpacker = Load32(stream + 36); unpacker != 0)
                Call(ctx, base, sub_8259FE40, unpacker);
            const uint32_t count = Load32(written), result = Load32(stream + 32);
            Store32(status, result);
            // The data is broken
            if (int32_t(result) < 0)
                break;
            // Go on behind what was written
            Store32(place, Load32(place) + count);
            Store32(room, Load32(room) - count);
        } while (Load32(status) != kDone);
    // Tell the caller what there is now
    if (out != 0 && Load32(status) == kDone)
    {
        Store32(out, start);
        Store32(out + 4, Load32(place) - start);
    }
    // Give back what the unpacking needed
    Call(ctx, base, sub_82317420, work + 6192);
    return Load32(status) == kDone ? 1 : 0;
})

// Lets a character go berserk (a brute that has lost its armor, for example): the animation for that, and it puts its weapon away.
//   In:  r3 character: +362 where the part of its data for actions is; r4 the wish: +4 for how many ticks
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8237C0E8, action_berserk_begin, {
    constexpr uint32_t kBlend = 0x8203385C, kIsOver = 1;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), ticks = data + uint32_t(Short(data + 362)) + 80;
    GuestFrame frame(ctx, base, 96);
    Store16(ticks, Load8(ctx.r4.u32 + 4));
    // If it flinches at the moment, that is over
    if (const uint32_t slot = Call(ctx, base, sub_82355EC8, object, actions::kHardPing); slot != 0)
        Call(ctx, base, sub_820DD8D8, object, slot, 1u);
    const uint32_t wish = frame.Address(0);  // {two bits, +4 task, action, +12 how it holds itself, animation, +20 how long it blends, two bits}
    // Which animation, and for which action
    Store8(wish + 1, 0);
    Store8(wish + 25, 0);
    Store8(wish + 24, 0);
    StoreFloat(wish + 20, Real(kBlend));
    Store32(wish + 8, actions::kBerserk);
    Store32(wish + 4, motor_tasks::kBipedAnimation);
    Store32(wish + 16, 52);  // "go_berserk"
    Store32(wish + 12, 226);  // "current"
    Store8(wish, 1);
    bool begins = true;
    if (Call(ctx, base, sub_8233E620, object, wish) == 2)
    {
        // It has begun: is its animation still going on?
        const uint32_t slot = Call(ctx, base, sub_82355EC8, object, actions::kBerserk);
        begins = slot != 0 && (Load16(Call(ctx, base, sub_82102240, object, slot) + 46) & kIsOver) == 0;
    }
    // It puts its weapon away, if the wish says for how long it is berserk
    if (begins && Load16(ticks) != 0)
        Call(ctx, base, sub_8237E9A8, object, 1u);
    return 1;
})

// A character is in the air and falls faster and faster: does it have to be noted that the fall will hurt?
//   In:  r3 character: +358 where the data about its movement is {.., +30 how many ticks it falls}, +392 bits, +1169 the last note
//   Out: r3 = 1 it was noted
// (name unconfirmed)
H3_REPLACE_INT(82385110, biped_fall_update, {
    constexpr uint32_t kCanBeHurt = 2, kNoteAfter = 0x82022518, kLongestFall = 0x8202908C;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), falls = data + uint32_t(Short(data + 358)) + 30;
    const bool canBeHurt = (Load32(data + 392) & kCanBeHurt) != 0;
    // Count the ticks. It is one byte, so stop at the largest number
    if (Byte(falls) < 127)
        Store8(falls, Load8(falls) + 1);
    // This kind of character can fall as deep as it wants
    if (!canBeHurt)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t time = TlsSlot(ctx, kGameTime), noted = data + 1169;
    const int32_t ticks = int32_t(Single(Single(double(Short(time + 4))) * Real(kNoteAfter) + Real(kHalf)));
    // For a player, it was noted a moment ago
    if (Load32(data + 380) != kNone && Byte(noted) >= ticks)  // a player's
        return 0;
    // How many seconds is that? Short falls don't hurt
    if (!(Single(Real(time + 8) * Single(double(Byte(falls)))) > Real(kLongestFall)))
        return 0;
    // Is there really nothing below that would catch it?
    if (!True(Call(ctx, base, sub_82384E48, object)))
        return 0;
    Store8(noted, uint32_t(ticks));
    return 1;
})

// Notes the place that an AI character shall go to, as the only one to choose from.
//   In:  r3 character: +880 which place, -1 = none, +920 to +936 where it is
//   Out: r3 = 1 there is one, and one can stand there
// (name unconfirmed)
H3_REPLACE_INT(825626B0, actor_choose_ordered_place, {
    constexpr uint32_t kChoice = 0x828A1E84, kIsChosen = 0x828C4956;
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor);
    // It has no such order
    if (Load8(data + 880) == 0xFF)
        return 0;
    Call(ctx, base, sub_820B33D8, actor);
    // One can't stand there
    if (!True(Call(ctx, base, sub_820B36B8, data + 936)))
        return 0;
    // Write the place down in the same form as places that were searched for
    Store16(kChoice + 20, 0xFFFF);
    Store32(kChoice + 24, Load32(data + 936));
    Copy(kChoice, data + 920, 16);
    const double zero = Real(kZero);
    StoreFloat(kChoice + 28, zero);
    StoreFloat(kChoice + 32, zero);
    // Which part of the zone it is only counts if it is the same zone
    const uint32_t part = Byte(data + 880) == Short(kChoice + 24) ? uint32_t(Load8(data + 881)) : kNone;
    StoreFloat(kChoice + 36, zero);
    Store16(kChoice + 22, part);
    Store16(kChoice + 18, 0);
    Store16(kChoice + 16, 64);
    Store8(kIsChosen, 1);
    return 1;
})

// Asks for the players' saved files anew when somebody has signed in or out, one question at a time.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820A6CF8, saved_files_update, {
    // {.., +880 the job that asks, +884 the answer, .., +1788 the job is done, +1792 must ask}
    constexpr uint32_t kState = 0x8296E058, kJob = kState + 880, kIsDone = kState + 1788, kMustAsk = kState + 1792;
    constexpr uint32_t kIsSignedIn = 0x82948F79, kSaving = 0x829E7980, kAskFunction = 0x821E5CD0;
    GuestFrame frame(ctx, base, 304);
    uint32_t job = Load32(kJob);
    // Somebody has signed in or out
    if (Load8(kMustAsk) != 0 && Load8(kIsSignedIn) != 0)
    {
        // Only if the last question is answered, and nothing is being written at this moment
        const bool isRunning = job != kNone && Load32(kIsDone) == 0;
        const bool isSaving = Load8(kSaving + 1) != 0 && Load8(kSaving) != 0;
        if (!isRunning && !isSaving)
        {
            const uint32_t values = frame.Address(0);
            // Another thread asks, because a memory card is slow
            Store32(values, 0);
            Store32(values + 4, kState + 884);
            job = Call(ctx, base, sub_8219EC48, 5u, values, 8u, kAskFunction, kIsDone, 1u);
            Store32(kJob, job);
            if (job != kNone)
                Store8(kMustAsk, 0);
        }
    }
    // It is answered: forget the job
    if (job != kNone && Load32(kIsDone) == 1)
        Store32(kJob, kNone);
    // Now the other direction: write the settings, if they have changed
    return Call(ctx, base, sub_821E5BF0, job);
})

// Begins with an empty list of what is drawn in this picture.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82162838, models_begin_picture, {
    constexpr uint32_t kLists = 740;  // slot: {.., +0x4000 how many parts, .., then two numbers for each step of the picture}
    constexpr uint32_t kCount = 0x4000, kStart = 0x3C004, kIsFull = 0x3C008, kStep = 0x3C00C, kEnds = 0x3C010, kStarts = 0x3C028;
    // All the counts back to 0
    Store32(0x828C4844, 0);
    Store32(0x82730E4C, 0);
    Store16(0x82865334, 0);
    Store16(0x827BEAC0 + 2056, 0);
    Store32(kSteps + 6276, 0);
    Store32(kSteps + 30856, 0);
    Store16(kDrawnParts + 1032, 0);
    for (uint32_t i = 30912; i < 30924; i += 4)  // no shader and no textures are chosen
        Store32(kSteps + i, kNone);
    for (const uint32_t i : {30860, 30864, 30888})
        Store32(kSteps + i, 0);
    Call(ctx, base, sub_82162958, 1u);
    const uint32_t lists = TlsSlot(ctx, kLists);
    Store32(lists + kCount, 0);
    Store32(lists + kStart, 0);
    Store8(lists + kIsFull, 0);
    Store32(lists + kStep, kNone);
    // The first step begins
    const uint32_t step = Load32(lists + kStep) + 1;
    Store32(lists + kStep, step);
    Store32(lists + kEnds + step * 4, 0);
    Store32(lists + kStarts + Load32(lists + kStep) * 4, Load32(lists + kStart));
    return Call(ctx, base, sub_821638F8, 1u);
})

// Gives a player's character the colors of its player or its team.
//   In:  r3 player; r4 character
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821D8198, player_color_object, {
    constexpr uint32_t kMultiplayer = 2;
    const uint32_t player = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object),
                   playerData = TlsElement(ctx, kPlayers, player, 880);
    // The character's own note of its team
    if (IsUnit(Load8(data + 154)))
        Store32(data + 376, Load32(playerData + 312));
    // In the campaign there are no teams
    uint32_t team = 0;
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
        team = True(Call(ctx, base, sub_82277EE8, player)) ? Load32(playerData + 312) : kNone;
    GuestFrame frame(ctx, base, 96);
    const uint32_t hasColors = frame.Address(0), colors = frame.Address(16);  // three colors, three floats each
    Call(ctx, base, sub_8220AF70, player, playerData + 112, team, colors, hasColors);
    // It keeps the colors that its model has
    if (Load8(hasColors) == 0)
        return Call(ctx, base, sub_8231EC30, object, 0u, 0u);
    // First, second and third color
    Call(ctx, base, sub_8231C6F8, object, 0u, colors);
    Call(ctx, base, sub_8231C6F8, object, 1u, colors + 12);
    return Call(ctx, base, sub_8231C6F8, object, 2u, colors + 24);
})

// Cuts the surface of the visible water into finer triangles, the nearer the finer, so that it can have waves. The graphics chip
// does that
// and keeps the result in the memory, for water_draw.
//   In:  r3 = 1 a switch for the shaders
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8244BC20, water_tessellate, {
    constexpr uint32_t kIsOn = 0x8272CDCA;
    const uint32_t how = ctx.r3.u32;
    // It is switched off
    if (Load8(kIsOn) == 0)
        return how;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // Get the chip ready for that. Both sides count
    PrepareDepthDrawing(ctx, base);
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 0u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    // Tell the shaders about the switch (their number 104), then let it go through all water that can be seen
    const uint32_t switches = frame.Address(8);
    Store32(switches, how & 0xFF);
    Call(ctx, base, sub_825A31F0, Load32(kDevice), 104u, switches, 1u);
    return Call(ctx, base, sub_8244C170, entry_points::kWaterTessellation, 3u);
})

// Gets several pieces of memory of the same size, all or none.
//   In:  r3 store: +2620 and more {the first free piece, .., how many are free, .., how many in use} for each size, +0x384D50 a lock; r4
//        where to put the pieces; r5 how many; r6 how large each
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821039B0, block_store_take_many, {
    const uint32_t store = ctx.r3.u32, out = ctx.r4.u32, lock = store + 0x384D50;
    const int32_t count = int32_t(ctx.r5.u32), size = int32_t(ctx.r6.u32);
    Call(ctx, base, sub_822605B0, lock);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t piece = Call(ctx, base, sub_82103AE8, store, uint32_t(size), 0u);
        Store32(out + uint32_t(i) * 4, piece);
        // Got one
        if (piece != 0)
            continue;
        // No more room: give the others back, from the last one on
        for (int32_t j = i - 1; j >= 0; --j)
        {
            const uint32_t place = out + uint32_t(j) * 4, given = Load32(place);
            // Which list that size belongs to: small sizes have a table, large ones go up in steps of 1024
            const uint32_t list = size > 512 ? Load32(store + uint32_t(((size - 1) >> 10) + 818) * 4)
                                             : uint32_t(Byte(store + uint32_t(size) + 2756));
            const uint32_t used = store + (list + 832) * 4, free = store + (list + 0xE1373) * 4, first = store + (list + 655) * 4;
            // One less in use, one more free, and it is the first of the free ones now
            Store32(used, Load32(used) - 1);
            Store32(free, Load32(free) + 1);
            Store32(given, Load32(first));
            Store32(first, given);
            Store32(place, 0);
        }
        break;
    }
    Store64(lock + 40, ~uint64_t(0));  // nobody has it
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
})

// Sorts the parts of models that are drawn in this step, and lists those that are drawn into the depth first.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821660F8, parts_sort_step, {
    constexpr uint32_t kCompare = 0x824498D0;                          // a function
    constexpr uint32_t kDepthCount = 0x8281DC64, kDepthList = 0x82825548, kIsForDepth = 8;
    const auto First = [] { return Load32(kSteps + 30864 + Load32(kSteps + 30860) * 4); };
    const auto Count = [] { return uint32_t(Load16(kDrawnParts + 1032)); };
    uint32_t result = ctx.r3.u32;
    Store32(kDepthCount, 0);
    const uint32_t first = First(), parts = Count() - first;
    // Sort them so that those with the same material follow each other: changing it costs time
    if (parts >= 2)
        result = Call(ctx, base, sub_82163258, kDrawnParts + first * 2, parts, kCompare, Load32(kDrawnParts + 1036));
    for (int32_t i = int32_t(First()); i < int32_t(Count()); ++i)
    {
        result = kSteps + 68;
        // The part {.., +4 which kind of model, +6 which section, +8 which part of it}
        const uint32_t part = kSteps + 132 + uint32_t(Load16(kDrawnParts + uint32_t(i) * 2)) * 12;
        const uint32_t kind = Load32(kSteps + 68 + uint32_t(Byte(part + 4)) * 4);
        const uint32_t section = Load32(kind + 8) + uint32_t(Load16(part + 6)) * 76;
        const uint32_t piece = Load32(section + 4) + uint32_t(Load16(part + 8)) * 16;
        // This one isn't drawn into the depth first
        if ((Load8(piece + 13) & kIsForDepth) == 0)
            continue;
        const uint32_t count = Load32(kDepthCount);
        Store32(kDepthList + count * 4, uint32_t(i));
        Store32(kDepthCount, count + 1);
    }
    return result;
})
