// What a piece of equipment does by itself in each tick after it was thrown down: the proximity mine, the radar jammer and the regenerator.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"

#include <algorithm>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A7860, game_is_network_client);  // game_globals_type_is_4
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820F08C0, object_update_phantoms);  // object_marks_update_fade
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82254D30, group_count_touching);
H3_GAME_FUNCTION(8228F1A8, animations_restart);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82471998, chud_equipment_find_place);
H3_GAME_FUNCTION(824F9A68, equipment_alarm_tasks);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // The things that touch the physics body of an object (or are in its zone), found through the object's data: calls Do for each object, until
    // Do answers true
    template <typename Function>
    bool AnyInZone(PPCContext& ctx, uint8_t* base, uint32_t data, const Function& Do)
    {
        constexpr uint32_t kBodySize = 144, kThingSize = 12;
        const uint32_t handle = Load32(data + 160);
        if (handle == kNone)
            return false;
        const uint32_t body = Element(Load32(kPhysicsBodies), handle, kBodySize);
        for (uint32_t i = 0; int32_t(i) < int32_t(Call(ctx, base, group_count_touching, body)); ++i)
        {
            const uint32_t other = Load32(Load32(Load32(body + 128)) + i * kThingSize + 4);
            if (other != kNone && Do(other))
                return true;
        }
        return false;
    }

    // No damage yet: a record that object_destroy_or_kill fills
    void ClearDamage(uint32_t record)
    {
        constexpr uint32_t kRecordSize = 60;
        for (uint32_t i = 0; i < kRecordSize; i += 4)
            Store32(record + i, 0);
    }
}

// Lets a piece of equipment that lies in the world go on by one tick: its zone of force, its animation, and what its kind does. A mine explodes when
// something near it moves fast enough for long enough; a jammer puts a wrong sign on the radars; a regenerator lets everybody in its zone heal at
// once.
//   In:  r3 the object {tag, .., +28 the place for sounds, +96 its place, .., +160 its physics body, +172 and +276 bits, +336 (short) where its
//        animations are, .., +376 when it was used or -1, .., +381 (byte) for how many ticks something moves near a mine, +384 who used it (12
//        bytes)}
//   Out: r3 = 1 if anything goes on, so that it must not be put to rest
H3_REPLACE_INT(820EB108, equipment_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kProximityMine = 3, kMotionTrackerNoise = 4, kRegenerator = 8 };
    enum : uint32_t { kCurrent = names::kCurrent, kIdle = names::kIdle, kEmitting = names::kEmitting };  // the game's names for animations
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 512);
    const auto Tag = [&] { return Load32(((Load32(data) << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4); };
    const uint32_t tag = Tag();
    const double zero = Real(kZero);
    const auto Time = [&] { return TlsSlot(ctx, kGameTime); };
    const auto UsedAt = [&] { return Load32(data + 376); };
    const auto SecondsSinceUse = [&](uint32_t usedAt) { return Single(double(float(int32_t(Load32(Time() + 12) - usedAt))) * Real(Time() + 8)); };

    // Its zone begins to work some time after the use; one that is there from the start works always
    constexpr uint32_t kHasZone = 0x2000, kIsGone = 0x4;
    bool zoneWorks = false;
    if ((Load32(data + 172) & kHasZone) != 0 && Load32(data + 160) != kNone)
    {
        constexpr uint32_t kBodySize = 144;
        const uint32_t body = Element(Load32(kPhysicsBodies), Load32(data + 160), kBodySize), usedAt = UsedAt();
        const int32_t passed = int32_t(Load32(Time() + 12) - usedAt);
        const double perSecond = double(float(Short(Time() + 4)));
        const int32_t delay = objects::TruncateToInt32(Single(perSecond * Real(tag + 432) + Real(kHalf)));
        if (delay != 0 && usedAt != kNone && passed == delay)
            Call(ctx, base, object_set_fixed_in_physics, object, 0u);
        if (UsedAt() == kNone || passed >= delay)
        {
            Call(ctx, base, object_update_phantoms, body, 1u);
            zoneWorks = true;
        }
    }
    if ((Load32(data + 276) & kIsGone) != 0)
        return zoneWorks ? 1 : 0;

    // One animation while it works, another one when its time is over
    Call(ctx, base, object_get_timer_fraction_remaining, object);
    const double timeLeft = ctx.f1.f64;
    uint32_t moves = 0;
    const auto UpdateAnimation = [&] {
        constexpr uint32_t kTellAnimation = 0x820EBB20, kIsAtEnd = 0x4;  // the function that hears of the animation's events; a bit
        // The calls before this may have moved the object's data; the original looks up where it is now for this question, and again before it
        // begins a new animation, but goes on with the old place for the rest
        if (Load16(Data(ctx, object) + 336) == 0xFFFF)
            return;
        const uint32_t animations = data + uint32_t(Short(data + 336)), now = Load32(animations + 144);
        const uint32_t wanted = timeLeft == zero ? kIdle : kEmitting;
        moves = Call(ctx, base, animations_step, animations, kTellAnimation, object, 0u, 0u, 0u);
        const bool isOver = !True(moves) || (Load8(animations + 50) & kIsAtEnd) != 0;
        if (isOver || (now != wanted && (now == kIdle || now == kEmitting)))
        {
            uint32_t begun = 0;
            if (const uint32_t dataNow = Data(ctx, object); Load16(dataNow + 336) != 0xFFFF)
                begun = Call(ctx, base, animation_start_by_name, dataNow + uint32_t(Short(dataNow + 336)), kCurrent, kCurrent, kCurrent,
                    wanted, 130u, 31u);
            // Without that animation the old one plays again, if there is one
            if (!True(begun) && Load8(animations + 17) != 0 && Load32(animations) != kNone && Load16(animations + 10) < 0x8000)
                Call(ctx, base, animations_restart, animations);
            moves = begun;
        }
        if (True(moves))
            Call(ctx, base, object_family_wake, object);
    };
    UpdateAnimation();

    bool hasTimeLimit = false;
    const auto UpdateMine = [&] {
        // {.., +12 the effect of the explosion, .., +28 its damage, +32 seconds until it is armed, +36 until it goes off by itself, +40 how long
        // something has to move near it, +44 how fast}
        const uint32_t usedAt = UsedAt();
        if (usedAt == kNone || True(Call(ctx, base, game_is_network_client)))
            return;
        const uint32_t settings = Load32(Tag() + 492), damage = frame.Address(272);
        const double limit = Real(settings + 36), seconds = SecondsSinceUse(usedAt);
        hasTimeLimit = limit != zero;
        if (hasTimeLimit && seconds > limit)
        {
            // Its time is over: it breaks without an explosion
            AnyInZone(ctx, base, data, [&](uint32_t other) {
                Call(ctx, base, object_set_fixed_in_physics, other, 0u);
                return false;
            });
            constexpr uint32_t kTimeIsOver = 16;
            if (const uint32_t sound = Load32(tag + 636); sound != kNone)
            {
                ctx.f1.f64 = Real(kOne);
                Call(ctx, base, sound_play_impulse, object, sound, kNone, kZeroVector, kForward);
            }
            const uint32_t doer = frame.Address(40);
            Copy(doer, data + 384, 12);
            ClearDamage(damage);
            Call(ctx, base, object_destroy_or_kill, object, 0u, doer, damage, 1u, kTimeIsOver);
            return;
        }
        if (!(seconds > Real(settings + 32)))
            return;
        const bool isDisturbed = AnyInZone(ctx, base, data, [&](uint32_t other) {
            if (other == object)
                return false;
            constexpr uint32_t kBodySize = 144;
            const uint32_t speedAt = frame.Address(56), itsBody = Element(Load32(kPhysicsBodies), Load32(Data(ctx, other) + 160), kBodySize);
            Call(ctx, base, object_get_relative_velocities, Load32(itsBody + 8), speedAt, 0u, 0u, 0u);
            const double x = Real(speedAt), y = Real(speedAt + 4), z = Real(speedAt + 8), least = Real(settings + 44);
            return !(Single(z * z + Single(x * x + Single(y * y))) < Single(least * least));
        });
        if (!isDisturbed)
        {
            Store8(data + 381, 0);
            return;
        }
        const uint32_t ticks = std::min(uint32_t(Load8(data + 381)) + 1, 254u);
        Store8(data + 381, ticks);
        if (!(Single(Real(Time() + 8) * double(ticks)) > Real(settings + 40)))
            return;

        // The explosion: what is seen, what it does to others, and the end of the mine
        constexpr uint32_t kExplosion = 236, kNobody = 0x82029720;
        if (Load32(settings + 12) != kNone)
        {
            const uint32_t middle = frame.Address(88);
            Call(ctx, base, object_get_center_of_mass, object, middle);
            Call(ctx, base, effect_start_at_hit, Load32(settings + 12), middle, kUp, kUp, 1u, 1u, 0u, data + 28);
        }
        if (const uint32_t itsDamage = Load32(settings + 28); itsDamage != kNone)
        {
            // {tag, .., +8 who, .., +32 the place for sounds, +36, +48, +60 and +108 places, .., +136 kind}
            const uint32_t record = frame.Address(112);
            Store16(record + 128, 0xFFFF);
            Call(ctx, base, object_placement_data_initialize, record, itsDamage);
            Store32(record + 32, Load32(data + 28));
            Call(ctx, base, object_get_center_of_mass, object, record + 36);
            Store8(record + 136, kExplosion);
            Copy(record + 60, data + 96, 12);
            Copy(record + 108, data + 96, 12);
            Copy(record + 48, record + 36, 12);
            Copy(record + 8, data + 384, 12);
            Call(ctx, base, damage_area, record, kNone, kNone);
        }
        ClearDamage(damage);
        Call(ctx, base, object_destroy_or_kill, object, 0u, kNobody, damage, 1u, kExplosion);
    };

    const auto UpdateJammer = [&] {
        // A sign on the radars {(bool) used, (bool) seen, .., +8 since when, +12 the object, +16 its place, +28 and +32 sizes, +36 how many points}
        constexpr uint32_t kSignSize = 40;
        const uint32_t settings = Load32(Tag() + 504), middle = frame.Address(24), signs = TlsSlot(ctx, tls::kChudGlobalData);
        Call(ctx, base, object_get_center_of_mass, object, middle);
        const uint32_t which = Call(ctx, base, chud_equipment_find_place, signs, object);
        if (which != kNone)
        {
            const uint32_t sign = signs + which * kSignSize;
            if (Load8(sign) == 0)
            {
                Store32(sign + 8, Load32(Time() + 12));
                Store8(sign, 1);
            }
            Store32(sign + 28, Load32(settings + 4));
            Store32(sign + 32, Load32(settings + 12));
            Store32(sign + 12, object);
            Store32(sign + 36, Load32(settings + 8));
            Copy(sign + 16, middle, 12);
            Store8(sign + 1, 1);
        }
        Call(ctx, base, equipment_alarm_tasks, object);
    };

    const auto UpdateRegenerator = [&] {
        if (True(Call(ctx, base, game_is_network_client)))
            return;
        AnyInZone(ctx, base, data, [&](uint32_t other) {
            // Characters needn't wait any more until shield and body begin to heal
            if (other != object && Load8(ObjectEntry(ctx, other) + 3) == 0)
            {
                Store16(Data(ctx, other) + 272, 0);
                Store16(Data(ctx, other) + 274, 0);
            }
            return false;
        });
    };

    // One piece can have several kinds of use
    for (uint32_t i = 0;; ++i)
    {
        const uint32_t kind = Call(ctx, base, equipment_definition_get_type, Load32(data), i);
        if (kind == kNone)
            break;
        if (kind == kProximityMine)
            UpdateMine();
        else if (kind == kMotionTrackerNoise)
            UpdateJammer();
        else if (kind == kRegenerator)
            UpdateRegenerator();
    }
    return zoneWorks || hasTimeLimit || True(moves) || timeLeft != zero ? 1 : 0;
})
