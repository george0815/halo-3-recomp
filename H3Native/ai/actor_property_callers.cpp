// Actor property-test callers (docs/ROADMAP.md 6.4 AI; addresses
// 820C8-8253C): behavior impulse checks that read the actor's retreat /
// cover character properties (actor_get_retreat_properties 820C8F30 /
// actor_get_cover_properties 820C3870, verified H3_REPLACE_INT natives,
// actor_queries.cpp) and fill an impulse record, a prop-target counter
// update over object getters, and firing-state writers (Batch 38: over
// actor_weapon_lacks_flag_24 820B4560 with actor_get_weapon 820AE510,
// actor_reset_firing_state_full 8252CDD8 and
// actor_set_flags_1720_2616_bits_8_14 820BF208, inlined as their
// originals / natives store), decompiled as H3_REPLACE_STORES
// (replace.h). The property getters are inlined as their originals read
// guest memory (actor_get_style 820B4710 inside them, frameless): the
// style's attitude (u16 +34) indexes the first character up the parent
// chain whose block count is positive (the first element when the index
// isn't below the count); their frame (LR, r31 as the caller holds it at
// the bl, back chain) is recorded below ours. object_try_and_get_and_
// verify_type 820AC748 and prop_get_object 820C00C0 are frameless leaves
// inlined the same way. Float compares follow the recompiled branches
// (NaN as there) and decline in flush mode (ppc::FlushModeOn). Reads that
// follow a store go through a StoreOverlay. Names are guesses ("name
// unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;

    constexpr uint32_t kElements = 68;         // data array: the elements
    constexpr uint32_t kTlsActors = 92;        // 2700-byte actors
    constexpr uint32_t kTlsPropRefs = 104;     // 60-byte prop references
    constexpr uint32_t kTlsSquads = 132;       // 176-byte squads
    constexpr uint32_t kTlsProps = 144;        // 196-byte props
    constexpr uint32_t kTlsScripts = 148;      // 392-byte command scripts
    constexpr uint32_t kTlsObjects = 168;      // 16-byte object headers (+3 type, +12 data)
    constexpr uint32_t kTlsGameTime = 188;     // +12 the game tick

    // lis -32131 - 244 = 0x827CFF0C: the tag table (8-byte entries, +4).
    constexpr uint32_t kTagTable = 0x827CFF0C;
    // lis -32141 - 11432 = 0x8272D358 (+984: a record, +4 / +8 words),
    // - 8268 = 0x8272DFB4 (a key word); lis -32119 + 32360 = 0x82897E68 (a
    // mask word); lis -31978 - 1100 = 0x8315FBB4 (+8: flags, bit 18).
    constexpr uint32_t kGlobals = 0x8272D358;
    constexpr uint32_t kKey = 0x8272DFB4;
    constexpr uint32_t kMask = 0x82897E68;
    constexpr uint32_t kFlags = 0x8315FBB4;
    // lis -32254 + 11712 = 0x82022DC0 (0.5).
    constexpr uint32_t kRealHalf = 0x82022DC0;

    // Walks longer than this (parent chains, character parents) are stale.
    constexpr uint32_t kMaxChain = 0x10000;

    uint32_t TlsArray(const PPCContext& ctx, uint32_t slot) { return objects::TlsSlot(ctx, slot); }

    uint32_t Element(const StoreOverlay& memory, uint32_t array, uint32_t handle, uint32_t size)
    {
        return memory.Load32(array + kElements) + (handle & 0xFFFF) * size;
    }

    uint32_t Tag(const StoreOverlay& memory, uint32_t datum)
    {
        return memory.Load32(memory.Load32(kTagTable) + ((datum << 3) & 0x7FFF8) + 4);
    }

    // __savegprlr_N at sp with rN .. r31 from the entry registers.
    void SaveGprLr(StoreOverlay& memory, const PPCContext& ctx, int first)
    {
        const PPCRegister* registers[] = { &ctx.r14, &ctx.r15, &ctx.r16, &ctx.r17, &ctx.r18, &ctx.r19, &ctx.r20, &ctx.r21,
            &ctx.r22, &ctx.r23, &ctx.r24, &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
        for (int n = first; n <= 31; n++)
            cseries::StoreRegister(memory, ctx.r1.u32 - 8 * uint32_t(33 - n), registers[n - 14]->u64);
        memory.Store32(ctx.r1.u32 - 8, uint32_t(ctx.lr));
    }

    // actor_get_style (820B4710): the command script's style when it sets
    // one with an address, else the squad's (0 for none).
    uint32_t ActorStyle(const StoreOverlay& memory, const PPCContext& ctx, uint32_t actor)
    {
        uint32_t script = memory.Load32(actor + 2688);
        if (script != 0xFFFFFFFF)
        {
            uint32_t element = Element(memory, TlsArray(ctx, kTlsScripts), script, 392);
            if (memory.Load8(element + 337) != 0)
            {
                uint32_t style = Tag(memory, memory.Load32(element + 340));
                if (style != 0)
                    return style;
            }
        }
        uint32_t squad = memory.Load32(actor + 48);
        if (squad == 0xFFFFFFFF)
            return 0;
        uint32_t style = memory.Load32(Element(memory, TlsArray(ctx, kTlsSquads), squad, 176) + 164);
        if (style == 0xFFFFFFFF)
            return 0;
        return Tag(memory, style);
    }

    // A character-properties getter (820C8F30: count +264, elements +268,
    // 88 bytes; 820C3870: +252 / +256, 84) called at sp with return
    // address lr and r31 as at the bl: LR, r31 and the back chain (96
    // bytes) recorded. The element, 0 for none; nullopt for a runaway
    // parent chain.
    std::optional<uint32_t> PropertiesCall(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r31,
        uint32_t actorHandle, uint32_t countOffset, uint32_t size)
    {
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 96, sp);
        uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
        uint32_t character = memory.Load32(actor + 92);
        uint32_t style = ActorStyle(memory, ctx, actor);
        uint32_t attitude = style != 0 ? memory.Load16(style + 34) : 0;
        for (uint32_t steps = 0; character != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t definition = Tag(memory, character);
            if (int32_t(memory.Load32(definition + countOffset)) > 0)
            {
                int32_t index = int16_t(attitude);
                if (index < int32_t(memory.Load32(definition + countOffset)))
                    return uint32_t(index) * size + memory.Load32(definition + countOffset + 4);
                return memory.Load32(definition + countOffset + 4);
            }
            character = memory.Load32(definition + 16);
        }
        return 0u;
    }

    constexpr uint32_t kRetreatCount = 264;
    constexpr uint32_t kRetreatBytes = 88;
    constexpr uint32_t kCoverCount = 252;
    constexpr uint32_t kCoverBytes = 84;

    float Real(const StoreOverlay& memory, uint32_t address) { return memory.LoadFloat(address); }

    // The impulse record's stores: +40 = the prop reference, u16 +44 =
    // kind, byte +36 = 1.
    void StoreImpulse(StoreOverlay& memory, uint32_t out, uint32_t reference, uint16_t kind)
    {
        memory.Store32(out + 40, reference);
        memory.Store16(out + 44, kind);
        memory.Store8(out + 36, 1);
    }

    // object_try_and_get_and_verify_type (820AC748): the object's data
    // when the handle is live and its type bit is in mask, else 0.
    uint32_t ObjectTry(const StoreOverlay& memory, const PPCContext& ctx, uint32_t handle, uint32_t mask)
    {
        uint32_t array = TlsArray(ctx, kTlsObjects);
        if (handle == 0xFFFFFFFF)
            return 0;
        int32_t index = int32_t(handle & 0xFFFF);
        if (index >= int32_t(memory.Load32(array + 56)))
            return 0;
        uint32_t header = memory.Load32(array + 36) * uint32_t(index) + memory.Load32(array + kElements);
        int32_t salt = int16_t(memory.Load16(header));
        if (salt == 0 || salt != (int32_t(handle) >> 16))
            return 0;
        if ((objects::ShiftBit(memory.Load8(header + 3)) & mask) == 0)
            return 0;
        return memory.Load32(header + 12);
    }

    // The object's data by handle (16-byte headers, +12).
    uint32_t ObjectData(const StoreOverlay& memory, uint32_t objectsData, uint32_t handle)
    {
        return memory.Load32(objectsData + ((handle << 4) & 0xFFFF0) + 12);
    }

    // The top of handle's parent chain (+16 links); NONE stays NONE.
    std::optional<uint32_t> RootObject(const StoreOverlay& memory, uint32_t objectsData, uint32_t handle)
    {
        uint32_t root = 0xFFFFFFFF;
        for (uint32_t steps = 0; handle != 0xFFFFFFFF; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = handle;
            handle = memory.Load32(ObjectData(memory, objectsData, handle) + 16);
        }
        return root;
    }

    // prop_get_object (820C00C0): the prop's object (TLS 144 +8) itself
    // when it isn't byte +154 marked, its type is in 0x1003, it has a
    // parent and its s16 +582 seat's word in the parent definition's +676
    // 228-byte entries has bit 11; else the top of its parent chain.
    std::optional<uint32_t> PropGetObject(const StoreOverlay& memory, const PPCContext& ctx, uint32_t prop)
    {
        uint32_t handle = memory.Load32(Element(memory, TlsArray(ctx, kTlsProps), prop, 196) + 8);
        uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
        uint32_t header = objectsData + ((handle << 4) & 0xFFFF0);
        uint32_t object = memory.Load32(header + 12);
        if (memory.Load8(object + 154) == 0 && (objects::ShiftBit(memory.Load8(header + 3)) & 0x1003) != 0)
        {
            uint32_t parent = memory.Load32(object + 16);
            int32_t seat = int16_t(memory.Load16(object + 582));
            if (parent != 0xFFFFFFFF && seat != -1)
            {
                uint32_t parentObject = ObjectData(memory, objectsData, parent);
                uint32_t definition = Tag(memory, memory.Load32(parentObject));
                uint32_t word = memory.Load32(memory.Load32(definition + 676) + uint32_t(seat) * 228);
                if (((word >> 11) & 1) != 0)
                    return handle;
            }
        }
        return RootObject(memory, objectsData, handle);
    }
}

// actor_retreat_impulse_check(r3 actor, r4 out) -> 82 when the retreat
// impulse fires, else -1: __savegprlr_29 and the 112-byte frame recorded;
// retreat properties (820C8F30 inlined, r31 = the actor element); the
// actor's prop reference +1196 not NONE, the properties set, actor +1432
// not below properties +12 (`blt` skips: NaN fires), the record at
// 0x8272D358 +984: +8 != 0x8272DFB4's word and (+4 & 0x82897E68's word) ==
// that mask, 0x8315FBB4 +8 bit 18 set -> out +40 = the reference, u16 +44
// = 35, byte +36 = 1 (name unconfirmed).
H3_REPLACE_STORES(820CA5D0, actor_retreat_impulse_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820CA604, actorRegister, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF || *properties == 0)
        return 0xFFFFFFFFu;
    if (Real(memory, actor + 1432) < Real(memory, *properties + 12))
        return 0xFFFFFFFFu;
    uint32_t record = memory.Load32(kGlobals + 984);
    if (memory.Load32(record + 8) == memory.Load32(kKey))
        return 0xFFFFFFFFu;
    uint32_t mask = memory.Load32(kMask);
    if ((memory.Load32(record + 4) & mask) != mask)
        return 0xFFFFFFFFu;
    if (((memory.Load32(kFlags + 8) >> 18) & 1) == 0)
        return 0xFFFFFFFFu;
    StoreImpulse(memory, out, reference, 35);
    return 82u;
})

// actor_retreat_prop_impulse_check(r3 actor, r4 out) -> 82 or -1:
// __savegprlr_28 and the 128-byte frame recorded; retreat properties
// (r31 = the TLS block) set, prop reference +1196 not NONE, actor byte
// +832 clear, the reference's (TLS 104) s8 +28 in [1, 2] and its +52
// below properties +16 (`bge` skips: NaN doesn't fire) -> out +40 = the
// reference, u16 +44 = 38, byte +36 = 1 (name unconfirmed).
H3_REPLACE_STORES(820CA6A8, actor_retreat_prop_impulse_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    std::optional<uint32_t> properties = PropertiesCall(memory, ctx, frame, 0x820CA6DC, tls, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF || memory.Load8(actor + 832) != 0)
        return 0xFFFFFFFFu;
    uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
    int32_t kind = int8_t(memory.Load8(element + 28));
    if (kind < 1 || kind > 2)
        return 0xFFFFFFFFu;
    if (!(Real(memory, element + 52) < Real(memory, *properties + 16)))
        return 0xFFFFFFFFu;
    StoreImpulse(memory, out, reference, 38);
    return 82u;
})

// actor_retreat_danger_impulse_check(r3 actor, r4 out) -> 82 or -1:
// __savegprlr_29 and the 112-byte frame recorded; retreat properties (r31
// = r4) set and actor +1008 not above properties +4 (`bgt` skips: NaN
// fires) -> out +40 = the actor's +1196, u16 +44 = 39, byte +36 = 1 (name
// unconfirmed).
H3_REPLACE_STORES(820C8EB0, actor_retreat_danger_impulse_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 112, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C8EE4, ctx.r4.u64, ctx.r3.u32, kRetreatCount, kRetreatBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    if (Real(memory, actor + 1008) > Real(memory, *properties + 4))
        return 0xFFFFFFFFu;
    StoreImpulse(memory, out, memory.Load32(actor + 1196), 39);
    return 82u;
})

// actor_cover_prop_impulse_check(r3 actor, r4 out) -> 66 or -1:
// __savegprlr_28 and the 128-byte frame recorded; actor bytes +834 /
// +832 clear, +835 bit 0 clear, prop reference +1196 not NONE, cover
// properties (820C3870 inlined, r31 = the TLS block) set, the
// reference's s8 +28 in [1, 2] and its +52 below properties +56 (`bge`
// skips: NaN doesn't fire) -> out bytes +12 / +13 = 4 / 8, u16 +16 = 75
// (name unconfirmed).
H3_REPLACE_STORES(8253C568, actor_cover_prop_impulse_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t tls = objects::Load32(ctx.r13.u32);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    if (memory.Load8(actor + 834) != 0 || memory.Load8(actor + 832) != 0 || (memory.Load8(actor + 835) & 1) != 0)
        return 0xFFFFFFFFu;
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    std::optional<uint32_t> properties = PropertiesCall(memory, ctx, frame, 0x8253C5D0, tls, ctx.r3.u32, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
    int32_t kind = int8_t(memory.Load8(element + 28));
    if (kind < 1 || kind > 2)
        return 0xFFFFFFFFu;
    if (!(Real(memory, element + 52) < Real(memory, *properties + 56)))
        return 0xFFFFFFFFu;
    memory.Store8(out + 12, 4);
    memory.Store8(out + 13, 8);
    memory.Store16(out + 16, 75);
    return 66u;
})

// actor_prop_target_counter_update(r3 object, r4 target): __savegprlr_28
// and the 128-byte frame recorded. o = the object's data; its +372
// object (any type, 820AC748) with byte +154 clear and an actor (+364,
// TLS 92) whose +1720 bit 15 is clear, s32 +2336 > 0, u16 +2342 == 1 and
// prop reference +2344 not NONE, and game time - +2336 >= s16 o +502:
// match = single(o +436 + 0.5) > actor +2332 (NaN: no) ? 1 : (r4 an
// object and the top of its parent chain is prop_get_object(the
// reference's +12) (820C00C0)); match -> u16 +2340 - 2 (0 below 0), else
// + 1. r3 = the last getter's result, as the original leaves it (name
// unconfirmed).
H3_REPLACE_STORES(8251DF08, actor_prop_target_counter_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
    uint32_t object = ObjectData(memory, objectsData, ctx.r3.u32);
    uint32_t result = ObjectTry(memory, ctx, memory.Load32(object + 372), 0xFFFFFFFF);
    if (result == 0 || memory.Load8(result + 154) != 0)
        return result;
    uint32_t actorHandle = memory.Load32(result + 364);
    if (actorHandle == 0xFFFFFFFF)
        return result;
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
    if ((memory.Load32(actor + 1720) & 0x8000) != 0)
        return result;
    int32_t since = int32_t(memory.Load32(actor + 2336));
    if (since <= 0 || memory.Load16(actor + 2342) != 1)
        return result;
    uint32_t reference = memory.Load32(actor + 2344);
    if (reference == 0xFFFFFFFF)
        return result;
    int32_t delay = int16_t(memory.Load16(object + 502));
    int32_t elapsed = int32_t(memory.Load32(TlsArray(ctx, kTlsGameTime) + 12) - uint32_t(since));
    if (elapsed < delay)
        return result;
    double reach = Single(double(Real(memory, object + 436)) + double(objects::LoadFloat(kRealHalf)));
    bool match = true;
    if (!(reach > double(Real(memory, actor + 2332))))
    {
        result = ObjectTry(memory, ctx, ctx.r4.u32, 0xFFFFFFFF);
        if (result == 0)
            match = false;
        else
        {
            std::optional<uint32_t> root = RootObject(memory, objectsData, ctx.r4.u32);
            if (!root)
                return std::nullopt;
            uint32_t propReference = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
            std::optional<uint32_t> propObject = PropGetObject(memory, ctx, memory.Load32(propReference + 12));
            if (!propObject)
                return std::nullopt;
            result = *propObject;
            match = *root == *propObject;
        }
    }
    uint16_t counter = memory.Load16(actor + 2340);
    if (!match)
    {
        memory.Store16(actor + 2340, uint16_t(counter + 1));
        return result;
    }
    int32_t value = int16_t(uint16_t(counter - 2));
    memory.Store16(actor + 2340, uint16_t(value));
    if (value < 0)
        memory.Store16(actor + 2340, 0);
    return result;
})

namespace
{
    // actor_get_weapon (820AE510, frameless) as its original reads guest
    // memory: an actor in a vehicle (byte +901, +912 not NONE) gets the
    // vehicle's weapon (s8 +602 index into the words at +608) unless that
    // is NONE; else its unit's (+20) the same way; NONE for none.
    uint32_t ActorWeapon(const StoreOverlay& memory, uint32_t objectsData, uint32_t actor)
    {
        auto weaponOf = [&](uint32_t object) -> uint32_t {
            uint32_t data = ObjectData(memory, objectsData, object);
            int32_t index = int8_t(memory.Load8(data + 602));
            if (index == -1)
                return 0xFFFFFFFF;
            return memory.Load32(data + uint32_t(index + 152) * 4);
        };
        if (memory.Load8(actor + 901) != 0 && memory.Load32(actor + 912) != 0xFFFFFFFF)
        {
            uint32_t weapon = weaponOf(memory.Load32(actor + 912));
            if (weapon != 0xFFFFFFFF)
                return weapon;
        }
        uint32_t unit = memory.Load32(actor + 20);
        if (unit == 0xFFFFFFFF)
            return 0xFFFFFFFF;
        return weaponOf(unit);
    }

    // actor_weapon_lacks_flag_24 (820B4560) called at sp with return
    // address lr, as its original reads guest memory: LR and the back
    // chain (96 bytes) recorded; 1 when the actor has a weapon whose
    // definition's byte +428 bit 0 is clear and its unit (if any) lacks
    // object byte +21 bit 1, else 0.
    uint32_t WeaponLacksFlag24Call(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint32_t actorHandle)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
        uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), actorHandle, 2700);
        uint32_t weapon = ActorWeapon(memory, objectsData, actor);
        uint32_t result = 0;
        if (weapon != 0xFFFFFFFF)
        {
            uint32_t definition = Tag(memory, memory.Load32(ObjectData(memory, objectsData, weapon) + 0));
            result = ~uint32_t(memory.Load8(definition + 428)) & 1;
        }
        if (result != 0)
        {
            uint32_t unit = memory.Load32(actor + 20);
            if (unit != 0xFFFFFFFF && (memory.Load8(ObjectData(memory, objectsData, unit) + 21) & 2) != 0)
                result = 0;
        }
        return result;
    }
}

// actor_firing_state_from_prop_reference(r3 actor, r4 record) -> r3 as
// it came, or actor_weapon_lacks_flag_24's result when it ran. With a
// prop reference (+1196, TLS 104 60-byte element): its byte +30 high
// nibble as a signed << 24 below 0x10000000 (`blt`) -> state 3; else
// 820B4560 (inlined, its frame below ours at LR 0x825499F8) set ->
// bytes +1663 / +1636 = 1, state 4; clear -> state 3 when byte +1836 is
// set and u16 +1828 == 1, else 4; +1516 = 2, u16 +1512 = the state. Then
// the record's s16 +36 above 0 is decremented unless that +1836 / +1828
// test holds. __savegprlr_27 and the 128-byte frame recorded (name
// unconfirmed: +1512 / +1516 look like the firing state, as 8252CDD8).
H3_REPLACE_STORES(82549990, actor_firing_state_from_prop_reference, {
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    SaveGprLr(memory, ctx, 27);
    memory.Store32(frame, sp);
    auto actorAt = [&] { return Element(memory, TlsArray(ctx, kTlsActors), handle, 2700); };
    auto pinned = [&](uint32_t actor) { return memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1; };
    uint32_t result = handle;
    uint32_t actor = actorAt();
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference != 0xFFFFFFFF)
    {
        uint32_t element = Element(memory, TlsArray(ctx, kTlsPropRefs), reference, 60);
        int32_t nibble = int32_t((uint32_t(memory.Load8(element + 30)) << 24) & 0xF0000000u);
        uint16_t state;
        if (nibble < 0x10000000)
        {
            state = 3;
            memory.Store32(actor + 1516, 2);
        }
        else
        {
            result = WeaponLacksFlag24Call(memory, ctx, frame, 0x825499F8, handle);
            if ((result & 0xFF) != 0)
            {
                memory.Store8(actor + 1663, 1);
                memory.Store8(actor + 1636, 1);
                state = 4;
                memory.Store32(actor + 1516, 2);
            }
            else
            {
                bool held = pinned(actor);
                memory.Store32(actor + 1516, 2);
                state = held ? 3 : 4;
            }
        }
        memory.Store16(actor + 1512, state);
    }
    int32_t count = int16_t(memory.Load16(record + 36));
    if (count > 0 && !pinned(actorAt()))
        memory.Store16(record + 36, uint16_t(count - 1));
    return result;
})

// actor_firing_state_reset_with_target(r3 actor, r4 record) -> r3 as it
// came: record bytes +46 set and +42 clear -> u16 +50 (actor byte +896
// set) or +48 + 1; actor_reset_firing_state_full (8252CDD8, frameless,
// inlined as its native: u16 +1512 = 4, +1516 = 2, byte +1567 = 1 when
// +1836 / +1828 == 1, bytes +1627 / +1636 / +1630 = 1, u16 +1406 = 0);
// byte +1567 = 1; record byte +47 set -> bytes +1592 / +1593 / +1595 = 1,
// +1596 / +1600 = record +52 / +56 words, +1604 / +1608 = record +60 /
// +64 reals, +1612 = +1196 (read first), record byte +46 = 1, +47 = 0,
// u16 +48 / +50 = 0. LR, r31 and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8252E118, actor_firing_state_reset_with_target, {
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 96, sp);
    auto actorAt = [&] { return Element(memory, TlsArray(ctx, kTlsActors), handle, 2700); };
    uint32_t actor = actorAt();
    if (memory.Load8(record + 46) != 0 && memory.Load8(record + 42) == 0)
    {
        uint32_t counter = memory.Load8(actor + 896) != 0 ? record + 50 : record + 48;
        memory.Store16(counter, uint16_t(memory.Load16(counter) + 1));
    }
    // 8252CDD8 (its actor reread after the first two stores).
    uint32_t reset = actorAt();
    memory.Store16(reset + 1512, 4);
    memory.Store32(reset + 1516, 2);
    uint32_t again = actorAt();
    if (memory.Load8(again + 1836) != 0 && memory.Load16(again + 1828) == 1)
        memory.Store8(reset + 1567, 1);
    memory.Store8(reset + 1627, 1);
    memory.Store8(reset + 1636, 1);
    memory.Store8(reset + 1630, 1);
    memory.Store16(reset + 1406, 0);
    memory.Store8(actor + 1567, 1);
    if (memory.Load8(record + 47) == 0)
        return handle;
    memory.Store8(actor + 1592, 1);
    memory.Store8(actor + 1593, 1);
    memory.Store8(actor + 1595, 1);
    uint32_t reference = memory.Load32(actor + 1196);
    memory.Store32(actor + 1596, memory.Load32(record + 52));
    memory.Store32(actor + 1600, memory.Load32(record + 56));
    memory.Store32(actor + 1604, objects::FloatRegisterBits(memory.Load32(record + 60)));
    uint32_t second = objects::FloatRegisterBits(memory.Load32(record + 64));
    memory.Store32(actor + 1612, reference);
    memory.Store32(actor + 1608, second);
    memory.Store8(record + 46, 1);
    memory.Store8(record + 47, 0);
    memory.Store16(record + 48, 0);
    memory.Store16(record + 50, 0);
    return handle;
})

// actor_firing_state_from_order(r3 actor, r4 order) -> r3 as it came:
// order byte +12 == 5 and its s16 +16 in [0, 35) -> the 16-byte row's +4
// word (0x820237B4 + 16 index) == 1 -> actor byte +1628 = 1 and
// actor_set_flags_1720_2616_bits_8_14(r3, 1) (820BF208, frameless,
// inlined as its native: +1720 |= 0x100, +2616 |= 0x4000); then a unit
// (+20 not NONE) -> u16 +1512 = 3, +1516 = 5, +1520 .. +1528 = the
// unit's +96 .. +104 words. LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(825483F8, actor_firing_state_from_order, {
    // lis -32254 + 14256 + 4 = 0x820237B4: 35 rows of 16 bytes, +0 here.
    constexpr uint32_t kOrderRows = 0x820237B4;
    uint32_t handle = ctx.r3.u32, order = ctx.r4.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 96, sp);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), handle, 2700);
    if (memory.Load8(order + 12) != 5)
        return handle;
    int32_t index = int16_t(memory.Load16(order + 16));
    if (index < 0 || index >= 35)
        return handle;
    if (memory.Load32(kOrderRows + (uint32_t(index) << 4)) == 1)
    {
        memory.Store8(actor + 1628, 1);
        uint32_t flagged = Element(memory, TlsArray(ctx, kTlsActors), handle, 2700);
        memory.Store32(flagged + 1720, memory.Load32(flagged + 1720) | 0x100);
        memory.Store32(flagged + 2616, memory.Load32(flagged + 2616) | 0x4000);
    }
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == 0xFFFFFFFF)
        return handle;
    uint32_t objectsData = memory.Load32(TlsArray(ctx, kTlsObjects) + kElements);
    uint32_t data = ObjectData(memory, objectsData, unit);
    memory.Store16(actor + 1512, 3);
    memory.Store32(actor + 1516, 5);
    for (uint32_t o = 0; o < 12; o += 4)
        memory.Store32(actor + 1520 + o, memory.Load32(data + 96 + o));
    return handle;
})

namespace
{
    // actor_engage_delay_roll's body (82533728) called with the stack
    // pointer sp, return address lr and the caller's r31 (what its frame
    // records), the actor handle and the record register (r4, 64 bits):
    // what it stores, and r3. nullopt: decline.
    std::optional<uint32_t> EngageDelayRoll(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t lr, uint64_t r31,
        uint32_t actorHandle, uint64_t recordRegister)
    {
        // lis -32252 - 26648 = 0x820397E8 (7.0), - 4 = 0x820397E4 (6.0); lis
        // -32254 + 11712 = 0x82022DC0 (0.5), - 2212 = 0x8202251C (0.0); lis
        // -32256 + 2868 = 0x82000B34 (1/65535).
        constexpr uint32_t kRealSix = 0x820397E4;
        constexpr uint32_t kRealSeven = 0x820397E8;
        constexpr uint32_t kRealZero = 0x8202251C;
        constexpr uint32_t kRealInverse65535 = 0x82000B34;
        constexpr uint32_t kTlsSeed = 700;
        constexpr uint32_t kEngageCount = 216;
        constexpr uint32_t kEngageBytes = 40;
        uint32_t record = uint32_t(recordRegister), frame = sp - 112;
        memory.Store32(sp - 8, lr);
        cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(frame, sp);
        std::optional<uint32_t> properties =
            PropertiesCall(memory, ctx, frame, 0x82533740, recordRegister, actorHandle, kEngageCount, kEngageBytes);
        if (!properties)
            return std::nullopt;
        double low = double(objects::LoadFloat(kRealSix)), high = double(objects::LoadFloat(kRealSeven));
        if (*properties != 0)
        {
            double zero = double(objects::LoadFloat(kRealZero));
            double second = double(Real(memory, *properties + 8));
            if (second > zero)
            {
                double first = double(Real(memory, *properties + 4));
                if (first > zero)
                {
                    low = second;
                    high = first;
                }
            }
        }
        double range = Single(high - low);
        uint32_t seedAt = TlsArray(ctx, kTlsSeed);
        uint32_t time = TlsArray(ctx, kTlsGameTime);
        uint32_t seed = memory.Load32(seedAt) * 0x19660D + 0x3C6EF35F;
        memory.Store32(seedAt, seed);
        uint32_t random = seed >> 16;
        int64_t ticks = int16_t(memory.Load16(time + 4));
        cseries::StoreRegister(memory, frame + 80, uint64_t(random));
        cseries::StoreRegister(memory, frame + 88, uint64_t(ticks));
        double r = Single(Single(double(random)) * double(objects::LoadFloat(kRealInverse65535)));
        double value = Single(r * range + low);
        double scaled = Single(value * Single(double(ticks)) + double(objects::LoadFloat(kRealHalf)));
        if (std::isnan(scaled))
            return std::nullopt;
        int32_t delay = ppc::Fctiwz(scaled);
        memory.Store32(frame + 80, uint32_t(delay));
        memory.Store16(record + 36, uint16_t(memory.Load32(frame + 80)));
        return *properties;
    }
}

// actor_engage_delay_roll(r3 actor handle, r4 record) -> the engage
// properties (actor_get_engage_properties 820BF098: the attitude element of
// character +216 / +220, 40 bytes; inlined as PropertiesCall, LR
// 0x82533740, r31 = r4): low / high = 6.0 / 7.0 (0x820397E4 / E8), or
// properties +8 / +4 when both are above 0.0 (`ble`: NaN keeps the
// defaults); the TLS 700 seed x 0x19660D + 0x3C6EF35F stored, r = its high
// half (std at frame +80), n = TLS 188's s16 +4 (std at frame +88); u16
// record +36 = fctiwz(single(single(single(r) x 1/65535) x (high - low) +
// low) x n + 0.5) (stfiwx at frame +80). LR, r31 and the 112-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(82533728, actor_engage_delay_roll, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return EngageDelayRoll(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r31.u64, ctx.r3.u32, ctx.r4.u64);
})

// actor_engage_delay_start(r3 actor handle, r4 record) -> 1: record bytes
// +40 = 0, +42 = 1; u16 +38 = fctiwz(single(single(TLS 188 s16 +4) x 0.2 +
// 0.5)) (std of the s16 at frame +80, stfiwx back over it; fmadds as
// recompiled, unfused); byte +41 = actor (TLS 92, 2700 bytes) +1720 bit 2
// clear, +43 = +816 bit 14 clear; then EngageDelayRoll (82533728, LR
// 0x825333F4, r31 as on entry). LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(82533350, actor_engage_delay_start, {
    // lis -32253 + 14428 = 0x8203385C (0.2).
    constexpr uint32_t kRealFifth = 0x8203385C;
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t handle = ctx.r3.u32, record = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 96;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t time = TlsArray(ctx, kTlsGameTime);
    uint32_t actor = memory.Load32(TlsArray(ctx, kTlsActors) + 68) + (handle & 0xFFFF) * 2700;
    memory.Store8(record + 40, 0);
    memory.Store8(record + 42, 1);
    int64_t ticks = int16_t(memory.Load16(time + 4));
    cseries::StoreRegister(memory, frame + 80, uint64_t(ticks));
    double scaled = Single(Single(double(ticks)) * double(objects::LoadFloat(kRealFifth)) + double(objects::LoadFloat(kRealHalf)));
    if (std::isnan(scaled))
        return std::nullopt;
    memory.Store32(frame + 80, uint32_t(ppc::Fctiwz(scaled)));
    memory.Store16(record + 38, uint16_t(memory.Load32(frame + 80)));
    memory.Store8(record + 41, uint8_t(((~memory.Load32(actor + 1720)) >> 2) & 1));
    memory.Store8(record + 43, uint8_t(((~memory.Load32(actor + 816)) >> 14) & 1));
    if (!EngageDelayRoll(memory, ctx, frame, 0x825333F4, ctx.r31.u64, handle, ctx.r4.u64))
        return std::nullopt;
    return 1u;
})

namespace
{
    constexpr uint32_t kTlsPropTargets = 360;  // 256-byte prop target records (+116 the reference's state)
    constexpr uint32_t kEngageCount = 216;     // actor_get_engage_properties 820BF098: +216 / +220, 40 bytes
    constexpr uint32_t kEngageBytes = 40;
    // lis -32254 + 9500 = 0x8202251C (0.0), - 12 = 0x82022510 (0.8), + 820
    // = 0x82022850 (10.0).
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealPointEight = 0x82022510;
    constexpr uint32_t kRealTen = 0x82022850;

    // prop_reference_get_target_record (820AF9F0, frameless): the TLS 360
    // record of +20 (+4 into it), or the +12 prop's element + 84 when +20
    // is NONE.
    uint32_t TargetRecord(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        uint32_t target = memory.Load32(reference + 20);
        if (target != 0xFFFFFFFF)
            return memory.Load32(TlsArray(ctx, kTlsPropTargets) + kElements) + ((target << 8) & 0x00FFFF00) + 4;
        return Element(memory, TlsArray(ctx, kTlsProps), memory.Load32(reference + 12), 196) + 84;
    }

    // The reference's target state: TLS 360 record of +20 plus 116 as a
    // 64-bit register sum; 0 when +20 is NONE or the record is 0.
    uint64_t TargetState(const StoreOverlay& memory, const PPCContext& ctx, uint32_t reference)
    {
        uint32_t target = memory.Load32(reference + 20);
        if (target == 0xFFFFFFFF)
            return 0;
        uint64_t record = uint64_t(memory.Load32(TlsArray(ctx, kTlsPropTargets) + kElements)) + ((target << 8) & 0x00FFFF00);
        if (uint32_t(record) == 0)
            return 0;
        return record + 116;
    }
}

// actor_cover_target_impulse_check(r3 actor, r4 out) -> 66 when the
// impulse fires, else -1: __savegprlr_28 and the 128-byte frame recorded.
// Actor byte +834 clear, prop reference +1196 (TLS 104) not NONE; its
// target record (820AF9F0, inlined) and target state (TLS 360 record of
// +20, + 116; +20 NONE or a 0 state -> -1); state +64 not below 0.8
// (`blt`: NaN passes); the record's +68 not NONE -> reference +52 below
// 10.0 (`bge` fails on NaN); cover properties (820C3870 inlined, r31 =
// 0xFFFFFFFF8202251C as lis / addi leave it) set, their +68 above 0.0
// (`ble`) and state +68 not below it (`blt`) -> out bytes +12 / +13 = 4 /
// 8, u16 +16 = 78 (name unconfirmed).
H3_REPLACE_STORES(820C3950, actor_cover_target_impulse_check, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, out = ctx.r4.u32;
    SaveGprLr(memory, ctx, 28);
    memory.Store32(frame, sp);
    uint32_t actor = Element(memory, TlsArray(ctx, kTlsActors), ctx.r3.u32, 2700);
    if (memory.Load8(actor + 834) != 0)
        return 0xFFFFFFFFu;
    uint32_t handle = memory.Load32(actor + 1196);
    if (handle == 0xFFFFFFFF)
        return 0xFFFFFFFFu;
    uint32_t reference = Element(memory, TlsArray(ctx, kTlsPropRefs), handle, 60);
    uint32_t record = TargetRecord(memory, ctx, reference);
    uint32_t state = uint32_t(TargetState(memory, ctx, reference));
    if (state == 0)
        return 0xFFFFFFFFu;
    if (Real(memory, state + 64) < Real(memory, kRealPointEight))
        return 0xFFFFFFFFu;
    if (memory.Load32(record + 68) != 0xFFFFFFFF && !(Real(memory, reference + 52) < Real(memory, kRealTen)))
        return 0xFFFFFFFFu;
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C3A2C, 0xFFFFFFFF8202251Cull, ctx.r3.u32, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    float threshold = Real(memory, *properties + 68);
    if (!(threshold > Real(memory, kRealZero)))
        return 0xFFFFFFFFu;
    if (Real(memory, state + 68) < threshold)
        return 0xFFFFFFFFu;
    memory.Store8(out + 12, 4);
    memory.Store8(out + 13, 8);
    memory.Store16(out + 16, 78);
    return 66u;
})

// actor_engage_flags_update(r3 actor) -> -1 on every path: LR, r31 and
// the 96-byte frame recorded. Engage properties (820BF098 inlined, r31 =
// the actor element) none -> -1. Else set = actor +1720 bit 2 clear ?
// +1432 above properties +12 (`ble`: NaN not) : !(+1432 below properties
// +16) (`blt`: NaN sets); bytes +1628 / +1629 = set; set -> the
// character's movement properties (820AE150 inlined: the first of the +92
// character's parent chain with +168 > 0, its +172) word bit 0 clear ->
// byte +1621 = 1 (name unconfirmed).
H3_REPLACE_STORES(820C4DA0, actor_engage_flags_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 96;
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(ctx.r3.u32 & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x820C4DD0, actorRegister, ctx.r3.u32, kEngageCount, kEngageBytes);
    if (!properties)
        return std::nullopt;
    if (*properties == 0)
        return 0xFFFFFFFFu;
    uint32_t flags = memory.Load32(actor + 1720);
    float value = Real(memory, actor + 1432);
    uint8_t set;
    if ((flags & 4) == 0)
        set = value > Real(memory, *properties + 12) ? 1 : 0;
    else
        set = value < Real(memory, *properties + 16) ? 0 : 1;
    memory.Store8(actor + 1628, set);
    memory.Store8(actor + 1629, set);
    if (set == 0)
        return 0xFFFFFFFFu;
    uint32_t character = memory.Load32(actor + 92);
    uint32_t movement = 0;
    for (uint32_t steps = 0; character != 0xFFFFFFFF; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t definition = Tag(memory, character);
        if (int32_t(memory.Load32(definition + 168)) > 0)
        {
            movement = memory.Load32(definition + 172);
            break;
        }
        character = memory.Load32(definition + 16);
    }
    if (movement == 0)
        return std::nullopt;  // the original reads its word at address 0
    if ((memory.Load32(movement) & 1) == 0)
        memory.Store8(actor + 1621, 1);
    return 0xFFFFFFFFu;
})

// actor_cover_timer_update(r3 actor) -> r3: __savegprlr_29 and the
// 128-byte frame recorded. s8 actor byte +835 bit 0 clear -> r3 as it
// came. Bit 1 set: s16 +842 - 1 stored; still above 0 -> r3; else
// 82505198 (inlined, frameless: +842 = -1, +835 &= ~1, then &= ~2) and
// r3 as it came. Bit 1 clear: prop reference +1196 not NONE ->
// 8211BB78 (inlined: LR 0x82503AE8, back chain; 820AFAF0 frameless) =
// u16 +2 of the reference's target state (0 for none), below 7 (s16) ->
// that value. Byte +1836 set and u16 +1828 == 1 -> r3 (the handle or
// that value). Else cover properties (820C3870 inlined, LR 0x82503B28, r31
// = the actor element): delay = their +48 when set and above 0.0 (`bgt`),
// else 2.0 (0x820242D8); +835 |= 2; u16 +842 = fctiwz(single(tps (s16
// TLS 188 +4, std / fcfid / frsp at frame +80) x delay + 0.5)) (stfiwx at
// frame +80); r3 = the properties (name unconfirmed).
H3_REPLACE_STORES(82503A60, actor_cover_timer_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kRealTwo = 0x820242D8;
    StoreOverlay memory(stores);
    uint32_t sp = ctx.r1.u32, frame = sp - 128, handle = ctx.r3.u32;
    SaveGprLr(memory, ctx, 29);
    memory.Store32(frame, sp);
    uint64_t actorRegister = uint64_t(memory.Load32(TlsArray(ctx, kTlsActors) + kElements)) + uint64_t(handle & 0xFFFF) * 2700;
    uint32_t actor = uint32_t(actorRegister);
    uint32_t flags = uint32_t(int32_t(int8_t(memory.Load8(actor + 835))));
    if ((flags & 1) == 0)
        return handle;
    if ((flags & 2) != 0)
    {
        int16_t left = int16_t(memory.Load16(actor + 842) - 1);
        memory.Store16(actor + 842, uint16_t(left));
        if (left > 0)
            return handle;
        memory.Store16(actor + 842, 0xFFFF);
        uint32_t byte = uint32_t(int32_t(int8_t(memory.Load8(actor + 835)))) & 0xFFFFFFFE;
        memory.Store8(actor + 835, uint8_t(byte));
        byte = uint32_t(int32_t(int8_t(uint8_t(byte)))) & 0xFFFFFFFD;
        memory.Store8(actor + 835, uint8_t(byte));
        return handle;
    }
    uint32_t result = handle;
    if (memory.Load32(actor + 1196) != 0xFFFFFFFF)
    {
        memory.Store32(frame - 8, 0x82503AE8);
        memory.Store32(frame - 96, frame);
        uint32_t level = 0;
        uint32_t reference = Element(memory, TlsArray(ctx, kTlsPropRefs), memory.Load32(actor + 1196), 60);
        uint32_t state = uint32_t(TargetState(memory, ctx, reference));
        if (state != 0)
            level = memory.Load16(state + 2);
        result = level;
        if (int16_t(level) < 7)
            return result;
    }
    if (memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1)
        return result;
    std::optional<uint32_t> properties =
        PropertiesCall(memory, ctx, frame, 0x82503B28, actorRegister, handle, kCoverCount, kCoverBytes);
    if (!properties)
        return std::nullopt;
    uint32_t delayAt = kRealTwo;
    if (*properties != 0 && Real(memory, *properties + 48) > Real(memory, kRealZero))
        delayAt = *properties + 48;
    double delay = double(Real(memory, delayAt));
    int64_t ticks = int16_t(memory.Load16(TlsArray(ctx, kTlsGameTime) + 4));
    memory.Store8(actor + 835, uint8_t(flags | 2));
    memory.Store32(frame + 80, uint32_t(uint64_t(ticks) >> 32));
    memory.Store32(frame + 84, uint32_t(uint64_t(ticks)));
    double scaled = Single(Single(double(ticks)) * delay + double(Real(memory, kRealHalf)));
    int32_t value = ppc::Fctiwz(scaled);
    memory.Store32(frame + 80, uint32_t(value));
    memory.Store16(actor + 842, uint16_t(uint32_t(value)));
    return *properties;
})
