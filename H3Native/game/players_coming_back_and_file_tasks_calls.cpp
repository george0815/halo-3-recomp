// Bringing a player back into the game next to another one, and the background work with files: opening, writing, reading on, closing.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820820D0, path_take_part);
H3_GAME_FUNCTION(82082168, game_strspn);  // strspn
H3_GAME_FUNCTION(82082218, game_strpbrk);  // strpbrk
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A79F8, player_spawn);
H3_GAME_FUNCTION(820A8208, any_player_is_new);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D9970, object_place_outside_of_walls);
H3_GAME_FUNCTION(820DC5B8, vehicle_kind_is_on_ground);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821BBD00, object_reconnect_physics);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821D9370, player_set_facing);
H3_GAME_FUNCTION(821DA3E0, player_place_unit);
H3_GAME_FUNCTION(821DA9A0, player_arrive);
H3_GAME_FUNCTION(821ED558, file_work_begin);
H3_GAME_FUNCTION(821EE278, stream_close);
H3_GAME_FUNCTION(821EFCA8, text_append_256);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82327610, units_find_playing_animation);
H3_GAME_FUNCTION(8232F468, object_inherit_root_slot_flags);
H3_GAME_FUNCTION(82472720, player_input_history_reset);
H3_GAME_FUNCTION(824FA568, players_find_in_combat);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);
H3_GAME_FUNCTION(82582338, CreateFileA);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8259E5D0, CreateDirectoryA);
H3_GAME_FUNCTION(8259E720, SetFilePointer);
H3_GAME_FUNCTION(8259E890, GetFileSize);
H3_GAME_FUNCTION(8259E9A0, WriteFile);
H3_GAME_FUNCTION(8259F7A0, SetFileInformationByHandle);
H3_GAME_FUNCTION(8259F8C0, FlushFileBuffers);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kPlayerSize = 880;
    // Kinds of objects, one bit for each: living things, vehicles
    constexpr uint32_t kIsCreature = 1, kIsVehicle = 2;
    constexpr uint32_t kUp = 0x8203AAE4;         // straight up

    uint32_t KindBit(const PPCContext& ctx, uint32_t object) { return ShiftBit(Load8(ObjectEntry(ctx, object) + 3)); }

    // The object that carries all others: goes from each one to what it is attached to
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t last = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            last = object;
        return last;
    }

    bool IsOpen(uint32_t file) { return file != 0 && file != kNone; }
    void NoteError(PPCContext& ctx, uint8_t* base) { Store32(kLastFileError, Call(ctx, base, get_last_error_thunk)); }

    // Gives a file a size and writes from its start on. True if all of it was written.
    //   request: its first word is the file; sizeAt: room for 8 bytes
    bool WriteWholeFile(PPCContext& ctx, uint8_t* base, uint32_t request, uint32_t sizeAt, uint32_t fileSize, uint32_t from, uint32_t bytes)
    {
        constexpr uint32_t kSetSize = 6, kFromStart = 0;
        if (!IsOpen(Load32(request)))
            return false;
        Store64(sizeAt, fileSize);
        if (Call(ctx, base, SetFileInformationByHandle, Load32(request), kSetSize, sizeAt, 8u) == 0)
            return false;
        Store32(sizeAt, 0);
        if (Call(ctx, base, SetFilePointer, Load32(request), 0u, sizeAt, kFromStart) == kNone ||
            Call(ctx, base, WriteFile, Load32(request), Load32(from), Load32(bytes), sizeAt, 0u) == 0)
        {
            NoteError(ctx, base);
            return false;
        }
        return Load32(sizeAt) == Load32(bytes);
    }
    // Makes the console write what it still keeps in memory for the disk
    void FinishWriting(PPCContext& ctx, uint8_t* base)
    {
        if (Load8(kHasStorage) != 0)
            Call(ctx, base, XFlushUtilityDrive);
    }
}

// For a player who was killed and wants to come back: counts the time down, with a sound for each second, and then looks for another
// player next to whom it is possible. If it isn't, notes the reason, which the player gets to read.
//   In:  r3 which player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D9478, player_come_back, {
    // In the player's data
    constexpr uint32_t kBits = 4, kUnit = 40, kLastUnit = 48, kWait = 624, kWantsBack = 628, kMustNot = 629;
    constexpr uint32_t kReason = 122;  // why it isn't possible, 16 bits. The numbers are those of the texts
    const uint32_t handle = ctx.r3.u32, player = TlsElement(ctx, kPlayers, handle, kPlayerSize);
    GuestFrame frame(ctx, base, 144);
    const auto IsHeld = [&] {
        const uint32_t playback = TlsSlot(ctx, tls::kCinematics);
        return playback != 0 && Load8(playback + 5) != 0;
    };
    if (int32_t(Load32(player + kWait)) > 0 && !IsHeld())
        Store32(player + kWait, Load32(player + kWait) - 1);
    // One sound three, two and one second before the end, and another one at the end
    const int32_t second = Short(TlsSlot(ctx, kGameTime) + 4), left = int32_t(Load32(player + kWait));
    const bool isSecond = left == second * 3 || left == second * 2 || left == second;
    if (isSecond || left == 1)
    {
        const uint32_t sounds = Load32(Load32(kGameGlobalsTag) + 348);
        ctx.f1.f64 = Real(kOne);  // how loud
        Call(ctx, base, sound_play_without_place, Load32(sounds + (isSecond ? 96 : 112)));
    }

    const uint32_t blockedAt = frame.Address(0), bossAt = frame.Address(4), where = frame.Address(16);
    Store32(bossAt, kNone);
    if (Load8(player + kWantsBack) == 0)
    {
        if (Load32(TlsSlot(ctx, kGame) + 16) == 1 && True(Call(ctx, base, any_player_is_new)))
            Store16(TlsSlot(ctx, tls::kPlayersGlobals) + kReason, 10);
        return ctx.r3.u32;
    }
    Store32(blockedAt, 0);
    const uint32_t console = TlsSlot(ctx, tls::kPlayersGlobals);
    const auto Say = [&](uint32_t reason) { Store16(TlsSlot(ctx, tls::kPlayersGlobals) + kReason, reason); };
    // Goes to the next player of a search {the table, +4 the handle, +8 the index}
    const auto NextPlayer = [&](uint32_t search) {
        const uint32_t next = Call(ctx, base, data_iterator_next, search);
        Store32(search - 4, next);
        return next;
    };
    // Is this one of the players next to whom there are enemies? One bit for each player
    uint32_t inDanger = 0;
    const auto IsInDanger = [&](uint32_t search) { return (ShiftBit(uint32_t(Short(search + 6))) & inDanger) != 0; };
    const auto IsEverybodyInDanger = [&] {
        const uint32_t search = frame.Address(20);
        BeginTableSearch(search, TlsSlot(ctx, kPlayers));
        while (const uint32_t other = NextPlayer(search))
            if (Load32(other + kUnit) != kNone && !IsInDanger(search))
                return false;
        return true;
    };
    if (IsHeld())
        Say(2);
    else if (Load8(console + 120) != 0)
        Say(3);
    else if (Load8(player + kMustNot) == 0)
    {
        if (int32_t(Load32(player + kWait)) > 0)
            Say(4);
        else if (Load8(TlsSlot(ctx, kGame) + 63521) != 0)
            Say(9);
        else if (True(Call(ctx, base, units_find_playing_animation, bossAt)))
            Say(5);
        else
        {
            Call(ctx, base, players_find_in_combat, 1u, 1u, blockedAt);
            inDanger = Load32(blockedAt);
            if (inDanger != 0 && IsEverybodyInDanger())
                Say(6);
        }
    }
    if (Load16(console + kReason) != 0)
        return ctx.r3.u32;

    // Look for the last player who stands safely
    uint32_t chosen = kNone;
    const uint32_t search = frame.Address(36);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (const uint32_t other = NextPlayer(search))
    {
        const uint32_t unit = Load32(other + kUnit);
        if (unit == kNone || IsInDanger(search))
            continue;
        const uint32_t outermost = Outermost(ctx, unit);
        bool isInAir = false;
        if (outermost == unit)
        {
            if ((KindBit(ctx, unit) & kIsCreature) != 0)
                isInAir = True(Call(ctx, base, unit_state_ask_at_28, unit));
        }
        else if ((KindBit(ctx, outermost) & kIsVehicle) != 0)
        {
            // What kind of vehicle it is: the first of ten lists that isn't empty. The sixth kind never counts as being in the air
            constexpr uint32_t kKinds = 10, kSpecialKind = 5;
            const uint32_t vehicle = Data(ctx, outermost), lists = TagData(Load32(vehicle)) + 784;
            uint32_t kind = 0;
            while (kind < kKinds && Load32(lists + kind * 12) == 0)
                ++kind;
            isInAir = kind != kSpecialKind && Load8(vehicle + 1099) != 0;
        }
        if (isInAir)
            Say(7);
        else
        {
            chosen = Load32(other + kUnit);
            Call(ctx, base, object_get_center_of_mass, chosen, where);
        }
    }
    const uint32_t bits = Load32(player + kBits);
    if (chosen == kNone || (bits & 2) != 0 || (bits & 1) == 0 || Load32(player + kUnit) != kNone)
        return ctx.r3.u32;
    // Make a new body, and put it there
    const bool works =
        True(Call(ctx, base, player_spawn, handle, 0u)) && True(Call(ctx, base, player_place_unit, handle, chosen, 1u, where));
    Store32(player + kBits, Load32(player + kBits) | 0x800);
    if (!works)
    {
        // There was no room: take the body away again
        Say(11);
        if (const uint32_t unit = Load32(player + kUnit); unit != kNone)
        {
            if ((Load32(Data(ctx, unit) + 4) & 0x80) == 0)
                Call(ctx, base, object_set_frozen, unit, 1u);
            Store32(player + kLastUnit, Load32(player + kUnit));
            Call(ctx, base, player_set_unit, handle, kNone);
        }
    }
    Store8(player + kWantsBack, works ? 0 : 1);
    return ctx.r3.u32;
})

// Finds a player who isn't on firm ground now, so that others can't be brought there: in the air, or in a vehicle that flies or falls.
//   In:  r3 where to put the object
//   Out: r3 = 1 if there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(821D9EC8, player_find_in_air, {
    constexpr uint32_t kIsFalling = 1099, kMode = 154;
    const uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t playerAt = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        if (player == 0)
            return 0;
        const uint32_t unit = Load32(player + 40);
        // They are dead or not there yet
        if (unit == kNone)
            continue;
        const uint32_t data = Data(ctx, unit);
        // Bit 18 of whatever carries the player says it already
        bool isInAir = (Load32(Data(ctx, Outermost(ctx, unit)) + 4) & 0x40000) != 0;
        if (!isInAir)
        {
            uint32_t carrier = Load32(data + 16);
            if (carrier != kNone)
            {
                // Up to the first one that isn't just a part of the next
                while (carrier != kNone && (Load32(Data(ctx, carrier) + 4) & 0x04000000) != 0)
                    carrier = Load32(Data(ctx, carrier) + 16);
                if ((KindBit(ctx, carrier) & kIsVehicle) == 0)
                    continue;
                const uint32_t vehicle = Data(ctx, carrier);
                if (!True(Call(ctx, base, vehicle_kind_is_on_ground, vehicle + 1112, carrier)) || Load8(vehicle + kIsFalling) == 0)
                    continue;
                Store32(result, carrier);
                return 1;
            }
            const int32_t mode = Byte(data + kMode);
            if (mode == 0)
            {
                // On foot: 1216 has a bit that says whether the feet are on the ground
                isInAir = True(Call(ctx, base, unit_state_ask_at_28, unit));
                if (!isInAir)
                {
                    const uint32_t now = Data(ctx, Load32(player + 40));
                    isInAir = Load8(now + kMode) != 0 || (Load16(now + 1216) & 2) != 0;
                }
            }
            else
                isInAir = mode == 1 && Load8(data + kIsFalling) != 0;
        }
        if (isInAir)
        {
            Store32(result, Load32(player + 40));
            return 1;
        }
    }
})

// Moves a player's body to a place, or, if another one is in a vehicle, to somewhere around that vehicle where there is room.
//   In:  r3 which player; r4 the object to be brought to, or -1; r5 the place; r6 (byte) 1: only try places that can be reached; r7
//        (byte) is passed on
//   Out: r3 (byte) = 1 if there was room
// (name unconfirmed)
H3_REPLACE_INT(821DA4A0, player_move_next_to, {
    constexpr uint32_t kSmallSpace = 0x820242D8, kLargeSpace = 0x820271BC;  // how much room a creature and others need
    constexpr uint32_t kSteep = 0x8202974C, kMore = 0x82022514, kFlat = 0x82000AA8, kStep = 0x8203385C;
    constexpr uint32_t kPlaces = 0x8203CCC0, kPlaceCount = 9;                      // places around something that is 1 large
    constexpr uint32_t kDirections = 0x820361A8, kDirectionCount = 1026, kTries = 8;  // directions to all sides
    const uint32_t handle = ctx.r3.u32, place = ctx.r5.u32, onlyReachable = ctx.r6.u32, passedOn = ctx.r7.u32;
    uint32_t target = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t player = TlsElement(ctx, kPlayers, handle, kPlayerSize), unit = Load32(player + 40), data = Data(ctx, unit);
    Call(ctx, base, object_move_and_tell, Outermost(ctx, unit), place, 0u, 0u, 0u, 0u);
    // It needs a body in the physics
    if (Load32(data + 160) == kNone)
        Call(ctx, base, object_reconnect_physics, unit, 1u, 1u);
    const double zero = Real(kZero), one = Real(kOne);
    // Puts the body there if nothing is in the way
    const auto TryPlace = [&](uint32_t object, uint32_t near, uint32_t at, double space) {
        ctx.f1.f64 = space;  // (these two take the places of r8 and r9)
        ctx.f2.f64 = one;
        return Call(ctx, base, object_place_outside_of_walls, object, near, 0u, at, 0u, ctx.r8.u32, ctx.r9.u32, 0u);
    };
    uint32_t works = 0;
    if (target == kNone || Outermost(ctx, target) == target)
        works = TryPlace(Outermost(ctx, unit), target, place, zero);
    else
    {
        const uint32_t own = Outermost(ctx, unit);
        target = Outermost(ctx, target);
        const uint32_t vehicle = Data(ctx, target);
        const double space = Real((KindBit(ctx, own) & kIsVehicle) != 0 ? kSmallSpace : kLargeSpace);
        // Behind it: against the way it moves, or else against where it looks (or, if that is too steep, where its upper side is)
        const uint32_t behind = frame.Address(0), matrix = frame.Address(48), other = frame.Address(32);
        Copy(behind, vehicle + 120, 12);
        const double speed = Single(Real(behind + 4) * Real(behind + 4) + Single(Real(behind) * Real(behind)));
        if (!(speed > zero))
            Copy(behind, Real(vehicle + 104) < Real(kSteep) ? vehicle + 96 : vehicle + 108, 12);
        const double distance = Single(Real(vehicle + 44) + Real(kMore));
        StoreFloat(behind, ppc::Neg(Real(behind)));
        StoreFloat(behind + 4, ppc::Neg(Real(behind + 4)));
        StoreFloat(behind + 8, Real(kFlat));
        Call(ctx, base, vector3d_normalize, behind);
        Call(ctx, base, matrix4x3_from_forward_and_up, matrix, behind, kUp);
        Copy(matrix + 40, vehicle + 32, 12);
        const double step = Real(kStep);

        // First with the vehicle as neighbor, then without. For each place also some random ones a little next to it
        const auto TryAround = [&](uint32_t near) {
            for (uint32_t i = 0; i < kPlaceCount && !True(works); ++i)
            {
                const double x = Single(Real(kPlaces + i * 12) * distance), y = Single(Real(kPlaces + i * 12 + 4) * distance);
                const double z = Single(Real(kPlaces + i * 12 + 8) * distance);
                double moved[3];
                for (uint32_t axis = 0; axis < 3; ++axis)
                {
                    const uint32_t row = matrix + 4 + axis * 4;
                    double sum = Single(Real(row + 12) * y);
                    sum = Single(Real(row + 24) * z + sum);
                    sum = Single(Real(row) * x + sum);
                    moved[axis] = Single(sum + Real(row + 36));
                }
                for (uint32_t axis = 0; axis < 3; ++axis)
                    StoreFloat(behind + axis * 4, moved[axis]);
                works = TryPlace(own, near, behind, space);
                if (True(works))
                    return;
                const double from[3] = {Real(behind), Real(behind + 4), Real(behind + 8)};
                for (uint32_t k = 0; k < kTries && !True(works); ++k)
                {
                    const uint32_t way = kDirections + NextRandomBelow(TlsSlot(ctx, kRandomSeed), kDirectionCount) * 12;
                    for (uint32_t axis = 0; axis < 3; ++axis)
                        StoreFloat(other + axis * 4, Single(Real(way + axis * 4) * step + from[axis]));
                    works = TryPlace(own, near, other, space);
                }
            }
        };
        TryAround(target);
        if (!True(onlyReachable) && !True(works))
            TryAround(kNone);
    }
    Store16(player + 36, 0xFFFF);
    if (True(works))
        Call(ctx, base, player_arrive, handle, target, passedOn);
    return works;
})

// After a player was brought to another one: stands still, looks the same way, and the camera starts new.
//   In:  r3 which player; r4 the other one's object, or -1; r5 (byte) 1: note that the player came back
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821DA9A0, player_arrive, {
    const uint32_t handle = ctx.r3.u32, target = ctx.r4.u32;
    const bool noteIt = True(ctx.r5.u32);
    const uint32_t player = TlsElement(ctx, kPlayers, handle, kPlayerSize);
    GuestFrame frame(ctx, base, 112);
    // It doesn't go on moving as it did before
    Call(ctx, base, object_set_velocities_and_wake, Outermost(ctx, Load32(player + 40)), kZeroVector, kZeroVector);
    // All controllers that move this player
    if (handle != kNone)
        for (uint32_t controller = kNone;;)
        {
            controller = Call(ctx, base, player_next_user_get, handle, controller);
            if (controller == kNone)
                break;
            Call(ctx, base, player_input_history_reset, controller);
        }
    if (target != kNone)
    {
        const uint32_t facing = frame.Address(0), speed = frame.Address(16), turning = frame.Address(32);
        Copy(facing, Data(ctx, target) + 96, 12);
        Call(ctx, base, player_set_facing, handle, facing);
        // On foot, also fall or jump as fast as the other one does
        const auto IsCreature = [&](uint32_t object) { return (KindBit(ctx, object) & kIsCreature) != 0; };
        if (IsCreature(target) && IsCreature(Load32(player + 40)))
        {
            Call(ctx, base, object_get_center_of_mass, target, facing);
            if (True(Call(ctx, base, object_early_mover_transform_point, target, facing, speed, turning, 0u, 0u)))
            {
                Call(ctx, base, object_inherit_root_slot_flags, target, Load32(player + 40));
                Call(ctx, base, object_set_velocities_and_wake, Load32(player + 40), speed, 0u);
            }
        }
    }
    if (noteIt)
        Store32(player + 4, Load32(player + 4) | 0x800);
    return ctx.r3.u32;
})

// Has the size of a file asked for in the background.
//   In:  r3 the file; r4 where to put the size; r5 and r7 are passed on; r6 for which kind of work
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821ED928, file_size_start, {
    constexpr uint32_t kTask = 0x821EFC20, kRequestSize = 288;  // file_size_task, further below
    const uint32_t file = ctx.r3.u32, sizeAt = ctx.r4.u32, urgent = ctx.r5.u32, kind = ctx.r6.u32, isDone = ctx.r7.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t request = frame.Address(0);
    Store32(sizeAt, 0);
    for (uint32_t i = 0; i < kRequestSize; i += 4)
        Store32(request + i, 0);
    Store32(request, file);
    Store32(request + 4, sizeAt);
    return Call(ctx, base, file_work_add, kind, request, urgent, kTask, isDone, 1u);
})

// Background work: writes a whole file, from its start on.
//   In:  r3 the request {file, +4 how many bytes, +8 from where, +12 where to put 1 if it worked, else 0}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EDC90, file_write_all_task, {
    const uint32_t request = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const bool works = WriteWholeFile(ctx, base, request, frame.Address(0), 0, request + 8, request + 4);
    if (works)
        FinishWriting(ctx, base);
    Store8(Load32(request + 12), works ? 1 : 0);
    return 1;
})

// The same for a file that gets a certain size first, so that the disk is sure to have room for it.
//   In:  r3 the request {file, +4 from where, +8 how many bytes, +12 how large the file will be, +16 (byte) 1: wait for the disk, +20 where
//        to put 1 if it worked, else 0}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EDDC0, file_write_sized_task, {
    const uint32_t request = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const bool works = WriteWholeFile(ctx, base, request, frame.Address(0), Load32(request + 12), request + 4, request + 8);
    if (works && Load8(request + 16) != 0)
        FinishWriting(ctx, base);
    Store8(Load32(request + 20), works ? 1 : 0);
    return 1;
})

// Reads the next part of a file into one of the buffers of a reader, in the background.
//   In:  r3 the reader {.., +4 buffers of 32 bytes: its memory, +4 how large, .., +20 how much was read, +24 how much was asked for, +28
//        is it done; .., +112 the file, +116 where the next part begins, .., +124 the file's size}; r4 which buffer
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EECC0, file_reader_read_next, {
    const uint32_t reader = ctx.r3.u32, buffer = reader + 4 + ctx.r4.u32 * 32, position = reader + 116;
    GuestFrame frame(ctx, base, 32);
    const int32_t left = int32_t(Load32(reader + 124) - Load32(position)), room = int32_t(Load32(buffer + 4));
    const uint32_t bytes = uint32_t(room > left ? left : room);
    Store32(buffer + 24, bytes);
    const uint32_t started = Call(ctx, base, file_work_begin, Load32(reader + 112), Load32(buffer), bytes, Load32(position), 0u, 5u,
                                  buffer + 20, buffer + 28);
    if (started == kNone)
        return Call(ctx, base, stream_close, reader);  // it failed: stop
    Store32(position, Load32(buffer + 24) + Load32(position));
    return started;
})

// Background work: opens a file. If that fails, can make the folders on the way to it and try again.
//   In:  r3 the request {the path, 256 bytes, +256 to read or write, +260 may others use it, +264 may it be new, +268 bits, +272 where to
//        put the file, +276 (byte) 1: make the folders}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EEF30, file_open_task, {
    constexpr uint32_t kSeparator = 0x8203CEF4, kEmpty = 0x820009C0, kPathSize = 256;
    const uint32_t request = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    const auto Result = [&] { return Load32(request + 272); };
    const auto Open = [&] {
        const uint32_t access = Load32(request + 256), others = Load32(request + 260);
        const uint32_t mayBeNew = Load32(request + 264), bits = Load32(request + 268);
        const uint32_t file = Call(ctx, base, CreateFileA, request, access, others, 0u, mayBeNew, bits);
        Store32(Result(), file);
    };
    Open();
    if (!IsOpen(Load32(Result())) && Load8(request + 276) != 0)
    {
        const uint32_t restAt = frame.Address(0), folder = frame.Address(16), path = frame.Address(272);
        Store8(folder, 0);
        Call(ctx, base, csstrncpy, path, request, kPathSize);
        Store8(path + kPathSize - 1, 0);
        // Cuts the path at each separator, and adds one part after the other to the folder
        uint32_t part = Call(ctx, base, path_take_part, path, kSeparator, 1u, restAt);
        Call(ctx, base, csstrncpy, folder, kEmpty, kPathSize);
        Store8(folder + kPathSize - 1, 0);
        uint32_t rest = Load32(restAt);
        while (part != 0)
        {
            Call(ctx, base, text_append_256, folder, part);
            // The next part: skip the separators, then end it at the one behind it
            part = 0;
            if (rest != 0)
            {
                const uint32_t begin = Call(ctx, base, game_strspn, rest, kSeparator) + rest;
                part = Load8(begin) != 0 ? begin : 0;
            }
            rest = part;
            if (part != 0)
            {
                rest = Call(ctx, base, game_strpbrk, part, kSeparator);
                if (rest != 0)
                    Store8(rest++, 0);
                // There is something behind it, so this was a folder
                Call(ctx, base, CreateDirectoryA, folder);
            }
            Call(ctx, base, text_append_256, folder, kSeparator);
        }
        Open();
    }
    // It didn't work this time either: keep the reason
    if (!IsOpen(Load32(Result())))
        NoteError(ctx, base);
    return 1;
})

// Background work: deletes a file.
//   In:  r3 the request {the address of its path}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EFBE0, file_delete_task, {
    const uint32_t path = Load32(ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, CloseHandle, path) == 0)
        NoteError(ctx, base);
    return 1;
})

// Background work: asks for the size of a file.
//   In:  r3 the request {file, +4 where to put the size}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EFC20, file_size_task, {
    const uint32_t request = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t size = Call(ctx, base, GetFileSize, Load32(request), 0u);
    Store32(Load32(request + 4), size);
    return 1;
})

// Background work: writes to the disk what is still in memory for a file.
//   In:  r3 the request {file}
//   Out: r3 = 1: finished
// (name unconfirmed)
H3_REPLACE_INT(821EFC68, file_flush_task, {
    const uint32_t file = Load32(ctx.r3.u32);
    GuestFrame frame(ctx, base, 16);
    if (Call(ctx, base, FlushFileBuffers, file) == 0)
        NoteError(ctx, base);
    return 1;
})
