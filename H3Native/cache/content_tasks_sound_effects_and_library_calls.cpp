// Functions for the files that users have stored (each has an entry of 576 bytes and can be opened, closed, deleted and checked), for
// films while they are written, for sound effects, and a few from libraries: texts of any length, and turning around the bytes of a
// crash file.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cache/stored_file.h"
#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(821A7EA8, film_writer_write_packed);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821AB008, wide_text_append);
H3_GAME_FUNCTION(821AC700, atomic_set_bit);
H3_GAME_FUNCTION(821AD5B0, file_create);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE0C8, file_set_position);
H3_GAME_FUNCTION(821AE220, file_read_bytes);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E82E8, stored_file_read_head);
H3_GAME_FUNCTION(821E84A8, list_kind_to_stored_kind);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82281D38, text16_copy_128);
H3_GAME_FUNCTION(82282E18, content_make_file_name);
H3_GAME_FUNCTION(822838B8, saved_file_list_close);
H3_GAME_FUNCTION(82283A98, content_catalogue_free_slots);
H3_GAME_FUNCTION(82284EF0, stored_file_works_end);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(822F4910, smooth_step_get_length);
H3_GAME_FUNCTION(822F50E0, smooth_way_plan_step);
H3_GAME_FUNCTION(822F63E8, content_entry_open);
H3_GAME_FUNCTION(822F6640, content_entry_close);
H3_GAME_FUNCTION(822F6750, content_entry_set_kind);
H3_GAME_FUNCTION(822F67C0, content_entry_set_catalogue);
H3_GAME_FUNCTION(822F6830, content_entry_get_title);
H3_GAME_FUNCTION(822F69B8, content_entry_get_file);
H3_GAME_FUNCTION(822F6AC8, content_entry_get_root);
H3_GAME_FUNCTION(822F6B50, content_entry_set_facts);
H3_GAME_FUNCTION(822F6F20, wide_text_get_length_128);
H3_GAME_FUNCTION(822F7330, content_task_open);
H3_GAME_FUNCTION(822F7D08, sound_effect_library_load);
H3_GAME_FUNCTION(822F8528, string_give_memory_back);
H3_GAME_FUNCTION(822F8890, string_grow);
H3_GAME_FUNCTION(822F8990, string_allocate);
H3_GAME_FUNCTION(822F8AE8, sample_block_add);
H3_GAME_FUNCTION(822F9058, sound_mix_settings_clear);
H3_GAME_FUNCTION(822FEEC0, film_writer_write_head);
H3_GAME_FUNCTION(822FF258, film_writer_note_chunk);
H3_GAME_FUNCTION(82397FA0, deflate_end);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(82582530, CloseHandle);
H3_GAME_FUNCTION(8258C298, RtlAllocateHeap);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
PPC_EXTERN_FUNC(sub_8258D7C0);
PPC_EXTERN_FUNC(sub_8258DAC8);
H3_GAME_FUNCTION(8258DEF0, memory_move);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F600, game_wcsstr);
H3_GAME_FUNCTION(82590CA0, memory_copy_checked);
H3_GAME_FUNCTION(8259E468, GetProcAddress);
H3_GAME_FUNCTION(8259FB68, XContentCreateEx);
H3_GAME_FUNCTION(8259FBD0, XContentDelete);
H3_GAME_FUNCTION(8259FBD8, XContentClose);
H3_GAME_FUNCTION(8259FBE0, XContentFlush);
H3_GAME_FUNCTION(8259FBE8, XContentCreateEnumerator);
H3_GAME_FUNCTION(8259FBF0, XContentGetDeviceData);
H3_GAME_FUNCTION(8259FBF8, XEnumerate);
H3_GAME_FUNCTION(8259FFB8, XShowDeviceSelectorUI);
H3_GAME_FUNCTION(826C05C8, sound_engine_set_frame_callback);
PPC_EXTERN_FUNC(sub_826BFE20);
PPC_EXTERN_FUNC(sub_826C07E0);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);  // the console's own
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptAesCbc);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnDwLePkcs1Format);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnQwNeRsaPubCrypt);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptBnQw_SwapDwQwLeBe);  // the console's own
PPC_EXTERN_FUNC(__imp__XeCryptRandom);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    using namespace h3::native::cache::stored_file;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using h3::native::Whole;

    // Places in the game's memory
    constexpr uint32_t kNoName = 0x820009C0;  // an empty name
    constexpr uint32_t kNoText = 0x82000A74;  // an empty text
    constexpr uint32_t kOne256th = 0x82000A7C;  // 0.00390625: 1 / 256
    constexpr uint32_t kColon = 0x82000AE4;  // the letters ":\"
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kFour = 0x8202A1A4;  // 4
    constexpr uint32_t kSix = 0x820397E4;  // 6
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRootFormat = 0x820423C4;  // the text "%s:\"
    constexpr uint32_t kBracket = 0x820423CC;  // the letter "("
    constexpr uint32_t kEffect1 = 0x82042528;  // the name "Q10,EQ1M", an effect with one filter
    constexpr uint32_t kEffect4 = 0x82042534;  // the name "Q10,EQ4M", an effect with four filters
    constexpr uint32_t kEffectLimiter = 0x82042540;  // the name "L360,L3M6", an effect that keeps loud sounds down
    constexpr uint32_t kFunctionsOfException = 0x8204254C;  // the functions of the library's class for problems (std::exception)
    constexpr uint32_t kFunctionsOfBadAllocation = 0x82042558;  // the functions of its class for "no memory left" (std::bad_alloc)
    constexpr uint32_t kFunctionsOfTableEffect = 0x820425A0;  // the functions of an effect with a table
    constexpr uint32_t kFunctionsOfPlainEffect = 0x820425CC;  // the functions of the effect that it is made from
    constexpr uint32_t kFilmKey = 0x8274B5A8;  // the key for the film's head
    constexpr uint32_t kProblemHandler = 0x827C8BB4;  // what the library calls before it reports a problem, or 0
    constexpr uint32_t kEffectFunction2 = 0x828C43E0;  // where the address of function 2 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction3 = 0x828C43E4;  // where the address of function 3 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction1 = 0x828C43E8;  // where the address of function 1 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction4 = 0x828C43EC;  // where the address of function 4 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction5 = 0x828C43F0;  // where the address of function 5 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction6 = 0x828C43F4;  // where the address of function 6 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction7 = 0x828C43F8;  // where the address of function 7 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction15 = 0x828C43FC;  // where the address of function 15 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction16 = 0x828C4400;  // where the address of function 16 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction17 = 0x828C4404;  // where the address of function 17 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction18 = 0x828C4408;  // where the address of function 18 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction19 = 0x828C440C;  // where the address of function 19 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction8 = 0x828C4410;  // where the address of function 8 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction9 = 0x828C4414;  // where the address of function 9 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction10 = 0x828C4418;  // where the address of function 10 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction11 = 0x828C441C;  // where the address of function 11 of the library with sound effects is kept
    constexpr uint32_t kEffectFunction12 = 0x828C4420;  // where the address of function 12 of the library with sound effects is kept
    constexpr uint32_t kCatalogueHasChanged = 0x8296E759;  // 1 if a menu must read a catalogue again

    // In an entry of a catalogue: what the console says about the file
    constexpr uint32_t kConsoleFacts = 264, kUserSize = 2512;
    constexpr uint32_t kNotSignedIn = 0x80004005;  // the console's number for "it didn't work"

    // A PC reads the bytes of a number the other way round
    void SwapShort(uint32_t at) { Store16(at, __builtin_bswap16(uint16_t(Load16(at)))); }
    void SwapWord(uint32_t at) { Store32(at, __builtin_bswap32(Load32(at))); }
    void SwapTwoWords(uint32_t at) { Store64(at, __builtin_bswap64(Load64(at))); }
    void SwapWords(uint32_t from, uint32_t end)
    {
        for (; from < end; from += 4)
            SwapWord(from);
    }

    // What the system's thread can do with a stored file (content_task_begin)
    enum LaterWork : uint32_t { kOpenWork = 0, kDeleteWork = 1, kFlushWork = 2, kCloseWork = 3 };

    // How a file is opened. The last three are about moving it with the console's own menus
    enum How : uint32_t { kMakeNew = 1, kOpenOld = 2, kStaysWithUser = 4, kStaysOnStorage = 8, kNeedsSignature = 16 };

    // The same in the numbers of the console
    uint32_t FlagsForConsole(uint32_t how)
    {
        const uint32_t whatToDo = (how & kOpenOld) != 0 ? 3 : (how & kMakeNew) != 0 ? 2 : 0;
        return whatToDo | (how & (kStaysWithUser | kStaysOnStorage | kNeedsSignature)) << 2;
    }

    // Whose file it is
    uint32_t UserOf(uint32_t entry)
    {
        const uint32_t catalogue = Load32(entry + 12);
        return catalogue != 0 ? Load32(catalogue) : kNone;
    }

    // Gives work with a stored file to the system's thread. A catalogue has one place for work {its functions, .., +8 what is to be done, +12 with
    // which entry, +16 how, +20 how large the file may become}
    uint32_t WorkLater(PPCContext& ctx, uint8_t* base, uint32_t catalogue, uint32_t entry, uint32_t what, uint32_t how, uint32_t size)
    {
        constexpr uint32_t kEmptyPlace = 28;
        const uint32_t work = catalogue + 592;
        CallIndirect(ctx, base, Load32(Load32(work) + kEmptyPlace), work);
        Store32(work + 12, entry);
        Store32(work + 16, how);
        Store32(work + 20, size);
        Store32(work + 8, what);
        return Call(ctx, base, shared_places_add, work);
    }
}

// Works out how a body moves smoothly to its goal. If the goal lies on something that moves, everything is measured from there.
//   In:  r3 leftover1: handed on
//        r4 way: gets the way
//        r5 body: what is known about the body
//   Out: r3 = what the called function gives
// (name unconfirmed)
H3_REPLACE_INT(822F4C48, body_find_smooth_way, {
    constexpr uint32_t kGoesAlong = 0x80;  // the body stands on something that moves
    // What is known about the body {.., +12 bits, .., +196 (byte) the goal may have changed, .., +204 how long a tick is, +208 goal,
    // +220 pull, .., +248 where it is, .., +296 direction, +308 its speed, +320 the speed of what it stands on}
    const uint32_t leftover1 = ctx.r3.u32, way = ctx.r4.u32, body = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t speed = frame.Address(16), pull = frame.Address(32), carrier = body + 320;
    const uint32_t marks = Load32(body + 12);
    Copy(pull, body + 220, 12);
    Copy(speed, body + 308, 12);
    if ((marks & kGoesAlong) != 0)
        for (uint32_t i = 0; i < 12; i += 4)
        {
            StoreFloat(speed + i, Single(Real(speed + i) - Real(carrier + i)));
            StoreFloat(pull + i, Single(Real(pull + i) - Real(carrier + i)));
        }
    // The last two arguments are on the stack
    const uint32_t goalMayHaveChanged = Load8(body + 196);
    Store32(frame.Address(12), body + 248);
    Store32(frame.Address(4), speed);
    ctx.f2.f64 = Real(body + 204);
    const uint32_t result = Call(ctx, base, smooth_way_plan_step, leftover1, way, 0u, 0u, goalMayHaveChanged, pull, body + 208, body + 296);
    // The new speed is one of the world again
    if ((Load32(body + 12) & kGoesAlong) != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + 12 + i, Single(Real(way + 12 + i) + Real(carrier + i)));
    return result;
})

// Tells how long a smooth movement has to go with full speed, after its first part (getting faster) and before its last one (getting slower).
//   In:  r3 way: {two bits, +4 the longest time, or 0, .., +12 how many steps}
//        f1 distance: how long the whole movement takes, in seconds
//   Out: f1 = the time in steps, at least 0.0001; 6 if the steps are too small
// (name unconfirmed)
H3_REPLACE_DOUBLE(822F5008, smooth_way_get_time, {
    const double distance = ctx.f1.f64;
    const uint32_t way = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double zero = Real(kZero), half = Real(kHalf), longest = Real(way + 4);
    // Never longer than the longest time that is allowed
    const double time = longest != zero && distance > longest ? longest : distance;
    ctx.f1.f64 = time;
    Call(ctx, base, smooth_step_get_length, way, Load32(way + 12), Load32(way) & 1);
    const double step = ctx.f1.f64;
    // Too small to count with
    if (step < Real(kThousandth))
        return Real(kSix);
    // The first part takes two and a half steps, (2 + 3) / 2, and the last one two, 4 / 2
    const double firstPart = Single(Single(step * Real(kTwo) + Single(step * Real(kThree))) * half);
    const double lastPart = Single(Single(step * Real(kFour)) * half);
    // What is left, counted in steps, and six more
    const double rest = Single(time - Single(std::max(zero, firstPart) + lastPart));
    const double steps = Single(Single(rest / step) + Real(kSix));
    return std::max(Real(kTenThousandth), steps);
})

// Asks the console to let the user choose a storage, such as a memory card.
//   In:  r3 task: what is known about the question {.., +8 gets the answer, +12 which user, +16 how much room is needed (bytes), +20 gets the
//        storage, +24 (byte) 1: ask also if there is only one storage}
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = 0 if it worked, else a number for the problem
H3_REPLACE_INT(822F5A10, storage_choice_ask, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHasAnswer = 2, kAlwaysAsk = 512, kAnyKind = 1;
    // There is no answer yet
    const uint32_t result = Load32(task + 8);
    Store32(result, Load32(result) & ~kHasAnswer);
    const uint32_t isForced = Load8(task + 24), device = Load32(task + 20), size = Load32(task + 16), user = Load32(task + 12);
    // Only somebody who is signed in can store something
    const uint32_t userOffset = user * 2512;
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + userOffset)))
        return kNotSignedIn;
    return Call(ctx, base, XShowDeviceSelectorUI, user, kAnyKind, isForced != 0 ? kAlwaysAsk : 0, Whole{uint64_t(size)}, device, overlapped);
})

// Gives facts about a storage.
//   In:  r3 device: the number of the storage
//        r4 kind: gets 1 for a hard disk, 0 for a memory card, kNone for something else
//        r5 size: gets how big it is
//        r6 free: gets how much is free
//        r7 name: gets its name (128 letters)
//   Out: r3 = 1 if it is there, else 0
H3_REPLACE_INT(822F5E40, storage_get_facts, {
    const uint32_t device = ctx.r3.u32, kind = ctx.r4.u32, size = ctx.r5.u32, free = ctx.r6.u32, name = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    enum Kind : uint32_t { kHardDisk = 1, kMemoryCard = 2 };  // the console's numbers
    constexpr uint32_t kNoStorage = 0xCACACACA;
    if (device == kNoStorage)
        return 0;
    // The console's answer {the storage, its kind, (8 bytes) its size, (8 bytes) how much is free, its name}
    const uint32_t facts = frame.Address(0);
    Call(ctx, base, memory_fill, facts + 4, 0u, 76u);
    Store32(facts, device);
    if (Call(ctx, base, XContentGetDeviceData, device, facts) != 0)
        return 0;
    // Hand on what the caller wants to know
    if (kind != 0)
    {
        const uint32_t itsKind = Load32(facts + 4);
        Store32(kind, itsKind == kHardDisk ? 1 : itsKind == kMemoryCard ? 0 : kNone);
    }
    if (size != 0)
        Store64(size, Load64(facts + 8));
    if (free != 0)
        Store64(free, Load64(facts + 16));
    if (name != 0)
        Call(ctx, base, ustrncpy, name, facts + 24, 128u);
    return 1;
})

// Makes a new stored file: fills in its entry with the name for users and a file name, and has the console create it.
//   In:  r3 entry: its entry in the catalogue
//        r4 kind: the kind of file
//        r5 catalogue: the catalogue {which user, .., +592 the place for work}
//        r6 name: the name for users
//        r7 text: a text behind it, or 0
//        r8 how: how it is made (enum How)
//        r9 size: how big it may get, or less than 0
//        r10 isAtOnce: 1: waits until it is done
//   Out: r3 = 1 if it worked or was begun, else 0
H3_REPLACE_INT(822F5F20, content_file_make, {
    const uint32_t entry = ctx.r3.u32, kind = ctx.r4.u32, catalogue = ctx.r5.u32, name = ctx.r6.u32, text = ctx.r7.u32, how = ctx.r8.u32;
    const uint32_t size = ctx.r9.u32, isAtOnce = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 688);
    constexpr uint32_t kStoredKind = 1, kNoStorage = 0xCACACACA, kLetters = 128, kLastUser = 3;
    // Is there an entry left?
    if (int32_t(Call(ctx, base, content_catalogue_free_slots, catalogue, kind)) <= 0)
        return 0;
    // What the console has to know {on which storage, its own kind, the name for users, the name of the file}
    const uint32_t facts = frame.Address(32), title = facts + 8;
    const uint32_t user = Load32(catalogue);
    Store32(facts, user <= kLastUser ? Load32(kSignInWorkMark + user * 40) : kNoStorage);
    Store32(facts + 4, kStoredKind);
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(name + i * 2);
        Store16(title + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(title + kLetters * 2 - 2, 0);
    if (text != 0)
        Call(ctx, base, wide_text_append, title, text, kLetters);
    // The file's name comes from the time
    Call(ctx, base, content_make_file_name, kind, facts + 264);
    // Fill in the entry, which isn't in use until the end
    const uint32_t state = entry + 4;
    Barrier();
    Exchange(base, state, 0u);
    Call(ctx, base, content_entry_set_catalogue, entry, catalogue);
    Call(ctx, base, content_entry_set_kind, entry, kind);
    Call(ctx, base, content_entry_set_facts, entry, facts);
    if (!True(isAtOnce))
    {
        // As work for later: earlier work must end first
        Call(ctx, base, stored_file_works_end, Load32(entry + 12), entry, 0u);
        TakeCatalogues(ctx, base);
        const uint32_t wasAdded = WorkLater(ctx, base, catalogue, entry, kOpenWork, how, size);
        if (True(wasAdded))
            for (const uint32_t bit : {kIsUsedBit, kIsBusyBit, kIsNewBit})
                Call(ctx, base, atomic_set_bit, state, bit, 1u);
        ReleaseCatalogues(ctx, base);
        return wasAdded;
    }
    // Now: the console makes it. 0 as the last argument, on the stack, means that the call waits until it is done
    const uint32_t root = frame.Address(352), mostBytes = frame.Address(16);
    Store64(mostBytes, int32_t(size) >= 0 ? size : 0);
    Call(ctx, base, content_entry_get_root, entry, root, 0u, 0u);
    Store32(frame.Address(4), 0);
    const uint32_t problem = Call(ctx, base, XContentCreateEx, UserOf(entry), root, entry + kConsoleFacts, FlagsForConsole(how), 0u, 0u, 0u,
        Whole{Load64(mostBytes)});
    if (int32_t(problem) < 0)
        return 0;
    for (const uint32_t bit : {kIsUsedBit, kIsOpenBit, kIsNewBit})
        Call(ctx, base, atomic_set_bit, state, bit, 1u);
    return 1;
})

// Fills in the entry of a stored file that was found on a storage.
//   In:  r3 entry: its entry in the catalogue
//        r4 kind: the kind of file
//        r5 the catalogue
//        r6 facts: what the console says about it (308 bytes)
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F61F8, content_file_note, {
    const uint32_t entry = ctx.r3.u32, kind = ctx.r4.u32, catalogue = ctx.r5.u32, facts = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, content_entry_set_facts, entry, facts);
    Barrier();
    const uint32_t state = entry + 4;
    // Nobody may use the entry while it is filled in
    Exchange(base, state, 0u);
    Call(ctx, base, content_entry_set_catalogue, entry, catalogue);
    Call(ctx, base, content_entry_set_kind, entry, kind);
    // Now it is complete and can be used
    return Call(ctx, base, atomic_set_bit, state, 0u, 1u);
})

// Deletes a stored file, if its user is signed in.
//   In:  r3 entry: its entry in the catalogue
//   Out: r3 = 0 if it worked
H3_REPLACE_INT(822F6270, content_file_delete, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (!IsUsed(entry))
        return entry;
    // Work that has begun must end first
    Call(ctx, base, stored_file_works_end, Load32(entry + 12), entry, 0u);
    const uint32_t user = UserOf(entry);
    const uint32_t isSignedIn = Call(ctx, base, user_is_signed_in, kConsoleUsers + user * kUserSize);
    if (!True(isSignedIn))
        return isSignedIn;
    return Call(ctx, base, XContentDelete, user, entry + kConsoleFacts, 0u);
})

// Makes sure that everything that was written into a stored file is really on the storage.
//   In:  r3 entry: its entry in the catalogue
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822F6348, content_entry_flush, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 272);
    if (!IsUsed(entry))
        return 0;
    const uint32_t root = Call(ctx, base, content_entry_get_root, entry, frame.Address(0), 0u, 0u);
    return int32_t(Call(ctx, base, XContentFlush, root, 0u)) >= 0 ? 1 : 0;
})

// Opens a stored file, now or as work for later.
//   In:  r3 entry: its entry in the catalogue
//        r4 isNew: (byte) 1: empties it; 0: keeps what is in it
//        r5 staysWithUser: (byte) 1: it can't be moved to another user
//        r6 size: how large it may become
//        r7 isAtOnce: 1: waits until it is open
//   Out: r3 = 1 if it is open or will be, else 0
H3_REPLACE_INT(822F63E8, content_entry_open, {
    const uint32_t entry = ctx.r3.u32, isNew = ctx.r4.u32, staysWithUser = ctx.r5.u32, size = ctx.r6.u32, isAtOnce = ctx.r7.u32;
    GuestFrame frame(ctx, base, 336);
    constexpr uint32_t kIsDamaged = 1392;  // the console's number for this problem
    if (!IsUsed(entry))
        return 0;
    if ((MarksOf(entry) & kIsOpen) != 0)
        return 1;
    // Earlier work with it must end first
    if ((MarksOf(entry) & kIsBusy) != 0)
        Call(ctx, base, stored_file_works_end, Load32(entry + 12), entry, 0u);
    const uint32_t how = (uint8_t(isNew) != 0 ? kMakeNew : kOpenOld) | (uint8_t(staysWithUser) != 0 ? kStaysWithUser : 0);
    TakeCatalogues(ctx, base);
    uint32_t isGood = 0;
    if ((MarksOf(entry) & kIsOpen) != 0)
        isGood = 1;  // that work has opened it
    else if (True(isAtOnce))
    {
        // 0 as the last argument, on the stack, means that the call waits until it is done
        const uint32_t root = frame.Address(16);
        Call(ctx, base, content_entry_get_root, entry, root, 0u, 0u);
        Store32(frame.Address(4), 0);
        const uint32_t problem = Call(ctx, base, XContentCreateEx, UserOf(entry), root, entry + kConsoleFacts, FlagsForConsole(how), 0u, 0u, 0u,
            Whole{uint64_t(int64_t(int32_t(size)))});
        isGood = int32_t(problem) >= 0 ? 1 : 0;
        if (True(isGood))
            Call(ctx, base, atomic_set_bit, entry + 4, kIsOpenBit, 1u);
        else if (problem == kIsDamaged)
            Call(ctx, base, atomic_set_bit, entry + 4, kIsBrokenBit, 1u);
    }
    else
    {
        isGood = WorkLater(ctx, base, Load32(entry + 12), entry, kOpenWork, how, size);
        if (True(isGood))
            Call(ctx, base, atomic_set_bit, entry + 4, kIsBusyBit, 1u);
    }
    ReleaseCatalogues(ctx, base);
    return isGood;
})

// Closes a stored file, now or as work for later.
//   In:  r3 entry: its entry in the catalogue
//        r4 isAtOnce: 1: waits until it is closed
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F6640, content_entry_close, {
    const uint32_t entry = ctx.r3.u32, isAtOnce = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    if ((MarksOf(entry) & kIsOpen) == 0)
        return entry;
    if (True(isAtOnce))
    {
        const uint32_t root = Call(ctx, base, content_entry_get_root, entry, frame.Address(0), 0u, 0u);
        Call(ctx, base, XContentClose, root, 0u);
        return Call(ctx, base, atomic_set_bit, entry + 4, kIsOpenBit, 0u);
    }
    // Later: earlier work with it must end first
    Call(ctx, base, stored_file_works_end, Load32(entry + 12), entry, 0u);
    TakeCatalogues(ctx, base);
    // The catalogue has one place for work {its functions, .., +8 what is to be done, +12 with which entry}. The system's thread does it
    const uint32_t work = Load32(entry + 12) + 592;
    CallIndirect(ctx, base, Load32(Load32(work) + 28), work);
    Store32(work + 12, entry);
    Store32(work + 8, kCloseWork);
    if (True(Call(ctx, base, shared_places_add, work)))
        Call(ctx, base, atomic_set_bit, entry + 4, kIsBusyBit, 1u);
    return ReleaseCatalogues(ctx, base);
})

// Notes the kind of a stored file.
//   In:  r3 entry: its entry in the catalogue
//        r4 the kind
//   Out: r3 = a leftover
H3_REPLACE_INT(822F6750, content_entry_set_kind, {
    const uint32_t entry = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    TakeCatalogues(ctx, base);
    Store32(entry + 8, kind);
    return ReleaseCatalogues(ctx, base);
})

// Notes to which catalogue a stored file belongs.
//   In:  r3 entry: its entry in the catalogue
//        r4 the catalogue
//   Out: r3 = a leftover
H3_REPLACE_INT(822F67C0, content_entry_set_catalogue, {
    const uint32_t entry = ctx.r3.u32, catalogue = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    TakeCatalogues(ctx, base);
    Store32(entry + 12, catalogue);
    return ReleaseCatalogues(ctx, base);
})

// Gives the name of a stored file that the user sees.
//   In:  r3 entry: its entry in the catalogue
//        r4 title: gets the name (128 letters)
//   Out: r3 = where the name is
H3_REPLACE_INT(822F6830, content_entry_get_title, {
    const uint32_t entry = ctx.r3.u32, title = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    Store16(title, 0);
    if (IsUsed(entry))
    {
        // The name stands in the console's facts. Nobody may change it meanwhile
        TakeCatalogues(ctx, base);
        Call(ctx, base, ustrncpy, title, entry + kConsoleFacts + 8, 128u);
        ReleaseCatalogues(ctx, base);
    }
    return title;
})

// Gives the reference to the folder of a stored file, with which files in it can be opened.
//   In:  r3 entry: its entry in the catalogue
//        r4 reference: gets the reference
//   Out: r3 = 1 if it is used, else 0
H3_REPLACE_INT(822F6900, content_entry_get_reference, {
    const uint32_t entry = ctx.r3.u32, reference = ctx.r4.u32;
    GuestFrame frame(ctx, base, 272);
    if (!IsUsed(entry))
        return 0;
    // The name of a folder, which is why it has ":\" at the end
    const uint32_t root = Call(ctx, base, content_entry_get_root, entry, frame.Address(0), 0u, 1u);
    Call(ctx, base, file_reference_make, reference, root, 1u);
    return 1;
})

// Gives the name under which the console knows a stored file while it is open.
//   In:  r3 entry: its entry in the catalogue
//        r4 text: gets the name (256 letters)
//        r6 asPath: 1: with ":\" behind it, as the beginning of a path
//   Out: r3 = the text
H3_REPLACE_INT(822F6AC8, content_entry_get_root, {
    const uint32_t entry = ctx.r3.u32, text = ctx.r4.u32, asPath = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // Only if the name doesn't have it already
    if (True(asPath))
    {
        const uint32_t itsName = entry + 528;
        const uint32_t colon = Call(ctx, base, csstrstr, itsName, kColon);
        if (colon <= itsName)
        {
            Call(ctx, base, text_print_limited, text, 256u, kRootFormat, itsName);
            return text;
        }
    }
    // Else just the name
    Call(ctx, base, csstrncpy, text, entry + 528, 256u);
    Store8(text + 255, 0);
    return text;
})

// Copies what the console says about a stored file (308 bytes) into its entry.
//   In:  r3 entry: its entry in the catalogue
//        r4 facts: what the console says
//   Out: r3 = a leftover
H3_REPLACE_INT(822F6B50, content_entry_set_facts, {
    const uint32_t entry = ctx.r3.u32, facts = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    TakeCatalogues(ctx, base);
    Call(ctx, base, memory_move, entry + kConsoleFacts, facts, 308u);
    return ReleaseCatalogues(ctx, base);
})

// Checks the beginning of a stored file, which says what it is and who has made it. If it can't be read, a new one is made from the
// file's name.
//   In:  r3 entry: its entry in the catalogue
//   Out: r3 = 1 if the file could be opened, else 0
H3_REPLACE_INT(822F6CB0, content_entry_check_head, {
    constexpr uint32_t kLastStoredKind = 13;
    const uint32_t entry = ctx.r3.u32, head = entry + 16;
    GuestFrame frame(ctx, base, 848);
    const uint32_t kind = Load32(entry + 8);
    // Makes a beginning from the name that users see, without the "(1)" at its end
    const auto MakeHead = [&](uint32_t fileKind) {
        const uint32_t title = frame.Address(0), copy = frame.Address(256);
        Store16(copy, 0);
        Call(ctx, base, content_entry_get_title, entry, title);
        Call(ctx, base, text16_copy_128, copy, title);
        uint32_t bracketAt = 0;
        if (int32_t(Call(ctx, base, wide_text_get_length_128, copy)) > 0)
            bracketAt = Call(ctx, base, game_wcsstr, copy, kBracket);
        if (bracketAt != 0)
        {
            // The space before the bracket goes as well
            uint32_t length = (bracketAt - copy) / 2;
            if (length > 0 && Load16(title + length * 2 - 2) == ' ')
                --length;
            Store16(title + length * 2, 0);
        }
        Call(ctx, base, saved_file_make_head, head, Load32(Load32(entry + 12)), fileKind, title, kNoText, 0u, 0u);
    };
    // Reads the beginning of the file, which is open now. If there is no good one, the entry gets one that was made here
    const auto ReadHead = [&] {
        const uint32_t file = frame.Address(512), fileKind = Call(ctx, base, list_kind_to_stored_kind, kind);
        if (fileKind > kLastStoredKind || !True(Call(ctx, base, content_entry_get_file, entry, file)))
            return false;
        if (!True(Call(ctx, base, stored_file_read_head, file, head)))
        {
            MakeHead(fileKind);
            Call(ctx, base, atomic_set_bit, entry + 4, kIsCheckedBit, 1u);
            Call(ctx, base, atomic_set_bit, entry + 4, kIsBrokenBit, 1u);
        }
        return true;
    };
    bool isGood = false;
    // (the kinds 0 and 2 have no such beginning)
    if (kind != 0 && kind != 2)
    {
        TakeCatalogues(ctx, base);
        if (IsUsed(entry))
        {
            // Earlier work with it must end first, and it must be open
            const bool wasOpen = (MarksOf(entry) & kIsOpen) != 0;
            if ((MarksOf(entry) & kIsBusy) != 0)
                Call(ctx, base, stored_file_works_end, Load32(entry + 12), entry, 0u);
            if (!wasOpen)
                Call(ctx, base, content_entry_open, entry, 0u, 0u, 0u, 1u);
            if ((MarksOf(entry) & kIsOpen) != 0)
            {
                isGood = ReadHead();
                // Leave it as it was
                if (!wasOpen)
                    Call(ctx, base, content_entry_close, entry, 1u);
            }
        }
        ReleaseCatalogues(ctx, base);
    }
    Call(ctx, base, atomic_set_bit, entry + 4, kIsCheckedBit, isGood ? 1u : 0u);
    return isGood ? 1 : 0;
})

// Begins the next piece of work with a stored file: 0 opens it, 1 deletes it, 2 writes everything out, 3 closes it.
//   In:  r3 task: the work: +8 what to do, +12 the entry
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = 0 or a number for the error
H3_REPLACE_INT(822F7008, content_task_begin, {
    constexpr uint32_t kNotSignedIn = 0x80004005, kLock = 21, kUserSize = 2512;
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    // The file's entry {.., +12 its catalogue {whose it is, ..}, .., +264 how the console names it}
    const auto Entry = [&] { return Load32(task + 12); };
    const auto UserOf = [&](uint32_t entry) {
        const uint32_t catalogue = Load32(entry + 12);
        return catalogue != 0 ? Load32(catalogue) : kNone;
    };
    // The user can sign out while there is still work to do
    const auto IsSignedIn = [&](uint32_t user) { return True(Call(ctx, base, user_is_signed_in, kConsoleUsers + user * kUserSize)); };
    const uint32_t root = frame.Address(0);  // the name under which the console knows the open file

    uint32_t error = kNone;
    switch (Load32(task + 8))
    {
    case kOpenWork: error = Call(ctx, base, content_task_open, task, overlapped); break;
    case kDeleteWork:
    {
        const uint32_t entry = Entry(), user = UserOf(entry);
        error = IsSignedIn(user) ? Call(ctx, base, XContentDelete, user, entry + 264, overlapped) : kNotSignedIn;
        break;
    }
    case kFlushWork:
        Call(ctx, base, content_entry_get_root, Entry(), root, 0u, 0u);
        error = IsSignedIn(UserOf(Entry())) ? Call(ctx, base, XContentFlush, root, overlapped) : kNotSignedIn;
        break;
    case kCloseWork:
        error = kNotSignedIn;
        if (const uint32_t entry = Entry(); IsSignedIn(UserOf(entry)))
        {
            const uint32_t name = Call(ctx, base, content_entry_get_root, entry, root, 0u, 0u);
            error = Call(ctx, base, XContentClose, name, overlapped);
        }
        break;
    default: break;
    }
    ReleaseCatalogues(ctx, base);
    return error;
})

// Called when a piece of work with a stored file is over, whether it worked or not: the file isn't busy any more, and the entry of a deleted
// file is free again.
//   In:  r3 task: the work {its functions, .., +8 what was to be done, +12 with which entry}
//   Out: r3 = what the task's own function gives
H3_REPLACE_INT(822F72A8, content_task_complete, {
    const uint32_t task = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Load32(task + 12) + 4;
    Call(ctx, base, atomic_set_bit, state, kIsBusyBit, 0u);
    if (Load32(task + 8) == kDeleteWork)
    {
        Barrier();
        Exchange(base, state, 0u);
    }
    // The place for work is free
    const uint32_t functions = Load32(task);
    Store32(task + 12, 0);
    Store32(task + 8, kNone);
    return CallIndirect(ctx, base, Load32(functions + 28), task);
})

// Has the console open or make a stored file. The console works on it by itself.
//   In:  r3 task: the work {.., +12 the entry, +16 how (enum How), +20 how large it may become, or less than 0}
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = 0 or a number for the problem
H3_REPLACE_INT(822F7330, content_task_open, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    constexpr uint32_t kIsDamaged = 1392;
    const uint32_t entry = Load32(task + 12), how = Load32(task + 16), size = Load32(task + 20);
    const uint32_t root = frame.Address(32), mostBytes = frame.Address(16);
    Store64(mostBytes, int32_t(size) >= 0 ? size : 0);
    Call(ctx, base, content_entry_get_root, entry, root, 0u, 0u);
    // The user can have signed out in the meantime
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + UserOf(entry) * kUserSize)))
        return kNotSignedIn;
    Store32(frame.Address(4), overlapped);  // the last argument is on the stack
    const uint32_t problem = Call(ctx, base, XContentCreateEx, UserOf(entry), root, entry + kConsoleFacts, FlagsForConsole(how), 0u,
        0u, 0u,
        Whole{Load64(mostBytes)});
    if (problem == kIsDamaged)
        Call(ctx, base, atomic_set_bit, Load32(task + 12) + 4, kIsBrokenBit, 1u);
    return problem;
})

// Asks the console for the files of a user, and takes memory for up to 151 of them.
//   In:  r3 task: the work {.., +8 gets the console's list, .., +16 the user, +20 which search: 0 the files that the user stored, 1 what they
//        got from the marketplace, +24 which storage, +28 the memory, +32 and +36 how many each search found}
//        r4 overlapped: how the console tells that it is done
//   Out: r3 = 0 or a number for the problem; 1223 if there is no room for more
H3_REPLACE_INT(822F7450, content_enumerate_task_start, {
    const uint32_t task = ctx.r3.u32, overlapped = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    enum Search : uint32_t { kStored = 0, kFromMarket = 1 };
    constexpr uint32_t kMostFiles = 151, kEntrySize = 576, kFactsSize = 308, kNoRoom = 1223;
    // How many can still come?
    const uint32_t room = kMostFiles - Load32(task + 36) - Load32(task + 32);
    if (int32_t(room) <= 0)
        return kNoRoom;
    const uint32_t contentKind = Load32(task + 20) == kFromMarket ? 2 : 1;  // the console's numbers
    const uint32_t userOffset = Load32(task + 16) * 2512;
    if (!True(Call(ctx, base, user_is_signed_in, kConsoleUsers + userOffset)))
        return kNotSignedIn;
    // Ask the console for the list
    const uint32_t error = Call(ctx, base, XContentCreateEnumerator, Load32(task + 16), Load32(task + 24), contentKind, 0u, room, frame.Address(0),
        task + 8);
    if (error != 0)
        return error;
    // The first search takes the memory: 8 bytes that say how many entries there are, and the entries, all empty
    if (Load32(task + 28) == 0 && Load32(task + 20) == kStored)
    {
        const uint32_t memory = Call(ctx, base, shared_heap_allocate, 8 + kMostFiles * kEntrySize);
        uint32_t files = 0;
        if (memory != 0)
        {
            files = memory + 8;
            Store64(memory, kMostFiles);
            for (uint32_t i = 0; i < kMostFiles; ++i)
            {
                const uint32_t entry = files + i * kEntrySize;
                Store16(entry, 0);
                Store32(entry + 4, 0);
                Store32(entry + 8, kNone);
                Store32(entry + 12, 0);
                Call(ctx, base, memory_fill, entry + 16, 0u, 248u);
                Call(ctx, base, memory_fill, entry + kConsoleFacts, 0u, kFactsSize);
            }
        }
        Store32(task + 28, files);
    }
    // The console writes its facts about the files one after another into the same memory, behind those of the first search
    const uint32_t filesNow = Load32(task + 28);
    if (filesNow == 0)
        return error;
    return Call(ctx, base, XEnumerate, Load32(task + 8), filesNow + (Load32(task + 36) + Load32(task + 32)) * kFactsSize, room * kFactsSize, 0u,
        overlapped);
})

// The search for the files of a user didn't work: gives everything back, and notes that the catalogue must be read again.
//   In:  r3 task: the work
//   Out: r3 = a leftover
H3_REPLACE_INT(822F76E8, content_enumerate_task_complete, {
    // The task {functions, +4 flags, +8 the system's own search, +12 the catalogue, .., +28 the files that were found}
    constexpr uint32_t kIsOver = 2, kFileSize = 576, kMustReadAgain = 1, kTellGivenUp = 28;
    const uint32_t task = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if ((Load16(task + 4) & kIsOver) != 0)
        return task;
    // The catalogue has to be read again; if nobody needs it any more, it can go
    const uint32_t catalogue = Load32(task + 12);
    if (True(Call(ctx, base, allocation_is_live, catalogue)))
        Store32(catalogue + 664, Load32(catalogue + 664) | kMustReadAgain);
    else
        Call(ctx, base, saved_file_list_close, catalogue);
    if (const uint32_t search = Load32(task + 8); search != 0 && search != kNone)
    {
        Call(ctx, base, CloseHandle, search);
        Store32(task + 8, 0);
    }
    // Close the files. How many there are stands in the 8 bytes before the first one, where their memory begins
    if (const uint32_t files = Load32(task + 28); files != 0)
    {
        for (uint32_t i = 0; i < Load64(files - 8); ++i)
            Call(ctx, base, content_entry_close, files + i * kFileSize, 1u);
        Call(ctx, base, shared_heap_free, files - 8);
    }
    const uint32_t functions = Load32(task);
    Store32(task + 28, 0);
    Store32(task + 8, 0);
    const uint32_t last = CallIndirect(ctx, base, Load32(functions + kTellGivenUp), task);
    Store8(kCatalogueHasChanged, 1);
    return last;
})

// For six pieces that are needed: adds up how much memory of each kind that is, and finds the biggest one of each kind.
//   In:  r3 pieces: the six pieces: kind and size
//        r4 result: gets the sums
// (name unconfirmed)
H3_REPLACE_INT(822F77D8, memory_kinds_sum_up, {
    constexpr uint32_t kPieces = 6, kKinds = 3;
    const uint32_t pieces = ctx.r3.u32, result = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // For each kind of memory: the biggest piece, and all together
    const uint32_t biggest = frame.Address(0), sums = frame.Address(16);
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        Store32(biggest + kind * 4, 0);
        Store32(sums + kind * 4, 0);
    }
    for (uint32_t i = 0; i < kPieces; ++i)
    {
        const uint32_t kind = Load32(pieces + i * 8) * 4, size = Load32(pieces + i * 8 + 4);
        Store32(biggest + kind, std::max(Load32(biggest + kind), size));
        Store32(sums + kind, Load32(sums + kind) + size);
    }
    // The kinds 1 and 2 share their memory {biggest of 1 and 2, sum of 1 and 2, biggest of 0, sum of 0}
    Store32(result, std::max(Load32(biggest + 4), Load32(biggest + 8)));
    Store32(result + 4, Load32(sums + 4) + Load32(sums + 8));
    Store32(result + 8, Load32(biggest));
    Store32(result + 12, Load32(sums));
    return ctx.r3.u32;
})

// Loads the library with the sound effects of the console and finds its 19 functions. Ends the game if there is no such library.
//   Out: r3 = 1
H3_REPLACE_INT(822F7A00, sound_effect_functions_find, {
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kFunctions = 19;
    // Where the address of each function is kept, in the order of their numbers in the library, which begin with 1
    constexpr uint32_t kPlaces[kFunctions] = {
        kEffectFunction1, kEffectFunction2, kEffectFunction3, kEffectFunction4, kEffectFunction5, kEffectFunction6, kEffectFunction7,
        kEffectFunction8, kEffectFunction9, kEffectFunction10, kEffectFunction11, kEffectFunction12, kSoundEffectsDecode, kSoundEffectsBegin,
        kEffectFunction15, kEffectFunction16, kEffectFunction17, kEffectFunction18, kEffectFunction19};
    for (uint32_t i = 0; i < kFunctions; ++i)
        Store32(frame.Address(i * 4), kPlaces[i]);
    const uint32_t library = Call(ctx, base, sound_effect_library_load, 1u);
    if (library == 0)
        Call(ctx, base, game_stop_for_bad_disc);
    for (uint32_t i = 0; i < kFunctions; ++i)
    {
        const uint32_t place = Load32(frame.Address(i * 4));
        Store32(place, Call(ctx, base, GetProcAddress, library, i + 1));
        // (The original looks at the place and not at the function, so a function that is missing isn't noticed here)
        if (place == 0)
            return Call(ctx, base, game_stop_for_bad_disc);
    }
    Store8(kSoundMemoryHasBegun, 1);
    return 1;
})

// Checks whether the program for a sound effect is the expected one. Ends the game if not.
//   In:  r3 the effect
//        r4 name: its name
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822F7BA8, sound_effect_check_version, {
    // The versions that the game was made with, and who has made the effects
    constexpr uint32_t kVersion = 0x301, kMaker = 0x6E510004, kLimiterVersion = 0x10301, kLimiterMaker = 0x534C0005;
    const uint32_t name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Fail = [&] { return Call(ctx, base, game_stop_for_bad_disc); };  // ends the game
    const uint32_t effect = ctx.r3.u32 != 0 ? ctx.r3.u32 : Fail();
    // Ask the effect for its version and its maker
    const uint32_t version = frame.Address(0), maker = frame.Address(4);
    Store32(version, 0);
    Store32(maker, 0);
    if (CallIndirect(ctx, base, Load32(kEffectFunction1), effect, version, maker) == 0)
        Fail();
    const auto IsRight = [&](uint32_t rightVersion, uint32_t rightMaker) {
        return Load32(version) == rightVersion && Load32(maker) == rightMaker;
    };
    if (CompareTexts(name, kEffect1) != 0 && CompareTexts(name, kEffect4) != 0)
    {
        if (CompareTexts(name, kEffectLimiter) == 0)
        {
            if (IsRight(kLimiterVersion, kLimiterMaker))
                return 0;
            Fail();
        }
        Fail();  // an effect that the game doesn't know
    }
    if (!IsRight(kVersion, kMaker))
        Fail();
    return 0;
})

// Gives a value that a sound effect has measured.
//   In:  r3 effect: the effect {.., +48 a whole number, .., +56 (8 bytes) a number with a fraction}
//        r4 which: (byte) 0 the whole number, 1 the number with a fraction, else 0 is given
//        r6 value: gets it {the number, 0}
//   Out: r3 = 0
H3_REPLACE_INT(822F8060, sound_meter_get_value, {
    const uint32_t effect = ctx.r3.u32, which = ctx.r4.u32, value = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    enum Which : uint32_t { kWhole = 0, kFraction = 1 };
    constexpr uint32_t kLockSound = 0x10001, kUnlockSound = 0x10003;
    // What the caller gets {the number, 0}
    const uint32_t answer = frame.Address(0);
    StoreFloat(answer, Real(kZero));
    Store32(answer + 4, 0);
    // The thread that works on the sound must not change it now
    Call(ctx, base, sub_826BFE20, kLockSound);
    switch (uint8_t(which))
    {
    case kWhole:
        Store64(frame.Address(8), Load32(effect + 48));
        StoreFloat(answer, Single(double(Load32(effect + 48))));
        break;
    case kFraction: StoreFloat(answer, Single(std::bit_cast<double>(Load64(effect + 56)))); break;
    default: break;
    }
    Store64(value, Load64(answer));
    Call(ctx, base, sub_826BFE20, kUnlockSound);
    return 0;
})

// For a text of any length (std::string): gives its memory back, and keeps its first letters in itself. A function of the library for C++.
//   In:  r3 string: the text {.., +4 where the letters are, or up to 15 letters themselves, +20 how long it is, +24 how many fit}
//        r4 hasMemory: 1: it may have memory of its own
//        r5 length: how many letters stay
//   Out: r3 = nothing of use
H3_REPLACE_INT(822F8528, string_give_memory_back, {
    const uint32_t string = ctx.r3.u32, hasMemory = ctx.r4.u32, length = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kInside = 16;  // so many bytes fit into the text itself
    uint32_t last = string;
    if (True(hasMemory) && Load32(string + 24) >= kInside)
    {
        // The letters come back from the memory into the text
        const uint32_t memory = Load32(string + 4);
        last = string + 4;
        if (length != 0)
            last = Call(ctx, base, memory_copy_checked, string + 4, kInside, memory, length);
        if (memory != 0)
        {
            const uint32_t heap = Call(ctx, base, library_global_get);
            last = Call(ctx, base, RtlFreeHeap, heap, 0u, memory);
        }
    }
    Store32(string + 20, length);
    Store32(string + 24, kInside - 1);
    Store8(string + 4 + length, 0);
    return last;
})

// For a text of any length (std::string): makes sure that a number of letters fits. A function of the library for C++.
//   In:  r3 string: the text {.., +4 where the letters are, or up to 15 letters themselves, +20 how long it is, +24 how many fit}
//        r4 length: how many letters
//        r5 mayShrink: 1: memory that isn't needed is given back
//   Out: r3 = 1 if the length isn't 0, else 0
H3_REPLACE_INT(822F87B0, string_make_room, {
    const uint32_t string = ctx.r3.u32, length = ctx.r4.u32, mayShrink = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kInside = 16, kMostLetters = 0xFFFFFFFE;
    if (length > kMostLetters)
        Call(ctx, base, sub_8258DAC8);  // "the text is too long": ends the game
    const uint32_t room = Load32(string + 24), oldLength = Load32(string + 20);
    if (room < length)
        Call(ctx, base, string_grow, string, length, oldLength);
    else if (True(mayShrink) && length < kInside)
        Call(ctx, base, string_give_memory_back, string, 1u, std::min(length, oldLength));
    else if (length == 0)
    {
        // An empty text: its first letter is the end
        Store32(string + 20, 0);
        Store8(room >= kInside ? Load32(string + 4) : string + 4, 0);
    }
    return length != 0 ? 1 : 0;
})

// For a text of any length: takes a bigger piece of memory, at least half as big again as before. A function of a library.
//   In:  r3 string: the text
//        r4 length: how many letters must fit
//        r5 kept: how many letters stay
//   Out: r3 = a leftover
H3_REPLACE_INT(822F8890, string_grow, {
    // A text {.., +4 the letters, if there are at most 15; else where they are, .., +20 how many, +24 how many have room}
    constexpr uint32_t kLetters = 4, kLength = 20, kRoom = 24, kRoomInside = 16, kMost = 0xFFFFFFFE;
    const uint32_t string = ctx.r3.u32, length = ctx.r4.u32, kept = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // One less than a multiple of 16, and at least half as much again as before, so that a text that grows letter by letter
    // isn't copied each time
    const uint32_t oldRoom = Load32(string + kRoom), half = oldRoom / 2;
    uint32_t room = length | 15;
    if (room > kMost)
        room = length;
    else if (room / 3 < half && oldRoom <= kMost - half)
        room = oldRoom + half;
    const uint32_t memory = Call(ctx, base, string_allocate, room + 1, 0u);
    // Copy the letters, and give the old memory back
    const bool hadMemory = Load32(string + kRoom) >= kRoomInside;
    if (kept != 0)
        Call(ctx, base, memory_copy_checked, memory, room + 1, hadMemory ? Load32(string + kLetters) : string + kLetters, kept);
    if (hadMemory)
        if (const uint32_t oldMemory = Load32(string + kLetters); oldMemory != 0)
        {
            const uint32_t heap = Call(ctx, base, library_global_get);
            Call(ctx, base, RtlFreeHeap, heap, 0u, oldMemory);
        }
    Store32(string + kLetters, memory);
    Store32(string + kRoom, room);
    Store32(string + kLength, kept);
    // The end of the text
    Store8((room >= kRoomInside ? memory : string + kLetters) + kept, 0);
    return 0;
})

// Takes memory for a text (std::string). A function of the library for C++.
//   In:  r3 size: how many bytes
//   Out: r3 = where it is
// (name unconfirmed)
H3_REPLACE_INT(822F8990, string_allocate, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // More bytes than an address can count: reports "no memory left", which ends the game. (With a size of 32 bits this never happens)
    if (size != 0 && DivideUnsigned(kNone, size) < 1)
    {
        Store32(frame.Address(4), 0);
        Store32(frame.Address(0), kFunctionsOfBadAllocation);
        const uint32_t handler = Load32(kProblemHandler);
        if (handler != 0)
            CallIndirect(ctx, base, handler, frame.Address(0));
        // The report itself
        CallMethod(ctx, base, frame.Address(0), 8);
        Call(ctx, base, sub_8258D7C0, frame.Address(0));
        Store32(frame.Address(0), kFunctionsOfException);
    }
    // The library has a heap of its own
    const uint32_t heap = Call(ctx, base, library_global_get);
    return Call(ctx, base, RtlAllocateHeap, heap, 0u, size);
})

// Makes two pieces of memory for pieces of sound, one that is played and one that is filled, and tells the console to change them with
// each piece.
//   In:  r3 ring: gets what is known about them
//        r5 count: how many KB each has
//   Out: r3 = what the console gives
H3_REPLACE_INT(822F8A40, frame_block_ring_make, {
    const uint32_t ring = ctx.r3.u32, count = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kFrameBlockRingAdvance = 0x822F8BC0;  // changes the two pieces
    constexpr uint32_t kPieces = 2, kPieceSize = 8;
    const uint32_t bytes = count << 10;
    Store32(ring + 16, count);
    const uint32_t memory = Call(ctx, base, sound_memory_take, kNoName, 0u, kPieces * bytes);
    Store32(ring + 20, 0);
    // Each piece {how many KB, where it is}
    for (uint32_t i = 0; i < kPieces; ++i)
        Store64(ring + i * kPieceSize, uint64_t(count) << 32 | (memory + i * bytes));
    // Begin with silence
    for (uint32_t i = 0; i < kPieces; ++i)
        Call(ctx, base, memory_fill, Load32(ring + i * kPieceSize + 4), 0u, Load32(ring + i * kPieceSize) << 10);
    return Call(ctx, base, sound_engine_set_frame_callback, 0u, kFrameBlockRingAdvance, ring, ring + 32);
})

// A sound effect that adds the sound to a piece of memory, or adds what is in that piece to the sound.
//   In:  r3 the effect: +12 which part, +16 the memory, +20 which of the two
//        r4 buffers: the sound: 256 numbers
//   Out: r3 = 0
H3_REPLACE_INT(822F8C38, sound_block_effect_process, {
    enum What : uint32_t { kIntoMemory = 0, kFromMemory = 1 };
    constexpr uint32_t kSamples = 256;
    const uint32_t effect = ctx.r3.u32, buffers = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Where the samples are {.., +8 the samples}
    const uint32_t sound = frame.Address(8);
    Call(ctx, base, sub_826C07E0, buffers, sound);
    Call(ctx, base, sub_826BFE20, 0x10001u);
    const uint32_t part = Load32(effect + 12);
    Call(ctx, base, sub_826BFE20, 0x10003u);
    const uint32_t mixer = Load32(effect + 16), samples = Load32(sound + 8);
    if (mixer == 0 || part == kNone)
        return 0;
    if (const uint32_t what = Load32(effect + 20); what == kIntoMemory)
        Call(ctx, base, sample_block_add, mixer, part, Whole{uint64_t(kSamples) << 32 | samples});
    else if (what == kFromMemory)
    {
        // The memory {how many parts, the parts: 256 numbers each}
        const uint32_t memory = Load32(mixer + 24);
        if (memory == 0 || part >= Load32(memory))
            return 0;
        if (const uint32_t from = Load32(memory + 4) + part * kSamples * 4; from != 0)
            for (uint32_t i = 0; i < kSamples * 4; i += 4)
                StoreFloat(samples + i, Single(Real(from + i) + Real(samples + i)));
    }
    return 0;
})

// For effects that have no value to give: gives 0 and says that it isn't possible.
//   In:  r6 value: gets 0
//   Out: r3 = a number for an error
H3_REPLACE_INT(822F8DC0, sound_effect_get_nothing, {
    const uint32_t value = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kLockSound = 0x10001, kUnlockSound = 0x10003, kNotPossible = 0x80004005;
    const uint32_t answer = frame.Address(0);
    StoreFloat(answer, Real(kZero));
    Store32(answer + 4, 0);
    // The thread that works on the sound waits meanwhile
    Call(ctx, base, sub_826BFE20, kLockSound);
    Store64(value, Load64(answer));
    Call(ctx, base, sub_826BFE20, kUnlockSound);
    return kNotPossible;
})

// Makes an effect for sounds: clears its memory, and works out a table with 256 steps from 0 to 1.
//   In:  r3 the effect
//   Out: r3 = the effect
H3_REPLACE_INT(822F9118, sound_effect_construct_with_table, {
    const uint32_t effect = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // First it is a plain effect with its own lock and two sets of settings ..
    Store32(effect, kFunctionsOfPlainEffect);
    Store32(effect + 4, 1);
    Call(ctx, base, sound_mix_settings_clear, effect + 44);
    Call(ctx, base, sound_mix_settings_clear, effect + 97);
    Store8(effect + 150, 0);
    Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, effect + 16, 5u);
    // .. and then one with a table. What it remembers of the sound begins empty
    Store32(effect, kFunctionsOfTableEffect);
    Call(ctx, base, large_memset, effect + 1212, 0u, 12u);
    Call(ctx, base, large_memset, effect + 1228, 0u, 8u);
    Call(ctx, base, large_memset, effect + 1260, 0u, 12u);
    Call(ctx, base, large_memset, effect + 1276, 0u, 8u);
    Call(ctx, base, large_memset, effect + 1288, 0u, 1024u);
    const double zero = Real(kZero);
    StoreFloat(effect + 2316, zero);
    Call(ctx, base, large_memset, effect + 2320, 0u, 1024u);
    StoreFloat(effect + 3348, zero);
    // The table: step / 256
    const double perStep = Real(kOne256th);
    uint32_t stepAt = effect + 152;
    uint32_t step = 0;
    do
    {
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(step))));
        StoreFloat(stepAt, Single(ToReal(step) * perStep));
        stepAt = stepAt + 4;
        step = step + 1;
    } while (int32_t(step) < 256);
    return effect;
})

// Copies the settings of a sound effect (53 bytes), while nobody else can change them.
//   In:  r3 effect: the effect {.., +16 its lock, .., +97 the settings}
//        r5 which: (byte) which value of the effect; only 3, the settings, is possible
//        r6 buffer: {where they are copied to, how many bytes fit}
//   Out: r3 = 0, or a number for the problem
H3_REPLACE_INT(822F9F38, sound_effect_copy_settings, {
    const uint32_t effect = ctx.r3.u32, which = ctx.r5.u32, buffer = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSettings = 3, kSettingsSize = 53, kWrongArgument = 0x80070057;
    if (buffer == 0 || uint8_t(which) != kSettings || Load32(buffer + 4) != kSettingsSize)
        return kWrongArgument;
    // (the caller must have a place for them)
    const uint32_t to = Load32(buffer);
    if (to == 0)
        return kWrongArgument;
    const uint32_t lock = effect + 16;
    // The sound's own thread uses them too
    Call(ctx, base, __imp__RtlEnterCriticalSection, lock);
    Call(ctx, base, memory_copy, to, effect + 97, kSettingsSize);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, lock);
    return 0;
})

// Takes over new settings for a sound effect (53 bytes), while nobody else can read them.
//   In:  r3 effect: the effect {its functions, .., +16 its lock, .., +97 the settings, +150 (byte) 1 if they are new}
//        r5 which: (byte) which value of the effect; only 3, the settings, is possible
//        r6 buffer: {where they are, how many bytes}
//   Out: r3 = 0, or a number for the problem
H3_REPLACE_INT(822F9FB8, sound_effect_set_settings, {
    const uint32_t effect = ctx.r3.u32, which = ctx.r5.u32, buffer = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kSettings = 3, kSettingsSize = 53, kWrongArgument = 0x80070057, kTakeOver = 36;
    if (buffer == 0 || uint8_t(which) != kSettings || Load32(buffer + 4) != kSettingsSize)
        return kWrongArgument;
    // (without new settings there is nothing to do)
    const uint32_t from = Load32(buffer);
    if (from == 0)
        return kWrongArgument;
    const uint32_t lock = effect + 16;
    Call(ctx, base, __imp__RtlEnterCriticalSection, lock);
    // Each kind of effect has its own function for this. The mark tells the sound's thread that there is something new
    CallMethod(ctx, base, effect, kTakeOver, effect + 97, from);
    Store8(effect + 150, 1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, lock);
    return 0;
})

// Gives the number of the text with a name from the game's own list, for players without a name.
//   In:  r3 which: the name
// (name unconfirmed)
H3_REPLACE_INT(822FE5D8, player_name_get_message, {
    // The original writes a list of 101 numbers onto its stack first, but they simply count up
    constexpr uint32_t kNames = 101, kFirstMessage = 312;
    const uint32_t which = ctx.r3.u32;
    return which < kNames ? kFirstMessage + which : 0;
})

// Makes the file for a film: writes an empty head, makes a secret key by chance, and begins the first chunk.
//   In:  r3 writer: what writes the film
//        r4 path: the path of the file
//   Out: r3 = a leftover
H3_REPLACE_INT(822FEBF8, film_writer_open, {
    constexpr uint32_t kReadAndWrite = 3, kBufferSize = 4096, kKeySize = 16, kGiveUp = 4;
    // The writer {functions, +4 (byte) 1 when it is open, +8 how many chunks, +16 file, +288 stream {file, +4 buffer, +8 its size, +12 how
    // much of it is used}, +304 the buffer, +4400 key, +4416 the stream that is written to}
    const uint32_t writer = ctx.r3.u32, path = ctx.r4.u32, file = writer + 16, stream = writer + 288, buffer = writer + 304;
    GuestFrame frame(ctx, base, 48);
    const uint32_t error = frame.Address(0);
    Store32(error, 0);
    Call(ctx, base, file_reference_make, file, path, 0u);
    // Each step needs the one before
    uint32_t last = Call(ctx, base, file_create, file);
    if (True(last))
        last = Call(ctx, base, file_open, file, kReadAndWrite, error);
    if (True(last))
    {
        Store32(stream, file);
        Store32(stream + 4, buffer);
        Store32(stream + 8, kBufferSize);
        Store32(stream + 12, 0);
        last = Call(ctx, base, film_writer_write_head, writer, 1u);
    }
    if (True(last))
    {
        // The film gets a key by chance, and its first chunk begins
        Call(ctx, base, __imp__XeCryptRandom, writer + 4400, kKeySize);
        Store32(writer + 4416, stream);
        Store32(writer + 8, 0);
        last = Call(ctx, base, film_writer_note_chunk, writer);
    }
    if (!True(last))
        return CallMethod(ctx, base, writer, kGiveUp);
    Store8(writer + 4, 1);
    return last;
})

// Writes the head of a film: an empty one at the beginning, and at the end the real one with the list of its pieces and a signature. By that
// others can see that it comes from a real console.
//   In:  r3 writer: what writes the film
//        r4 isBegin: 1: the empty one
//   Out: r3 = 1 if it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(822FEEC0, film_writer_write_head, {
    // The head {"mdsc", +4 bits, +8 the signature, +264 how many pieces, +268 the list of the pieces, 24 bytes each}. It fills a part of
    // 4096 bytes of the file
    constexpr uint32_t kHeadSize = 268, kPartSize = 4096, kName = 0x6D647363;
    constexpr uint32_t kBits = 4, kSignature = 8, kPieceCount = 264, kPieceList = 268, kPieceListSize = 240, kSignatureSize = 256;
    constexpr uint32_t kIsComplete = 1, kIsSigned = 2;                              // the bits (meaning unconfirmed)
    constexpr uint32_t kLastPiece = 8, kFile = 16, kStream = 288, kSecret = 4400;   // in the writer
    constexpr uint32_t kHashSize = 20, kSecretSize = 16, kNumbers = kSignatureSize / 8;
    const uint32_t writer = ctx.r3.u32, isBegin = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4528);
    const uint32_t hash = frame.Address(0), work = frame.Address(32), head = frame.Address(304);
    if (True(isBegin))
    {
        const uint32_t stream = writer + kStream;
        Call(ctx, base, memory_fill, work, 0u, kHeadSize);
        return True(Call(ctx, base, file_writer_write, stream, work, kHeadSize))
            && True(Call(ctx, base, file_writer_write, stream, kFilmPieces, kPieceListSize));
    }
    // At the end: read the start of the file once more
    const uint32_t file = writer + kFile;
    Store8(head, 0);
    Call(ctx, base, memory_fill, head + 1, 0u, kPartSize - 1);
    const bool wasRead = True(Call(ctx, base, file_set_position, file, 0u, 0u))
        && True(Call(ctx, base, file_read_bytes, file, kPartSize, 0u, head));
    Store32(head + kBits, Load32(head + kBits) | kIsComplete | kIsSigned);
    Store32(head, kName);
    Store32(head + kPieceCount, Load32(writer + kLastPiece) + 1);

    // The signature: normally made from a check number of the file, but here that is only zeros. The secret with which the pieces are
    // packed is put into it. Then it is hidden with a public key, so that only the maker of the game can read it
    FillWords(hash, 0, kHashSize / 4);
    Call(ctx, base, __imp__XeCryptBnDwLePkcs1Format, hash, 0u, work, kSignatureSize);
    Call(ctx, base, memory_copy, work, writer + kSecret, kSecretSize);
    Call(ctx, base, __imp__XeCryptBnQw_SwapDwQwLeBe, work, work, kNumbers);
    const uint32_t isHidden = Call(ctx, base, __imp__XeCryptBnQwNeRsaPubCrypt, work, work, kFilmKey);
    Call(ctx, base, __imp__XeCryptBnQw_SwapDwQwLeBe, work, work, kNumbers);
    if (isHidden != 0)
        Call(ctx, base, memory_copy, head + kSignature, work, kSignatureSize);

    // The numbers of a film are written with their lowest byte first
    for (const uint32_t at : { kBits, 0u, kPieceCount })
        Store32(head + at, __builtin_bswap32(Load32(head + at)));
    for (uint32_t i = 0; i < kPieceListSize; i += 4)
        Store32(head + kPieceList + i, __builtin_bswap32(Load32(kFilmPieces + i)));

    const bool isGood = wasRead && True(Call(ctx, base, file_set_position, file, 0u, 0u))
        && True(Call(ctx, base, file_write, file, kPartSize, head));
    // Leave no trace of the signature in the memory
    SetToZero(head + kSignature, kSignatureSize);
    return isGood;
})

// Ends a piece (chunk) of a film: writes the rest of the packed data, hidden with the secret key, and notes how big the piece is.
//   In:  r3 writer: what writes the film {.., +8 which piece, .., +4400 what packs the data: {.., +16 the stream that is written to, .., +20
//        the packing, .., +80 and +96 for the hiding, .., +448 how many packed bytes wait, +452 to +460 how big the piece is}}
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(822FF2E8, film_writer_end_chunk, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kHiddenTogether = 16;  // so many bytes are hidden at a time
    const uint32_t packer = writer + 4400;
    const uint32_t piece = kFilmPieces + Load32(writer + 8) * 24;
    uint32_t isGood = Call(ctx, base, film_writer_write_packed, packer, 0u, 0u, 1u);
    if (const uint32_t rest = Load32(packer + 448); int32_t(rest) > 0)
    {
        const uint32_t size = (rest + kHiddenTogether - 1) & ~(kHiddenTogether - 1);
        Call(ctx, base, __imp__XeCryptAesCbc, packer + 96, kPackBufferSecret, size, kPackBufferSecret, packer + 80, 1u);
        isGood = Call(ctx, base, file_writer_write, Load32(packer + 16), kPackBufferSecret, size);
        Store32(packer + 460, Load32(packer + 460) + size);
    }
    Call(ctx, base, deflate_end, packer + 20);
    Store32(packer + 76, 0);
    // The list of the pieces stands in the head of the film
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(piece + 12 + i, Load32(packer + 452 + i));
    return True(isGood) ? 1 : 0;
})

// Turns around the bytes in the crash file's part about the console.
//   In:  r3 the data, or 0
//   Out: r3 = the data
H3_REPLACE_INT(822FF3D8, minidump_swap_system, {
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // This is Windows' MINIDUMP_SYSTEM_INFO: three numbers of 2 bytes about the processor, how many there are and what kind of system (single
    // bytes), then the system's version, build and kind and where its name is, 2 bytes for the parts of the system, and what the processor can do
    if (data == 0)
        return data;
    for (uint32_t at = 0; at < 6; at += 2)
        SwapShort(data + at);
    SwapWords(data + 8, data + 28);
    SwapShort(data + 28);
    SwapTwoWords(data + 32);
    SwapTwoWords(data + 40);
    return data;
})

// Turns around the bytes in the crash file's part about a thread.
//   In:  r3 the data, or 0
//   Out: r3 = the data
H3_REPLACE_INT(822FF4E8, minidump_swap_thread, {
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // This is Windows' MINIDUMP_THREAD: the thread's number, how often it was stopped, its class and importance, where its own data (8 bytes) and
    // its stack (8 bytes) begin, how big the stack is and where it is in the file, and the same two numbers for the registers
    if (data == 0)
        return data;
    SwapWords(data, data + 16);
    SwapTwoWords(data + 16);
    SwapTwoWords(data + 24);
    SwapWords(data + 32, data + 48);
    return data;
})

// Turns around the bytes in the crash file's part about what went wrong.
//   In:  r3 the data, or 0
//   Out: r3 = the data
H3_REPLACE_INT(822FF5E0, minidump_swap_exception, {
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // This is Windows' MINIDUMP_EXCEPTION_STREAM: the thread's number, the kind of problem and marks, the problem before this one (8 bytes), where
    // it happened (8 bytes), 15 facts (8 bytes each) with their number before them, and how big the registers are and where in the file
    constexpr uint32_t kFacts = 40, kRegisters = kFacts + 15 * 8;
    if (data == 0)
        return data;
    SwapWords(data, data + 16);
    SwapTwoWords(data + 16);
    SwapTwoWords(data + 24);
    SwapWord(data + 32);
    for (uint32_t at = kFacts; at < kRegisters; at += 8)
        SwapTwoWords(data + at);
    SwapWords(data + kRegisters, data + kRegisters + 8);
    return data;
})

// Turns around the bytes in the crash file's part about a program part (module).
//   In:  r3 the data, or 0
H3_REPLACE_INT(822FF720, minidump_swap_module, {
    // This is Windows' MINIDUMP_MODULE: the module's address (8 bytes), and then numbers of 4 bytes: size, checksum, time, name, what its
    // file says about versions, and where two more records are. A PC reads them the other way round
    constexpr uint32_t kFirstNumber = 8, kEnd = 92;
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (data == 0)
        return data;
    Store64(data, __builtin_bswap64(Load64(data)));
    for (uint32_t at = kFirstNumber; at < kEnd; at += 4)
        Store32(data + at, __builtin_bswap32(Load32(data + at)));
    return data;
})

// Turns around the bytes in the crash file's part about a piece of memory.
//   In:  r3 the data, or 0: {(8 bytes) where the memory began, how big it is, where it is in the file}
//   Out: r3 = the data
H3_REPLACE_INT(822FF870, minidump_swap_memory_place, {
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (data == 0)
        return data;
    SwapTwoWords(data);
    SwapWords(data + 8, data + 16);
    return data;
})

// Turns around the bytes in the crash file's part about a piece of memory, for very large files.
//   In:  r3 the data, or 0: {(8 bytes) where the memory began, (8 bytes) how big it is}
//   Out: r3 = the data
H3_REPLACE_INT(822FF8D8, minidump_swap_memory_place_64, {
    const uint32_t data = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (data == 0)
        return data;
    SwapTwoWords(data);
    SwapTwoWords(data + 8);
    return data;
})

// Fills in the beginning of a crash file (Windows' MINIDUMP_HEADER): the signature "MDMP", the version, how many parts there are, where their
// list begins, and the time.
//   In:  r4 head: gets it, or 0
//        r5 parts: how many parts there are
//   Out: r3 = nothing of use
H3_REPLACE_INT(822FF968, minidump_fill_head, {
    const uint32_t argument1 = ctx.r3.u32, head = ctx.r4.u32, parts = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // (there is nothing to fill in)
    if (head == 0)
        return argument1;
    const uint32_t time = Call(ctx, base, time_get_seconds, frame.Address(0));
    // The time in seconds since 1970, of which only the lower half fits in
    const uint64_t timeNow = Load64(frame.Address(0));
    Store32(head + 8, parts);
    Store32(head + 12, 32);
    // The letters "MDMP" and the version, already in the order of a PC. The list of the parts comes right after these 32 bytes
    Store32(head, 0x504D444D);
    Store32(head + 20, uint32_t(timeNow));
    Store32(head + 4, 0x600EA793);
    Store32(head + 16, 0);
    Store64(head + 24, 0);
    return time;
})
