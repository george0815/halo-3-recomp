// How an AI character moves in a step of the game: steps along its path, by foot or with whatever it drives.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820B7DD0, actor_path_next_step);
H3_GAME_FUNCTION(820B8918, actor_update_path_destination);
H3_GAME_FUNCTION(820B8A00, actor_choose_speed);
H3_GAME_FUNCTION(820B8C70, actor_notice_aiming_friend);
H3_GAME_FUNCTION(820B8F80, actor_fly_update);
H3_GAME_FUNCTION(820BBEE0, actor_set_flags_1720_2616);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C5240, actor_choose_movement);
H3_GAME_FUNCTION(820C6B00, actor_drive_update);
H3_GAME_FUNCTION(82515AE8, actor_pending_point_consume);
H3_GAME_FUNCTION(82515BD0, actor_update_idle_movement);
H3_GAME_FUNCTION(82516C40, actor_follow_path_step);
H3_GAME_FUNCTION(8256C178, actor_drive);
H3_GAME_FUNCTION(8256CA38, actor_fly);
H3_GAME_FUNCTION(8256D170, actor_hover);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Lets an AI character move: finds where it goes in this step, and how it has to steer or push for that. When it has come to the next point of its
// path, it goes on to the one after. If it hasn't moved for two seconds although it wants to, that is noted: it is stuck.
//   In:  r3 the character {.., +20 its body, .., +92 its kind, .., +825 (bool) flies, .., +856 place, .., +904 vehicle, +908 (short) how that moves,
//        .., +940 forward, .., +1720 bits, .., +2056 the way to the next point, .., +2272 where it looks, .., +2620 how it pushes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B8308, actor_update_movement, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActorSize = 2700, kHasMoved = 0x82000BC0, kStuckSeconds = 0x820242D8;  // 0.03 times itself; 2
    constexpr uint32_t kPlace = 856, kBits = 1720, kWay = 2056, kLook = 2272, kPush = 2620;
    constexpr uint32_t kGoesToPoint = 1568, kPoint = 1576, kMustWait = 1621;                    // it was told to go straight to a point
    constexpr uint32_t kIsStuckFor = 2052, kStuckPlace = 2040, kStuckOften = 2012;              // (short), place, (short)
    enum : uint32_t  // the character's bits
    {
        kGoes = 0x1,
        kIsStuck = 0x8,
        kMayGoLater = 0x20,
        kLooksAlongWay = 0x200,
        kLooksElsewhere = 0x400,
        kHasGone = 0x8000000
    };
    enum : uint32_t  // how a step ends
    {
        kGoing = 0,
        kArrived = 1,
        kNoWay = 2
    };
    const uint32_t actor = ctx.r3.u32, data = TlsElement(ctx, kActors, actor, kActorSize), bitsAt = data + kBits;
    GuestFrame frame(ctx, base, 112);
    const auto SetBits = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) | bits); };
    const auto ClearBits = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) & ~bits); };
    const auto HasBits = [&](uint32_t bits) { return (Load32(bitsAt) & bits) != 0; };

    // Begin with: it looks forward
    Call(ctx, base, actor_update_path_destination, actor);
    Store32(bitsAt, (Load32(bitsAt) & ~(kLooksAlongWay | kLooksElsewhere)) | kLooksAlongWay);
    Copy(data + kLook, data + 940, 12);
    if (HasBits(kMayGoLater) && True(Call(ctx, base, actor_pending_point_consume, actor, frame.Address(0))))
    {
        Store8(data + kGoesToPoint, 1);
        Copy(data + kPoint, frame.Address(0), 12);
    }
    if (Load8(data + kGoesToPoint) != 0)
    {
        Store32(bitsAt, (Load32(bitsAt) | kGoes) & ~kLooksAlongWay);
        Copy(data + kWay, data + kPoint, 12);
    }

    // What keeps it from going: it was told to wait, or it can't shoot with this weapon while it walks
    if (Short(data + 2102) > 0)
    {
        Store8(data + kMustWait, 1);
        Store16(data + 2102, Load16(data + 2102) - 1);
    }
    if (Load32(data + 904) != kNone && Load8(data + 899) != 0)
        Call(ctx, base, actor_choose_speed, actor);
    const auto MustStand = [&] {
        if (Load8(data + kMustWait) != 0)
            return true;
        const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, actor);
        if (weapon == kNone)
            return false;
        const uint32_t use = Call(ctx, base, character_get_weapon_properties, Load32(data + 92), Load32(Data(ctx, weapon)));
        return use != 0 && (Load32(use) & 1) != 0 && Load16(data + 2314) == 2;
    };
    if (MustStand())
        ClearBits(kGoes);
    if (Load32(data + 2128) != kNone)
    {
        // An obstacle that it goes around is remembered for some time
        Store16(data + 2132, Load16(data + 2132) - 1);
        if (Short(data + 2132) <= 0)
        {
            Store16(data + 2132, 0);
            Store32(data + 2128, kNone);
        }
    }
    if (HasBits(kGoes))
        SetBits(kHasGone);
    Call(ctx, base, actor_notice_aiming_friend, actor);

    // Go: each kind of body and vehicle has its own way to do that
    uint32_t end = kNoWay;
    int32_t step = 0;
    const auto Go = [&] {
        const uint32_t way = data + kWay, look = data + kLook, push = data + kPush;
        const auto With = [&](PPCFunc& function, uint32_t body) {
            end = Call(ctx, base, function, actor, body, way, look, push, uint32_t(step));
        };
        const uint32_t vehicle = Load32(data + 904), body = Load32(data + 20);
        switch (Load16(data + 908))
        {
        case 5:
            return With(actor_drive, vehicle);
        case 4:
            return With(actor_fly, vehicle);
        case 2:
            return With(actor_fly_update, vehicle);
        case 3:
            return With(actor_hover, vehicle);
        case 0:
            break;
        default:
            end = kNoWay;
            ClearBits(kGoes);
            return;
        }
        if (Load8(data + 825) != 0)
            return With(actor_fly_update, body);
        constexpr uint32_t kBiped = 0, kGiant = 12;
        const uint32_t bodyData = Data(ctx, body), type = Load8(bodyData + 154);
        if (type == kGiant)
            return With(actor_drive_update, body);
        if (type != kBiped)
            return;
        // On foot: how does the body move now?
        switch (Load32(bodyData + uint32_t(Short(bodyData + 358))))
        {
        case 3:  // it can't do anything
            return;
        case 4:
            return With(actor_fly_update, body);
        case 5:
            end = Call(ctx, base, actor_follow_path_step, actor, way, look, push);
            return;
        default:
            end = Call(ctx, base, actor_choose_movement, actor, way, look, push);
            return;
        }
    };
    for (;;)
    {
        Go();
        step = int16_t(step + 1);
        if (end != kArrived)
            break;
        // It is there. Is there another point after this one?
        if (Load8(data + kGoesToPoint) == 0 && True(Call(ctx, base, actor_path_next_step, actor)))
            continue;
        ClearBits(kGoes);
        break;
    }

    // Is it stuck?
    const auto RememberPlace = [&] { Copy(data + kStuckPlace, data + kPlace, 12); };
    if (HasBits(kGoes) && end != kNoWay)
    {
        const auto Moved = [&](uint32_t i) { return Single(Real(data + kStuckPlace + i) - Real(data + kPlace + i)); };
        const double y = Moved(4), z = Moved(8), x = Moved(0);
        if (Single(x * x + Single(z * z + Single(y * y))) < Real(kHasMoved))
            Store16(data + kIsStuckFor, Load16(data + kIsStuckFor) + 1);
        else
        {
            Store16(data + kIsStuckFor, 0);
            RememberPlace();
        }
        const double ticks = double(float(Short(data + kIsStuckFor)));
        if (Single(Real(TlsSlot(ctx, kGameTime) + 8) * ticks) > Real(kStuckSeconds))
        {
            SetBits(kIsStuck);
            if (Load8(data + 1836) != 0 && Load16(data + 1828) == 1)
            {
                Store16(data + kStuckOften, Load16(data + kStuckOften) + 1);
                if (Short(data + kStuckOften) > 32)
                    Store16(data + kStuckOften, 0);
                Store16(data + kIsStuckFor, 0);
            }
        }
    }
    else
    {
        ClearBits(kIsStuck);
        RememberPlace();
        Store16(data + kIsStuckFor, 0);
    }
    if (HasBits(kGoes) || end != kGoing)
        ClearBits(kHasGone);
    if (HasBits(kGoes))
        ClearBits(kLooksAlongWay);

    // Does it crouch? Some kinds never do, and there may be a difference between standing and going
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
    uint32_t crouches = 0;
    if ((movement == 0 || (Load32(movement) & 0x400) == 0) && Load8(data + 900) == 0)
        crouches = Load8(data + (Load8(data + 1836) != 0 && HasBits(kGoes) ? 1629 : 1628));
    Call(ctx, base, actor_set_flags_1720_2616, actor, crouches);
    Call(ctx, base, actor_update_idle_movement, actor);
    return ctx.r3.u32;
})
