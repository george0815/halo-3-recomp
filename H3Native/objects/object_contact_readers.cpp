// What happens when things touch (two contacts are the same if the same objects and materials touch), and some others:
// weapons in both hands, sizes of sprites, crouching, how many decals may lie next to each other.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(821071C8, objects_collide_fully);
H3_GAME_FUNCTION(82113D78, ai_point_near_or_facing);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kZero = 0x8202251C;  // 0.0

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    constexpr uint32_t kUnitKinds = 4099;

    uint32_t ArrayElement(uint32_t array, uint32_t handle)
    {
        return Element(array, handle, Load32(array + 36));
    }

    // The squared distance of two points, summed the original's way.
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        // By Pythagoras: the sum of the three squares. Without the root it is as good for comparing
        double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // Two pairs, in either order.
    bool SamePair(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        return (a == c && b == d) || (a == d && b == c);
    }

    struct ContactKey
    {
        uint32_t objects[2];
        uint32_t materials[2];  // as s16
        bool terrain;
        uint32_t region;
        uint32_t kind;
    };

    bool SameContact(const ContactKey& a, const ContactKey& b)
    {
        bool materials = SamePair(a.materials[0], a.materials[1], b.materials[0], b.materials[1]);
        // With the ground, the materials are enough
        if (a.terrain || b.terrain)
            return a.terrain && b.terrain && materials;
        return materials && SamePair(a.objects[0], a.objects[1], b.objects[0], b.objects[1]) && a.region == b.region
            && a.kind == b.kind;
    }
}

// Gives an entry of a table that is made of three parts: the level's own one, and two that were made while the game ran.
//   In:  r3 {the table's definition, and the two other parts}; r4 its handle: the lower half is its place in all three together
//   Out: r3 = its address (88 bytes each), or 0
// (name unconfirmed)
H3_REPLACE_INT(8221C388, joined_table_get_by_handle, {
    uint32_t tables = ctx.r3.u32, definition = Load32(tables), built = Load32(definition + 8);
    uint32_t index = ctx.r4.u32 & 0xFFFF;
    // In the first list
    if (int32_t(index) < int32_t(built))
        return Load32(definition + 12) + index * 88;
    // In the second: count from its start
    uint32_t array = Load32(Load32(tables + 4)), rest = index - built;
    if (int32_t(rest) >= 0 && int32_t(rest) < int32_t(Load32(array + 60)))
        return Load32(array + 68) + (rest & 0xFFFF) * 88;
    // In the third
    rest = index - (Load32(array + 32) + built);
    array = Load32(Load32(tables + 8));
    if (int32_t(rest) >= 0 && int32_t(rest) < int32_t(Load32(array + 60)))
        return Load32(array + 68) + (rest & 0xFFFF) * 88;
    return 0;
})

// Whether another actor nearby attacks the same enemy and is nearer to it: then this one can stay back.
//   In:  r3 actor {+108 its group, +1196 its target}; f1 how far this one is away
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82570A10, clump_has_closer_actor, {
    ppc::FlushModeOff flushModeOff(ctx);
    double distance = ctx.f1.f64;
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize), closer = 0;
    // It has no target, or is alone
    if (Load32(data + 1196) == kNone || Load32(data + 108) == kNone)
        return 0;
    // Who is the target? Each actor has a record of its own (60 bytes) about the same thing
    uint32_t prop = Load32(TlsElement(ctx, tls::kPropReferences, Load32(data + 1196), 60) + 12);
    uint32_t handle = Load32(TlsElement(ctx, tls::kClumps, Load32(data + 108), 264) + 32);
    for (uint32_t steps = 0, next = 0; handle != kNone; handle = next, steps++)
    {
        // Too many: the list must be going round in a circle
        if (steps > 0x4000)
            return std::nullopt;
        uint32_t other = TlsElement(ctx, tls::kActors, handle, kActorSize);
        next = Load32(other + 112);
        // Not itself; not one that is switched off; and only with a target
        if (other == data || Load8(other + 7) != 0 || Load32(other + 1196) == kNone)
            continue;
        uint32_t reference = TlsElement(ctx, tls::kPropReferences, Load32(other + 1196), 60);
        // The same target, and it does behavior 25 (it charges, probably)
        if (Load32(reference + 12) != prop || (Call(ctx, base, actor_find_behavior_depth, handle, 25u) & 0xFFFF) == 0xFFFF)
            continue;
        if (Real(reference + 52) < distance)
            closer = 1;
    }
    return closer;
})

// Whether a weapon is one of two that somebody holds in both hands.
//   In:  r3 weapon
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82100748, weapon_is_dual_wielded, {
    uint32_t weapon = ctx.r3.u32, unit = Load32(Data(ctx, weapon) + 16);
    if (unit == kNone)
        return 0;
    uint32_t data = Data(ctx, unit);
    // 4099 is the bits of all unit types: only they have hands
    if ((objects::ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 154))))) & kUnitKinds) == 0)
        return 0;
    int32_t right = int8_t(Load8(data + 602)), left = int8_t(Load8(data + 603));
    // One hand is empty
    if (right == -1 || left == -1)
        return 0;
    // +608 is where the four weapons are, that is 152 words
    return Load32(data + uint32_t(right + 152) * 4) == weapon || Load32(data + uint32_t(left + 152) * 4) == weapon
        ? 1u : 0u;
})

// Whether two contacts are the same: then one sound or cloud of dust is enough for both.
//   In:  r3, r4 the objects that touch, r5, r6 those of the other contact; r7, r8 materials, r9, r10 the other's;
//        more on the stack
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82249388, contact_keys_match, {
    auto material = [](uint32_t value) { return uint32_t(int32_t(int16_t(uint16_t(value)))); };
    // The other arguments are on the caller's stack
    uint32_t frame = ctx.r1.u32;
    ContactKey a{{ctx.r3.u32, ctx.r4.u32}, {material(ctx.r7.u32), material(ctx.r8.u32)}, Load8(frame + 103) != 0,
        Load32(frame + 116), Load32(frame + 84)};
    ContactKey b{{ctx.r5.u32, ctx.r6.u32}, {material(ctx.r9.u32), material(ctx.r10.u32)}, Load8(frame + 111) != 0,
        Load32(frame + 124), Load32(frame + 92)};
    return SameContact(a, b) ? 1u : 0u;
})

// Whether an effect that runs already (a scraping sound, say) belongs to a new contact, and can simply go on.
//   In:  r3 effect; r4 contact; r5 1 when it also has to be near
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82249278, contact_effect_matches, {
    uint32_t effect = ctx.r3.u32, contact = ctx.r4.u32, kind = Load8(contact + 1);
    bool near = (ctx.r5.u32 & 0xFF) != 0;
    // Not the same kind
    if (kind != Load32(effect + 4))
        return 0;
    auto material = [](uint32_t address) { return uint32_t(Short(address)); };
    ContactKey a{{Load32(effect + 44), Load32(effect + 48)}, {material(effect + 52), material(effect + 54)},
        Load8(effect + 18) != 0, material(effect + 176), uint32_t(int32_t(int8_t(Load8(effect + 17))))};
    ContactKey b{{Load32(contact + 4), Load32(contact + 16)}, {material(contact + 12), material(contact + 24)},
        Load8(contact + 56) != 0, material(contact + 60), Load32(contact + 52)};
    if (!SameContact(a, b))
        return 0;
    // Is the new place near the old one, and does it face the same way?
    if (near)
    {
        GuestFrame buffer(ctx, base, 64);
        uint32_t place = Call(ctx, base, ai_point_near_or_facing, effect + 124, effect + 112, contact + 28, contact + 40,
            buffer.Address(0));
        if ((place & 0xFF) == 0)
            return 0;
    }
    if (kind == 3)
        return 1;
    // Do the two really hit each other?
    uint32_t collide = Call(ctx, base, objects_collide_fully, b.objects[0], b.objects[1]);
    return (collide & 0xFF) != 0 ? 1u : 0u;
})

// Some things needn't be done in every tick, only in every 2nd or 5th, say. This chooses in which ones, so that the
// work is spread evenly.
//   In:  r3 the present choice, or NONE; r4 every how many ticks; f1 how much work it is
//   Out: r3 = which one, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82330758, update_phase_choose, {
    ppc::FlushModeOff flushModeOff(ctx);
    int32_t current = ctx.r3.s32, period = ctx.r4.s32;
    if (period <= 0)
        return kNone;
    // Begin with the present choice, or by the time
    int32_t start = current != -1 ? current : period - int32_t(Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12)) % period;
    uint32_t costs = objects::TlsSlot(ctx, tls::kObjectSchedule) + 512, result = kNone;
    // A very large number, so that the first one is better
    double least = Real(0x82021694);
    for (int32_t i = 0; i < period; i++)
    {
        int32_t phase = (i + start) % period;
        if (phase >= 30)
            continue;
        if (phase < 0)
            return std::nullopt;
        double sum = 0.0;
        // Its own work doesn't count against the place where it is now
        double own = phase == current ? ctx.f1.f64 : 0.0;
        int32_t count = 0;
        // How much work was there in the last 30 ticks, if one takes only these?
        for (int32_t tick = phase; tick < 30; tick += period, count++)
            sum = Single(Single(Real(costs + uint32_t(tick) * 4) - own) + sum);
        double average = Single(sum / double(count));
        if (average < least)
        {
            least = average;
            result = uint32_t(phase);
        }
    }
    return result;
})

// Gives how large a sprite (a picture that always faces the camera) has to be drawn, so that its picture without the
// border has a certain size.
//   In:  r3 {+16 bitmap, +68 list}; r4 which entry; f1 the size
//   Out: f1 = the scale, or 0
// (name unconfirmed)
H3_REPLACE_FLOAT(82367D40, sprite_scale_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t record = ctx.r3.u32, tag = Load32(record + 16);
    if (tag == kNone)
        return 0.0f;
    uint32_t bitmap = objects::RawTagAddress(tag);
    int32_t sequence = Short(Load32(record + 68) + ctx.r4.u32 * 64 + 12);
    if (sequence < 0 || sequence >= int32_t(Load32(bitmap + 84)))
        return 0.0f;
    // From the sequence to its first sprite, and from that to the picture
    uint32_t sprites = Load32(bitmap + 88) + uint32_t(sequence) * 64;
    if (Load32(sprites + 52) == 0)
        return 0.0f;
    // The sprite says which picture it is on; that number has to be in the list
    uint32_t sprite = Load32(sprites + 56);
    int32_t index = Short(sprite);
    if (bitmap == 0 || index < 0 || index >= int32_t(Load32(bitmap + 96)))
        return 0.0f;
    uint32_t image = Load32(bitmap + 100) + uint32_t(index) * 48;
    if (image == 0)
        return 0.0f;
    // A sprite is a part of a picture, from left to right between 0 and 1. How many pixels is that? Without the
    // border on both sides
    double wide = Single(Real(sprite + 12) - Real(sprite + 8));
    double border = Single(double(Short(bitmap + 6)) * Real(0x820242D8));  // 2.0
    double pixels = Single(Single(wide * double(Short(image + 4)) - border) - Real(kOne));
    return pixels > Real(kZero) ? float(Single(ctx.f1.f64 / pixels)) : 0.0f;
})

// Gives how loud a spoken line is at a certain moment. The mouth of the speaker moves by it.
//   In:  r3 sound; r4 pitch range; r5 which permutation; r6 moment
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(821F66E0, sound_permutation_envelope_get, {
    uint32_t tables = Load32(kSoundTags), definition = objects::RawTagAddress(ctx.r3.u32);
    auto word = [](uint32_t value) { return int32_t(int16_t(uint16_t(value))); };
    int32_t permutation = word(ctx.r5.u32), step = word(ctx.r6.u32);
    if (permutation < 0)
        return 0.0f;
    // From the sound to its pitch range; how many permutations has it? (In 6 bits; which 6 depends on the language)
    uint32_t range = Load32(Load32(tables + 64) + uint32_t(Short(definition + 6) + word(ctx.r4.u32)) * 12 + 8);
    uint32_t count = Load8(kSoundTagsAreWide) != 0 ? range >> 26 : range >> 20 & 0x3F;
    if (permutation >= int32_t(count))
        return 0.0f;
    // The lower 20 bits are the first one's number. Moving up and down again fills the rest with the sign
    uint32_t first = uint32_t(int32_t(range << 12) >> 12);
    int32_t which = int8_t(Load8(Load32(tables + 76) + (first + uint32_t(permutation)) * 16 + 15));
    // From there to the list of the line's loudness, one byte for each moment
    uint32_t extra = Load32(Load32(tables + 176) + uint32_t(Short(definition + 18) * 12) + 4);
    uint32_t envelope = Load32(extra + 24) + uint32_t(which) * 16;
    int32_t length = int32_t(Load32(envelope + 4));
    if (length <= 0)
        return 0.0f;
    // Not before the beginning, not after the end
    step = step > 0 ? step : 0;
    step = step < length - 1 ? step : length - 1;
    double value = Load8(Load32(envelope) + Load32(extra + 12) + uint32_t(step));
    // Dividing by 255 makes 0 to 1 of the byte
    return float(Single(value * Real(0x82039294)));  // 1 / 255
})

// Gives how much further a biped crouches, or stands up, in this tick.
//   In:  r3 biped {+880 how far it crouches now: 0 stands, 1 fully; +372 flag 0x400000 wants to crouch}
//   Out: f1 = how much; below 0 it stands up
// (name unconfirmed)
H3_REPLACE_FLOAT(8236E968, biped_crouch_step_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32), actor = Load32(data + 364);
    // How fast? The definition says it, but a script that commands its actor can say something else
    double speed = Real(objects::RawTagAddress(Load32(data)) + 880), one = Real(kOne);
    if (actor != kNone)
    {
        uint32_t actorData = TlsElement(ctx, tls::kActors, actor, kActorSize), style = Load32(actorData + 2688);
        if (style != kNone && Load8(actorData + 7) == 0)
        {
            if (double own = Real(TlsElement(ctx, tls::kCommandScripts, style, 392) + 284); own > Real(kZero))
                speed = own;
        }
    }
    // How much can it be in one tick?
    double crouch = Real(data + 880), step = Single(Real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * speed);
    double left = Single(one - crouch);
    // Down, but not further than 1; or up, but not further than 0
    if ((Load32(data + 372) >> 22 & 1) == 0)
        step = -(step < crouch ? step : crouch);
    else
        step = step < left ? step : left;
    // In this state it happens at once
    if (Load8(data + 1218) == 6 && (Load32(data + 1224) >> 4 & 1) != 0)
        step = left > one ? one : left;
    return float(step);
})

// Chooses the trick that the driver of an alien fighter (a Banshee) wants, by where the stick is pushed.
//   In:  r3 vehicle {+392 what the driver presses, +496 forward, +500 to the side, +1096 bit 8 it may do tricks}
//   Out: r3 = 0 none, 1 and 2 a roll to one side or the other, 3 a loop
// (name after what it does; the kind of vehicle is known from vehicle_step, 0x820F1B88, and from its tag)
H3_REPLACE_INT(82373F00, fighter_choose_trick, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Data(ctx, ctx.r3.u32);
    // It can't do tricks now, or the driver doesn't want one
    if ((Load16(data + 1096) & 8) == 0 || (Load32(data + 392) & 0x800) != 0)
        return 0;
    double across = Real(data + 496), along = Real(data + 500);
    // The stick has to be pushed nearly as far as it goes: 0.75 forward or back, 0.7 to the side
    if (!(std::fabs(across) > Real(0x82022B14)) && !(std::fabs(along) > Real(0x820226CC)))
        return 0;
    constexpr uint32_t kAngles = 0x820587AC;  // {355, 5, 216, 144 and 720 degrees, .., 360}
    ctx.f1.f64 = along;
    ctx.f2.f64 = across;
    // The angle of the stick: 0 is forward. Add two full circles, and take what is left after dividing by one: 0 to 360
    Call(ctx, base, game_atan2);
    ctx.f1.f64 = Single(Single(ctx.f1.f64) + Real(kAngles + 16));
    // A full circle, as a number of 64 bits
    uint64_t turn = uint64_t(Load32(kAngles + 20)) << 32 | Load32(kAngles + 24);
    std::memcpy(&ctx.f2.f64, &turn, sizeof(turn));
    Call(ctx, base, game_fmod);
    double angle = Single(ctx.f1.f64), limit = Real(kAngles + 12);
    // Back: a loop. Forward: nothing. Else a roll to one side or the other
    if (!(angle < limit) && !(angle > Real(kAngles + 8)))
        return 3;
    if (angle < Real(kAngles + 4) || angle > Real(kAngles))
        return 0;
    return !(angle < Real(kZero)) && !(angle > limit) ? 1u : 2u;
})

// Whether two objects hit each other with all of their shape. Some living beings only have a simple shape.
//   In:  r3 and r4 the objects; NONE is the level itself
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821071C8, objects_collide_fully, {
    auto collides = [&](uint32_t object) {
        // 2049 is the bits 0 and 11: bipeds and creatures. All others always do
        if (object == kNone || (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 2049) == 0)
            return true;
        // Their physics body has a flag for it
        return (Load32(Element(Load32(kPhysicsBodies), Load32(Data(ctx, object) + 160), 144) + 4) & 0x100) != 0;
    };
    return collides(ctx.r3.u32) && collides(ctx.r4.u32) ? 1u : 0u;
})

// Whether there is room for one more decal (a bullet hole, a splash) at a place, or already too many of the same
// kind.
//   In:  r3 {+4 the definition}; r4 place
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8222FF00, decal_has_room, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t definition = objects::RawTagAddress(Load32(ctx.r3.u32 + 4)), point = ctx.r4.u32;
    uint32_t decals = objects::TlsSlot(ctx, tls::kDecalSystems), handle = kNone;
    double most = double(float(double(Load32(definition + 4)))), near = 0.0;
    // 0 means as many as you like
    if (!(most > Real(kZero)))
        return 1;
    // How near do others have to be to count?
    double reach = Single(Single(Real(definition + 32) - Real(definition + 8)) + Real(definition + 32));
    while ((handle = h3::native::cseries::DataNextHandle(decals, handle)) != kNone)
    {
        uint32_t decal = ArrayElement(decals, handle);
        // Another kind
        if (objects::RawTagAddress(Load32(decal + 4)) != definition)
            continue;
        if (!(DistanceSquared(decal + 64, point) > Single(reach * reach)))
            near += 1.0;
    }
    return near < most ? 1u : 0u;
})

// Whether a point is inside a piece of the level's geometry (a crate or a rock that is built in many times).
//   In:  r3 level data; r4 which piece; r5 flags; r6 point
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8228A790, structure_instance_contains, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t tables = ctx.r3.u32, index = ctx.r4.u32, flags = ctx.r5.u32, point = ctx.r6.u32;
    uint32_t instance = Load32(Load32(tables + 4) + 436) + index * 120, own = Load16(instance + 54);
    uint32_t definition = Load32(Load32(tables + 8) + 16) + uint32_t(Short(instance + 52) * 184);
    // Some pieces don't count: they have no collision, or it isn't there for this question
    if ((own & 2) != 0 || ((flags & 0x400) != 0 && (own & 4) != 0) || int32_t(Load32(definition + 80)) <= 0)
        return 0;
    // Is it there at the moment?
    if (uint32_t built = Load32(tables + 16); (flags & 0x40) != 0 && built != 0)
        if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(built + 84))
            || Load16(Load32(built + 88) + index * 4) == 0xFFFF)
            return 0;
    // A quick test first: is it in the ball around it?
    if (DistanceSquared(instance + 64, point) > Single(Real(instance + 76) * Real(instance + 76)))
        return 0;
    GuestFrame buffer(ctx, base, 32);
    // The point as seen from the piece. Then ask its tree of planes: NONE means "in no free space", so inside
    Call(ctx, base, matrix4x3_inverse_transform_point, instance, point, buffer.Address(0));
    return Call(ctx, base, bsp3d_find_leaf, definition + 20, 0u, buffer.Address(0)) == kNone ? 1u : 0u;
})
