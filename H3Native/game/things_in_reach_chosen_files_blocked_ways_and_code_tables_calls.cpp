// What a player does with the thing in front of them, the page of files on the internet, moving along walls, and tables for unpacking
// (zlib).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_program.h"
#include "types/variables_network.h"
#include "types/variables_menus.h"
#include "types/shared_things_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while
namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(821BFEB8, wchar_string_copy_1024);
H3_GAME_FUNCTION(821DDD78, reference_object_is_type);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82325260, unit_may_enter_seat);
H3_GAME_FUNCTION(82328378, unit_can_take_equipment);
H3_GAME_FUNCTION(82359030, terminal_or_control_use);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823BB638, file_share_get_slot);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8246F190, test_version_lacks_campaign);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82483698, menu_play_sound);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82489948, widget_get_first_controller);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824A48E8, shop_page_show);
H3_GAME_FUNCTION(824B0A90, user_online_files_are_known);
H3_GAME_FUNCTION(824B18E0, online_file_page_is_own);
H3_GAME_FUNCTION(824E8C08, main_page_press_line);
H3_GAME_FUNCTION(824F8E28, actor_gives_seat_to_player);
H3_GAME_FUNCTION(8258E090, memory_copy);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace shared_events = h3::native::shared_events;
    namespace atomics = h3::native::cseries::atomics;

    // ---- using things ----

    // Another console decides what happens in the game
    bool AnotherDecides(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }

    // Tells the console that decides what a character does with a thing. at: room for the two numbers
    void AskForIt(PPCContext& ctx, uint8_t* base, uint32_t event, uint32_t at, uint32_t unit, uint32_t thing, uint32_t size, uint32_t facts,
        uint32_t howSoon)
    {
        Store32(at, unit);
        Store32(at + 4, thing);
        Call(ctx, base, simulation_event_send, event, 2u, at, kNone, size, facts, Load32(kNetworkSettings + howSoon));
    }

    // Has a character do something: {what, +4 with which object, +8 (2 bytes) which seat, ..}, 52 bytes
    uint32_t DoAction(PPCContext& ctx, uint8_t* base, uint32_t who, uint32_t at, uint32_t action, uint32_t thing, uint32_t seat = 0)
    {
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(at + i, 0);
        Store32(at, action);
        Store32(at + 4, thing);
        Store16(at + 8, seat);
        return Call(ctx, base, object_submit_action, who, at);
    }

    // Gets into a seat of a vehicle, if it may. unitAt: where the handle of the player's unit is; it is read again after each call, as in the
    // original. Gives whether something was done
    uint32_t TakeSeat(PPCContext& ctx, uint8_t* base, uint32_t unitAt, uint32_t reach, uint32_t room)
    {
        const int32_t seat = Short(reach + 2);
        const uint32_t vehicle = Load32(reach + 4);
        if (seat < 0 || seat >= int32_t(Load32(TagData(Load32(Data(ctx, vehicle))) + 672)))
            return 0;
        const uint32_t onlyRules = room, isForThrowing = room + 2, sitsThere = room + 8, action = room + 32;
        Store8(isForThrowing, 0);
        Store8(onlyRules, 0);
        Store32(sitsThere, kNone);
        if (!True(Call(ctx, base, unit_may_enter_seat, Load32(unitAt), vehicle, uint32_t(uint16_t(seat)), sitsThere, isForThrowing, onlyRules)))
        {
            // Somebody sits there. A character of the computer makes room
            const uint32_t sitter = Load32(sitsThere);
            if (sitter == kNone)
                return 0;
            if (!AnotherDecides(ctx))
                if (const uint32_t actor = Load32(Data(ctx, sitter) + 364); actor != kNone)
                    Call(ctx, base, actor_gives_seat_to_player, actor, Load32(unitAt), 1u);
            return 1;
        }
        if (!AnotherDecides(ctx))
        {
            DoAction(ctx, base, Load32(unitAt), action, actions::kVehicleEnter, Load32(reach + 4), uint32_t(seat));
        }
        else if (const uint32_t unit = Load32(unitAt); True(Call(ctx, base, object_player_is_here_on_client, unit, 0u)))
        {
            constexpr uint32_t kHowSoon = 1664;
            Store32(sitsThere, uint32_t(seat));
            AskForIt(ctx, base, shared_events::kUnitEnterVehicle, room + 16, unit, Load32(reach + 4), 4, sitsThere, kHowSoon);
        }
        return 1;
    }

    // Plays a sound for each user at this console who plays this player
    void PlayRefusal(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        uint32_t user = kNone;
        while (player != kNone && (user = Call(ctx, base, player_next_user_get, player, user)) != kNone)
        {
            const uint32_t display = Load32(kDisplaySettings);
            if (int32_t(user) < 0 || int32_t(user) >= 4 || display == 0)
                continue;
            const uint32_t entry = Call(ctx, base, output_user_find_state_entry, user);
            const uint32_t sound = Load32(Load32(display + 4) + entry * 520 + 152);
            if (sound == kNone)
                continue;
            ctx.f1.f64 = Real(kOne);
            Call(ctx, base, sound_play_without_place, sound);
        }
    }

    // ---- the page of files on the internet ----

    // Makes a window that belongs to a page, and opens it. Fill: writes what the window needs to know
    template <class Fill>
    void OpenWindow(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t event, uint32_t size, uint32_t name, uint32_t functions, Fill&& fill)
    {
        const uint32_t window = Call(ctx, base, menu_memory_allocate, size);
        if (window == 0)
            return;
        const uint32_t kindOfMenu = Load32(screen + 64), user = Load32(event + 16);
        Call(ctx, base, screen_request_construct, window, name, user, Call(ctx, base, screen_get_window, screen), kindOfMenu);
        Store32(window, functions);
        fill(window);
        Store32(window + 48, Load32(screen + 200));
        Call(ctx, base, menu_message_post, window);
    }

    // The place of the page among what is just being sent, or kNone. The list belongs to several threads
    uint32_t FindTransfer(PPCContext& ctx, uint8_t* base, uint64_t account, uint32_t place)
    {
        constexpr uint32_t kTransfersLock = 29, kLockSize = 36, kCount = 21136, kEntries = 16320, kEntrySize = 320;
        Call(ctx, base, lock_take, kTransfersLock);
        uint32_t found = kNone;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kFileTransfers + kCount)) && found == kNone; ++i)
        {
            const uint32_t entry = kFileTransfers + kEntries + i * kEntrySize;
            if (Load64(entry) == account && Load32(entry + 8) == place)
                found = i;
        }
        constexpr uint32_t kLock = kLocks + kTransfersLock * kLockSize;
        atomics::Add(base, kLock + 8, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock + 12);
        return found;
    }

    // Does something with the chosen place, which isn't one for the console's shop
    void ShowFilePlace(PPCContext& ctx, uint8_t* base, uint32_t screen, uint32_t event, uint32_t place, uint32_t room)
    {
        // windows
        enum { kSending = menu::kStartMenuHqTransfersItemSelected, kDetails = menu::kStartMenuHqServiceRecordFileShareItemSelected,
            kStoreWithKept = menu::kStartMenuHqServiceRecordFileShareChooseItem, kStore = menu::kStartMenuHqServiceRecordFileShareChooseCategory };
        constexpr uint32_t kSendingFunctions = 0x820515E4, kDetailsFunctions = 0x820515D4, kKeptFunctions = 0x820515C4, kStoreFunctions = 0x820515B4;
        constexpr uint32_t kNotKnown = alerts::kFileShareUploadRequiresGoldOrPro, kNoRoom = alerts::kBnetOverLimitCustomMessage, kThereIsAFile = 2,
            kPlaces = 25;
        constexpr uint32_t kShares = kFileTransfers + 16016, kShareSize = 320, kTransfersLock = 29, kUserRecordSize = 4176;
        const uint32_t facts = room, text = room + 304;
        const uint64_t account = Load64(screen + 6928);

        // It is being sent
        const uint32_t transfer = FindTransfer(ctx, base, account, place);
        if (True(Call(ctx, base, file_share_get_slot, kShares, transfer, facts)))
        {
            uint32_t entry = 0;
            const auto LookUp = [&] {
                Call(ctx, base, lock_take, kTransfersLock);
                entry = kShares + transfer * kShareSize;
                Call(ctx, base, lock_release, kTransfersLock);
            };
            const uint32_t window = Call(ctx, base, menu_memory_allocate, 384u);
            if (window == 0)
                return;
            LookUp();
            const uint32_t kindOfMenu = Load32(screen + 64), user = Load32(event + 16);
            Call(ctx, base, screen_request_construct, window, uint32_t(kSending), user, Call(ctx, base, screen_get_window, screen),
                kindOfMenu);
            Store32(window, kSendingFunctions);
            Call(ctx, base, memory_copy, window + 80, facts, 296u);
            Store8(window + 376, transfer == 0 ? 1 : 0);
            Call(ctx, base, csstrncpy, window + 60, entry, 17u);
            Store32(window + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, window);
            return;
        }
        // There is a file: its details
        const uint32_t file = place < kPlaces ? screen + 23880 + place * 304 : 0;
        if (file != 0 && Load32(file) == kThereIsAFile)
        {
            const uint32_t window = Call(ctx, base, menu_memory_allocate, 488u);
            if (window == 0)
                return;
            const uint32_t kindOfMenu = Load32(screen + 64), user = Load32(event + 16);
            const uint64_t owner = Load64(screen + 6920), ownAccount = Load64(screen + 6928);
            Call(ctx, base, screen_request_construct, window, uint32_t(kDetails), user, Call(ctx, base, screen_get_window, screen),
                kindOfMenu);
            Store64(window + 64, owner);
            Store64(window + 72, ownAccount);
            Store32(window + 80, place);
            Store32(window, kDetailsFunctions);
            Call(ctx, base, memory_copy, window + 88, file, 304u);
            Call(ctx, base, memory_copy, window + 392, screen + 6816, 92u);
            Store32(window + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, window);
            return;
        }
        // The place is free. One can only store something on one's own page
        if (!True(Call(ctx, base, online_file_page_is_own, screen)))
            return;
        const auto Say = [&](uint32_t which, uint32_t name) {
            Call(ctx, base, player_message_show, kPlayerMessages, which, 0u, name, Load32(event + 16), 0u, 1u);
        };
        if (!True(Call(ctx, base, user_online_files_are_known, Load32(event + 16))))
        {
            Say(kNotKnown, 0);
            return;
        }
        if (int32_t(Load32(screen + 31488)) < int32_t(Load32(screen + 23348)) && int32_t(Load32(screen + 31492)) < int32_t(Load32(screen + 23352)))
        {
            // Offer what could be stored, also what this console has kept by itself
            const bool hasKept = True(Call(ctx, base, test_version_lacks_campaign));
            const uint32_t window = Call(ctx, base, menu_memory_allocate, 96u);
            if (window == 0)
                return;
            const uint32_t allRoom = Load32(screen + 23348), used = Load32(screen + 31488), kindOfMenu = Load32(screen + 64),
                user = Load32(event + 16);
            const uint64_t owner = Load64(screen + 6920), ownAccount = Load64(screen + 6928);
            Call(ctx, base, screen_request_construct, window, uint32_t(hasKept ? kStoreWithKept : kStore), user,
                Call(ctx, base, screen_get_window, screen), kindOfMenu);
            Store64(window + 64, owner);
            Store64(window + 72, ownAccount);
            Store32(window + 80, place);
            Store32(window + 84, used);
            Store32(window + 88, allRoom);
            if (hasKept)
                Store32(window + 92, 0);
            Store32(window, hasKept ? kKeptFunctions : kStoreFunctions);
            Store32(window + 48, Load32(screen + 200));
            Call(ctx, base, menu_message_post, window);
            return;
        }
        // There is no room left. The service may have a text about that
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen),
            record = kUserRecords + controller * kUserRecordSize;
        Store32(record, controller);
        if (Load8(record + 20) == 0)
        {
            Call(ctx, base, menu_play_sound, 0u, Load32(screen + 364));
            return;
        }
        Call(ctx, base, wchar_string_copy_1024, text, record + 3624);
        if (int32_t(Call(ctx, base, wide_text_get_length, text)) > 0)
            Say(kNoRoom, text);
    }

    // A place that can be bought: shows the shop, or a message. Gives whether it did something
    bool ShowShop(PPCContext& ctx, uint8_t* base, uint32_t screen)
    {
        constexpr uint32_t kUserRecordSize = 4176, kIsLoaded = 2, kMayBuy = alerts::kBnetCurrentlySubscribedCustomMessage;
        const uint32_t controller = Call(ctx, base, widget_get_first_controller, screen),
            record = kUserRecords + controller * kUserRecordSize;
        Store32(record, controller);
        if (Load8(record + 20) == 0)
            return false;
        if (const uint64_t offer = Load64(record + 32); Load8(record + 4172) == 0 && offer != 0)
        {
            Call(ctx, base, shop_page_show, record, h3::native::Whole{offer});
            return true;
        }
        if (Load32(record + 24) != kIsLoaded)
            return false;
        const uint32_t user = Call(ctx, base, widget_get_first_controller, screen), text = Load8(record + 20) != 0 ? record + 3112 : 0;
        Call(ctx, base, player_message_show, kPlayerMessages, kMayBuy, 0u, text, user, 0u, 1u);
        return true;
    }

    // ---- surfaces ----

    using namespace h3::native::cseries::vectors;
    Vector Times(const Vector& v, double number) { return {Single(v.x * number), Single(v.y * number), Single(v.z * number)}; }
    // a * b + c, rounded once
    double AddProduct(double a, double b, double c) { return Single(std::fma(a, b, c)); }
    // The three products are added in different orders, and so are rounded differently
    double DotFromX(const Vector& a, const Vector& b) { return AddProduct(a.z, b.z, AddProduct(a.y, b.y, Single(a.x * b.x))); }
    double DotFromZ(const Vector& a, const Vector& b) { return AddProduct(a.x, b.x, AddProduct(a.y, b.y, Single(a.z * b.z))); }
    double DotFromY(const Vector& a, const Vector& b) { return AddProduct(a.x, b.x, AddProduct(a.z, b.z, Single(a.y * b.y))); }
    // Gives it the length 1. False if it is too short for that
    bool MakeUnit(Vector& v, double length)
    {
        constexpr uint32_t kShortest = 0x8202490C;  // 0.0001
        if (std::fabs(length) < Real(kShortest))
            return false;
        v = Times(v, Single(Real(kOne) / length));
        return true;
    }
    double Length(const Vector& v) { return Single(std::sqrt(DotFromY(v, v))); }

    // ---- tables for unpacking (zlib) ----

    // The names of zlib are in brackets
    struct TreeBuilder
    {
        enum { kMostBits = 15, kMostEntries = 1440, kLetterCodes = 256 };
        enum { kIsEnd = 32 + 64, kIsNumber = 16 + 64, kIsWrong = 128 + 64 };  // kinds of entries; 0 is a letter
        enum { kDone = 0, kTooMany = -3, kTooFew = -5 };

        PPCContext& ctx;
        uint32_t codeLengths, codeCount, simpleCount, bases, moreBits, treeAt, room, usedAt, sorted;
        uint32_t entry;       // the entry that is filled in now, 8 bytes {(byte) its kind, +1 (byte) how many bits, .., +4 its value} (r)
        uint32_t counts;      // how many codes there are of each length (c)
        uint32_t places;      // for each length where its codes begin in the sorted list. Later the code at which a table begins (x)
        uint32_t tables;      // the tables on the way to the present one (u)
        uint32_t code = 0;    // (i)
        int32_t depth = -1;   // (h)
        int32_t before = 0;   // how many bits the tables on the way took (w)
        uint32_t tableBits = 0, table = 0, tableSize = 0;  // (l, q, z)
        int32_t longest = 0;  // (g)

        uint32_t Count(uint32_t length) const { return Load32(counts + length * 4); }

        // Too many codes for the number of bits? Gives how many are left for the longest ones, or below 0
        int32_t CountFree(uint32_t shortest) const
        {
            int32_t left = 1 << shortest;
            for (uint32_t length = shortest; int32_t(length) < longest; ++length, left *= 2)
                if ((left -= int32_t(Count(length))) < 0)
                    return left;
            return left - int32_t(Count(uint32_t(longest)));
        }

        // Sorts the codes by their length. Gives how many are used
        uint32_t Sort() const
        {
            Store32(places + 4, 0);
            uint32_t sum = 0;
            for (uint32_t length = 1; length + 1 <= uint32_t(longest); ++length)
                Store32(places + 4 + length * 4, sum += Count(length));
            for (uint32_t i = 0; i < codeCount || i == 0; ++i)
                if (const uint32_t length = Load32(codeLengths + i * 4); length != 0)
                {
                    const uint32_t at = Load32(places + length * 4);
                    Store32(sorted + at * 4, i);
                    Store32(places + length * 4, at + 1);
                }
            return Load32(places + uint32_t(longest) * 4);
        }

        // Makes a further table for the codes of this length that begin with the same bits, and refers to it. left: how many more there are
        bool AddTable(int32_t length, uint32_t left)
        {
            ++depth;
            before += int32_t(tableBits);
            // Not larger than the codes need
            const uint32_t most = std::min(uint32_t(longest - before), tableBits);
            uint32_t bits = uint32_t(length - before);
            uint32_t entries = ShiftBit(bits);
            if (entries > left + 1 && bits < most)
            {
                entries -= left + 1;
                for (uint32_t next = uint32_t(length) + 1; ++bits < most; ++next)
                {
                    entries *= 2;
                    if (entries <= Count(next))
                        break;
                    entries -= Count(next);
                }
            }
            tableSize = ShiftBit(bits);
            const uint32_t used = Load32(usedAt);
            if (used + tableSize > kMostEntries)
                return false;
            table = room + used * 8;
            Store32(usedAt, used + tableSize);
            Store32(tables + uint32_t(depth) * 4, table);
            if (depth == 0)
            {
                Store32(treeAt, table);
                return true;
            }
            const uint32_t parent = Load32(tables + uint32_t(depth) * 4 - 4), which = code >> ((before - int32_t(tableBits)) & 31);
            Store32(places + uint32_t(depth) * 4, code);
            Store8(entry, bits);
            Store8(entry + 1, tableBits);
            Store32(entry + 4, uint32_t(int32_t(table - parent) >> 3) - which);
            Store64(parent + which * 8, Load64(entry));
            return true;
        }

        // What a code stands for
        void Describe(uint32_t at, uint32_t end)
        {
            if (at >= end)
            {
                Store8(entry, kIsWrong);
                return;
            }
            const uint32_t number = Load32(at);
            if (number < simpleCount)
            {
                Store32(entry + 4, number);
                Store8(entry, number < kLetterCodes ? 0 : kIsEnd);
                return;
            }
            const uint32_t offset = (number - simpleCount) * 4, bits = Load32(moreBits + offset);
            Store32(entry + 4, Load32(bases + offset));
            Store8(entry, bits + kIsNumber);
        }

        // The next code. They count with their bits turned around: the first bit changes most seldom
        void NextCode(int32_t length)
        {
            uint32_t bit = ShiftBit(uint32_t(length) - 1);
            for (; (code & bit) != 0; bit >>= 1)
                code ^= bit;
            code ^= bit;
            // Back from tables that are full
            while ((code & (ShiftBit(uint32_t(before)) - 1)) != Load32(places + uint32_t(depth) * 4))
            {
                --depth;
                before -= int32_t(tableBits);
            }
        }

        bool FillTables(uint32_t shortest, uint32_t usedCodes)
        {
            uint32_t at = sorted;
            const uint32_t end = sorted + usedCodes * 4;
            Store32(places, 0);
            Store32(tables, 0);
            before = -int32_t(tableBits);
            for (int32_t length = int32_t(shortest); length <= longest; ++length)
                for (uint32_t left = Count(uint32_t(length)); left-- != 0;)
                {
                    while (length > before + int32_t(tableBits))
                        if (!AddTable(length, left))
                            return false;
                    Store8(entry + 1, uint32_t(length - before));
                    Describe(at, end);
                    if (at < end)
                        at += 4;
                    // All entries that begin with this code
                    const uint32_t step = ShiftBit(uint32_t(length - before));
                    for (uint32_t i = code >> (before & 31); i < tableSize; i += step)
                        Store64(table + i * 8, Load64(entry));
                    NextCode(length);
                }
            return true;
        }

        int32_t Build(uint32_t bitsAt)
        {
            for (uint32_t i = 0; i <= kMostBits; ++i)
                Store32(counts + i * 4, 0);
            uint32_t from = codeLengths, left = codeCount;
            do
            {
                const uint32_t length = Load32(from);
                Store32(counts + length * 4, Count(length) + 1);
                from += 4;
            } while (--left != 0);
            if (Count(0) == codeCount)
            {
                // None of the codes is used
                Store32(treeAt, 0);
                Store32(bitsAt, 0);
                return kDone;
            }
            uint32_t shortest = 1;
            while (shortest <= kMostBits && Count(shortest) == 0)
                ++shortest;
            longest = kMostBits;
            while (longest != 0 && Count(uint32_t(longest)) == 0)
                --longest;
            tableBits = std::min(std::max(Load32(bitsAt), shortest), uint32_t(longest));
            Store32(bitsAt, tableBits);
            const int32_t free = CountFree(shortest);
            if (free < 0)
                return kTooMany;
            Store32(counts + uint32_t(longest) * 4, Count(uint32_t(longest)) + uint32_t(free));
            if (!FillTables(shortest, Sort()))
                return kTooMany;
            return free != 0 && longest != 1 ? kTooFew : kDone;
        }
    };
}

// A player uses what lies or stands in front of them: gets into a vehicle, takes a piece of equipment, works a switch, or trades weapons with
// a character. If another console decides what happens, it is asked.
//   In:  r3 player
//        r4 reach: {(2 bytes) what is to be done, +2 (2 bytes) which seat, +4 the object}
//   Out: r3 = 1 if something was done
H3_REPLACE_INT(821DE3A0, player_use_thing_in_reach, {
    // what is to be done
    enum { kEquipment = 2, kDevice = 3, kEnterSeat = 4, kBoardSeat = 5, kRefused = 6, kTradeWeapons = 7, kPlantSeat = 8 };
    constexpr uint32_t kDeviceTypes = 1 << 4 | 1 << 7 | 1 << 8, kVehicleTypes = 1 << 0 | 1 << 1 | 1 << 12, kEquipmentTypes = 1 << 3,
        kBipeds = 1 << 0;
    const uint32_t player = ctx.r3.u32, reach = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368 - 80);
    const uint32_t room = frame.Address(0), playerData = TlsElement(ctx, kPlayers, player, 880), what = Load16(reach);
    // Is the thing still there, and is it of the right type?
    const auto IsThere = [&](uint32_t types) { return True(Call(ctx, base, reference_object_is_type, player, types, reach)); };
    const auto Unit = [&] { return Load32(playerData + 40); };
    switch (what)
    {
    case kDevice:
    {
        if (!IsThere(kDeviceTypes))
            return 0;
        constexpr uint32_t kHowSoon = 1584;
        if (!AnotherDecides(ctx))
            Call(ctx, base, terminal_or_control_use, Load32(reach + 4), Unit());
        else if (const uint32_t unit = Unit(); True(Call(ctx, base, object_player_is_here_on_client, unit, 0u)))
        {
            // The order of the two is the other way around here
            Store32(room + 12, unit);
            Store32(room + 8, Load32(reach + 4));
            Call(ctx, base, simulation_event_send, uint32_t(shared_events::kDeviceTouch), 2u, room + 8, kNone, 0u, 0u,
                Load32(kNetworkSettings + kHowSoon));
        }
        // The hint how to do this isn't needed for a while
        const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4);
        if (user != kNone)
            Store8(TlsSlot(ctx, tls::kPlayerTraining) + user * 532 + 477, Load16(TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
        return 1;
    }
    case kEnterSeat:
    case kBoardSeat:
    case kPlantSeat:
        // All ways into a vehicle go the same way from here
        return IsThere(kVehicleTypes) ? TakeSeat(ctx, base, playerData + 40, reach, room) : 0;
    case kRefused:
        PlayRefusal(ctx, base, player);
        return 1;
    case kTradeWeapons:
        if (!IsThere(kBipeds) || AnotherDecides(ctx))
            return 0;
        return DoAction(ctx, base, Load32(reach + 4), room + 96, actions::kWeaponTrade, player);
    case kEquipment:
    {
        if (!IsThere(kEquipmentTypes))
            return 0;
        const uint32_t equipment = Load32(reach + 4), unit = Unit();
        if (!True(Call(ctx, base, unit_can_take_equipment, unit, equipment)))
            return 0;
        if (!AnotherDecides(ctx))
            return DoAction(ctx, base, Unit(), room + 160, actions::kEquipmentPickup, equipment);
        if (True(Call(ctx, base, object_player_is_here_on_client, unit, 1u)))
        {
            constexpr uint32_t kHowSoon = 1744;
            Store16(room, 0);
            AskForIt(ctx, base, shared_events::kUnitEquipmentPickup, room + 16, unit, equipment, 2, room, kHowSoon);
        }
        return 1;
    }
    default:
        return 0;
    }
})

// Does what the chosen place on the page for files on the internet allows: shows how far the transfer is, or the file that is there, or
// offers to store a file; and tells why it isn't possible.
//   In:  r3 screen: the page: {.., +64 the window, .., +200 who asked for it, .., +364 its sounds, .., +6816 the file that shall be
//          stored, .., +6920 and +6928 (8 bytes) whose page it is, .., +23344 (8 bytes) all room, +23352 how many places, .., +23880 the
//          files, 304 bytes each, .., +31488 the room that is used, +31492 how many places are}
//        r4 event: {.., +16 the user}
//        r5 listName: which list
//        r6 button: the line that was pressed
//        r7 data: what the list shows
//   Out: r3 = 1 if it was handled
H3_REPLACE_INT(824B1930, online_file_page_press_item, {
    constexpr uint32_t kMostPlaces = 25;
    const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, listName = ctx.r5.u32, button = ctx.r6.u32, data = ctx.r7.u32;
    GuestFrame frame(ctx, base, 2576 - 80);
    const uint32_t isForShop = frame.Address(0), room = frame.Address(16);
    // Which place was pressed? One of them can lead to the shop
    const uint32_t place = CallMethod(ctx, base, button, 20);
    if (place < kMostPlaces && listName == menu::kSidebar)
    {
        Store32(isForShop, 0);
        if (!True(CallMethod(ctx, base, data, 44, place, menu::kBnetPro, isForShop)))
            Store32(isForShop, 0);
        if (Load32(isForShop) == 0)
        {
            ShowFilePlace(ctx, base, screen, event, place, room);
            return 1;
        }
        if (ShowShop(ctx, base, screen))
            return 1;
    }
    // What all pages of this kind do
    if (listName == menu::kInsigniaData)
        return 0;
    return Call(ctx, base, main_page_press_line, screen, event, listName, button, data);
})

// Something moves into up to three surfaces at once. Gives the direction that leads away from all of them.
//   In:  r3 place: isn't used
//        r4 way: where it wants to go
//        r5 direction: gets the direction, length 1
//        r6 count: how many surfaces there are
//        r7 planes: the surfaces, 16 bytes each {the direction that they look, ..}
//   Out: r3 = where the direction is, or 0 if nothing is in the way
H3_REPLACE_INT(8228CF50, surfaces_get_way_out, {
    constexpr uint32_t kAgainst = 0x82001324;  // -0.025: less than this doesn't count as moving into a surface
    constexpr uint32_t kMost = 3;
    const uint32_t wayAt = ctx.r4.u32, to = ctx.r5.u32, planes = ctx.r7.u32;
    const int32_t count = ctx.r6.s32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Plane = [&](uint32_t which) { return ReadVector(planes + which * 16); };
    const Vector way = ReadVector(wayAt);

    // Look for the surface that is most in the way. Then slide along it, and see what is in the way then
    Vector now = way;
    uint32_t found[kMost], foundCount = 0;
    while (foundCount < kMost)
    {
        double lowest = Real(kLargest);
        uint32_t which = kNone;
        for (int32_t i = 0; i < count; ++i)
        {
            const Vector plane = Plane(uint32_t(i));
            // The original does four at once, each a bit differently
            const bool isLast = i >= (count & ~3), isSecond = (i & 3) == 1;
            const double along = isLast || isSecond ? DotFromX(plane, now) : DotFromZ(plane, now);
            if (along < Real(kAgainst) && along < lowest)
            {
                lowest = along;
                which = uint32_t(i);
            }
        }
        if (which == kNone)
            break;
        found[foundCount++] = which;
        if (foundCount == 1)
        {
            const Vector into = Times(Plane(which), lowest);
            now = {Single(way.x - into.x), Single(way.y - into.y), Single(way.z - into.z)};
        }
        else if (foundCount == 2)
        {
            // Along the edge between the two
            const Vector a = Plane(found[0]), b = Plane(found[1]);
            Vector edge = {AddProduct(a.y, b.z, -Single(a.z * b.y)), AddProduct(b.x, a.z, -Single(a.x * b.z)),
                           AddProduct(a.x, b.y, -Single(b.x * a.y))};
            MakeUnit(edge, Length(edge));
            now = Times(edge, DotFromY(way, edge));
        }
    }
    if (foundCount == 0)
        return 0;

    // The one that is most against the way itself
    uint32_t worst = 0;
    double lowest = Real(kLargest);
    for (uint32_t i = 0; i < foundCount; ++i)
        if (const double along = DotFromZ(way, Plane(found[i])); along < lowest)
        {
            lowest = along;
            worst = i;
        }
    if (foundCount == 1)
    {
        Copy(to, planes + found[0] * 16, 12);
    }
    else
    {
        // Each surface pushes back as much as the way goes into it. If that adds up to nothing, only the worst one counts
        const auto SetUnit = [&](Vector sum) {
            WriteVector(to, sum);
            if (MakeUnit(sum, Length(sum)))
                WriteVector(to, sum);
            else
                Copy(to, planes + found[worst] * 16, 12);
        };
        const Vector a = Plane(found[0]), b = Plane(found[1]);
        const Vector pushA = Times(a, -DotFromZ(a, way)), pushB = Times(b, -DotFromZ(b, way));
        SetUnit({Single(pushB.x + pushA.x), Single(pushB.y + pushA.y), Single(pushB.z + pushA.z)});
        if (foundCount == kMost)
        {
            const Vector c = Plane(found[2]), sum = ReadVector(to);
            const Vector push = Times(c, -AddProduct(c.z, way.z, AddProduct(c.x, way.x, Single(c.y * way.y))));
            SetUnit({Single(sum.x + push.x), Single(sum.y + push.y), Single(push.z + sum.z)});
        }
    }
    Vector out = ReadVector(to);
    const double length = Single(std::sqrt(AddProduct(out.z, out.z, AddProduct(out.x, out.x, Single(out.y * out.y)))));
    if (!MakeUnit(out, length))
        return 0;
    WriteVector(to, out);
    return length != Real(kZero) ? to : 0;
})

// (zlib: huft_build) Makes the tables with which codes of different lengths are read quickly. A table that would be too large refers to
// further ones. Two more arguments are on the stack: at r1+84 where it says how many entries are used, and at r1+92 room for the codes,
// sorted by their length.
//   In:  r3 codeLengths: how many bits each code has, at most 15; 0 = this one isn't used
//        r4 codeCount: how many codes
//        r5 simpleCount: the codes below this number are letters; the others have a base and more bits
//        r6 bases
//        r7 moreBits
//        r8 treeAt: gets the first table
//        r9 bitsAt: how many bits a table should look at; gets how many it does
//        r10 room: the memory for tables, 8 bytes for each entry
//   Out: r3 = 0, -3 = there are too many codes, or -5 = there are too few
H3_REPLACE_INT(8239C168, inflate_build_tree, {
    // The last two are on the stack
    const uint32_t usedAt = Load32(ctx.r1.u32 + 84), sorted = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 368);
    TreeBuilder builder{ctx, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r10.u32, usedAt, sorted,
        frame.Address(0),
                        frame.Address(16), frame.Address(80), frame.Address(144)};
    return uint32_t(builder.Build(ctx.r9.u32));
})
