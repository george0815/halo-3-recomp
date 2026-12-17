// Game state connect thunks and TLS slot setters (docs/ROADMAP.md 6.2,
// engine core: game state). Every game state array / global block has a
// pair of 4-6 instruction functions the game state code calls when it maps
// the state in: a connect thunk
//
//     lwz r10,0(r13); li r11,slot; mr r4,r3; add r3,r11,r10; b data_array_connect
//
// (a few build the slot as li + addi) that stores a data array into its
// TLS slot through data_array_connect (sub_821EC830, which also fixes the
// array's elements / active bits pointers), and a setter
//
//     lwz r11,0(r13); li r10,slot; stwx r3,r10,r11; blr
//
// that stores a plain pointer into its TLS slot. Each line below is one
// of them, with its slot (TLS = the word at r13 + 0). Only the ones with
// recorded calls are here (scratch b18/thunks.py lists the rest: 26
// connect thunks and 25 setters no recorded film reaches). Names are the
// slots ("name unconfirmed": what lives in most slots isn't known; 188 is
// the game time globals, 168 the objects array, 700 the random seed).

#include "cseries/data_array.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // TLS + slot, as the thunks compute it (32-bit add).
    uint32_t TlsSlotAddress(const PPCContext& ctx, uint32_t slot)
    {
        return h3::native::objects::Load32(ctx.r13.u32) + slot;
    }

    // A connect thunk: data_array_connect(TLS + slot, r3); returns r3 =
    // the slot's address (data_array_connect leaves r3 alone).
    std::optional<uint32_t> ConnectThunk(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t slot)
    {
        uint32_t address = TlsSlotAddress(ctx, slot);
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, 4);
        h3::native::cseries::DataArrayConnect(stores, address, ctx.r3.u32);
        return address;
    }

    // A setter: TLS + slot = r3; r3 unchanged.
    std::optional<uint32_t> SetterThunk(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t slot)
    {
        uint32_t address = TlsSlotAddress(ctx, slot);
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, 4);
        stores.Store32(address, ctx.r3.u32);
        return ctx.r3.u32;
    }
}

// ---------------------------------------------------------------------------
// Connect thunks (53): r3 array -> data_array_connect(TLS + slot, array).
H3_REPLACE_STORES(821D7550, game_state_connect_tls_96, { return ConnectThunk(ctx, stores, run, 96); })
H3_REPLACE_STORES(82229AF0, game_state_connect_tls_332, { return ConnectThunk(ctx, stores, run, 332); })
H3_REPLACE_STORES(8222E638, game_state_connect_tls_436, { return ConnectThunk(ctx, stores, run, 436); })
H3_REPLACE_STORES(82230138, game_state_connect_tls_588, { return ConnectThunk(ctx, stores, run, 588); })
H3_REPLACE_STORES(82232CA0, game_state_connect_tls_136, { return ConnectThunk(ctx, stores, run, 136); })
H3_REPLACE_STORES(82232CB8, game_state_connect_tls_200, { return ConnectThunk(ctx, stores, run, 200); })
H3_REPLACE_STORES(82232CD0, game_state_connect_tls_236, { return ConnectThunk(ctx, stores, run, 236); })
H3_REPLACE_STORES(82232CE8, game_state_connect_tls_440, { return ConnectThunk(ctx, stores, run, 440); })
H3_REPLACE_STORES(8223D578, game_state_connect_tls_476, { return ConnectThunk(ctx, stores, run, 476); })
H3_REPLACE_STORES(82241C10, game_state_connect_tls_580, { return ConnectThunk(ctx, stores, run, 580); })
H3_REPLACE_STORES(82263C48, game_state_connect_tls_460, { return ConnectThunk(ctx, stores, run, 460); })
H3_REPLACE_STORES(82263C60, game_state_connect_tls_620, { return ConnectThunk(ctx, stores, run, 620); })
H3_REPLACE_STORES(822B3798, game_state_connect_tls_520, { return ConnectThunk(ctx, stores, run, 520); })
H3_REPLACE_STORES(822B3E18, game_state_connect_tls_340, { return ConnectThunk(ctx, stores, run, 340); })
H3_REPLACE_STORES(822B4530, game_state_connect_tls_392, { return ConnectThunk(ctx, stores, run, 392); })
H3_REPLACE_STORES(822B4D10, game_state_connect_tls_496, { return ConnectThunk(ctx, stores, run, 496); })
H3_REPLACE_STORES(822B52F0, game_state_connect_tls_528, { return ConnectThunk(ctx, stores, run, 528); })
H3_REPLACE_STORES(822B5E50, game_state_connect_tls_596, { return ConnectThunk(ctx, stores, run, 596); })
H3_REPLACE_STORES(822B64A8, game_state_connect_tls_396, { return ConnectThunk(ctx, stores, run, 396); })
H3_REPLACE_STORES(822B6580, game_state_connect_tls_400, { return ConnectThunk(ctx, stores, run, 400); })
H3_REPLACE_STORES(822B6620, game_state_connect_tls_500, { return ConnectThunk(ctx, stores, run, 500); })
H3_REPLACE_STORES(822B66E8, game_state_connect_tls_532, { return ConnectThunk(ctx, stores, run, 532); })
H3_REPLACE_STORES(822B6AB8, game_state_connect_tls_404, { return ConnectThunk(ctx, stores, run, 404); })
H3_REPLACE_STORES(822B6FF8, game_state_connect_tls_504, { return ConnectThunk(ctx, stores, run, 504); })
H3_REPLACE_STORES(822B7278, game_state_connect_tls_536, { return ConnectThunk(ctx, stores, run, 536); })
H3_REPLACE_STORES(823004C0, game_state_connect_tls_428, { return ConnectThunk(ctx, stores, run, 428); })
H3_REPLACE_STORES(82317498, game_state_connect_tls_168, { return ConnectThunk(ctx, stores, run, 168); })
H3_REPLACE_STORES(82317660, game_state_connect_tls_12, { return ConnectThunk(ctx, stores, run, 12); })
H3_REPLACE_STORES(82317678, game_state_connect_tls_16, { return ConnectThunk(ctx, stores, run, 16); })
H3_REPLACE_STORES(823176A8, game_state_connect_tls_24, { return ConnectThunk(ctx, stores, run, 24); })
H3_REPLACE_STORES(823176C0, game_state_connect_tls_28, { return ConnectThunk(ctx, stores, run, 28); })
H3_REPLACE_STORES(82333328, game_state_connect_tls_36, { return ConnectThunk(ctx, stores, run, 36); })
H3_REPLACE_STORES(82333340, game_state_connect_tls_40, { return ConnectThunk(ctx, stores, run, 40); })
H3_REPLACE_STORES(82333358, game_state_connect_tls_232, { return ConnectThunk(ctx, stores, run, 232); })
H3_REPLACE_STORES(82335648, game_state_connect_tls_352, { return ConnectThunk(ctx, stores, run, 352); })
H3_REPLACE_STORES(82358398, game_state_connect_tls_296, { return ConnectThunk(ctx, stores, run, 296); })
H3_REPLACE_STORES(823674A8, game_state_connect_tls_508, { return ConnectThunk(ctx, stores, run, 508); })
H3_REPLACE_STORES(823680F0, game_state_connect_tls_320, { return ConnectThunk(ctx, stores, run, 320); })
H3_REPLACE_STORES(8236A178, game_state_connect_tls_380, { return ConnectThunk(ctx, stores, run, 380); })
H3_REPLACE_STORES(8236BEB8, game_state_connect_tls_512, { return ConnectThunk(ctx, stores, run, 512); })
H3_REPLACE_STORES(8244EB80, game_state_connect_tls_272, { return ConnectThunk(ctx, stores, run, 272); })
H3_REPLACE_STORES(8245F250, game_state_connect_tls_420, { return ConnectThunk(ctx, stores, run, 420); })
H3_REPLACE_STORES(8245F2C8, game_state_connect_tls_464, { return ConnectThunk(ctx, stores, run, 464); })
H3_REPLACE_STORES(82460FE0, game_state_connect_tls_516, { return ConnectThunk(ctx, stores, run, 516); })
H3_REPLACE_STORES(82461058, game_state_connect_tls_544, { return ConnectThunk(ctx, stores, run, 544); })
H3_REPLACE_STORES(82463810, game_state_connect_tls_484, { return ConnectThunk(ctx, stores, run, 484); })
H3_REPLACE_STORES(82463828, game_state_connect_tls_564, { return ConnectThunk(ctx, stores, run, 564); })
H3_REPLACE_STORES(824645D0, game_state_connect_tls_488, { return ConnectThunk(ctx, stores, run, 488); })
H3_REPLACE_STORES(824645E8, game_state_connect_tls_568, { return ConnectThunk(ctx, stores, run, 568); })
H3_REPLACE_STORES(824712D0, game_state_connect_tls_680, { return ConnectThunk(ctx, stores, run, 680); })
H3_REPLACE_STORES(824712E8, game_state_connect_tls_684, { return ConnectThunk(ctx, stores, run, 684); })
H3_REPLACE_STORES(82471300, game_state_connect_tls_688, { return ConnectThunk(ctx, stores, run, 688); })
H3_REPLACE_STORES(82471318, game_state_connect_tls_692, { return ConnectThunk(ctx, stores, run, 692); })

// ---------------------------------------------------------------------------
// TLS slot setters (59): TLS + slot = r3.
H3_REPLACE_STORES(821A81A8, game_state_set_tls_312, { return SetterThunk(ctx, stores, run, 312); })
H3_REPLACE_STORES(821A8378, game_state_set_tls_208, { return SetterThunk(ctx, stores, run, 208); })
H3_REPLACE_STORES(821A8388, game_state_set_tls_472, { return SetterThunk(ctx, stores, run, 472); })
H3_REPLACE_STORES(821B65B0, game_state_set_tls_372, { return SetterThunk(ctx, stores, run, 372); })
H3_REPLACE_STORES(821B7088, game_state_set_tls_128, { return SetterThunk(ctx, stores, run, 128); })
H3_REPLACE_STORES(821BE878, game_state_set_tls_696, { return SetterThunk(ctx, stores, run, 696); })
H3_REPLACE_STORES(821D6EC8, game_state_set_tls_188, { return SetterThunk(ctx, stores, run, 188); })
H3_REPLACE_STORES(821D7568, game_state_set_tls_124, { return SetterThunk(ctx, stores, run, 124); })
H3_REPLACE_STORES(821F71C8, game_state_set_tls_216, { return SetterThunk(ctx, stores, run, 216); })
H3_REPLACE_STORES(82200D68, game_state_set_tls_268, { return SetterThunk(ctx, stores, run, 268); })
H3_REPLACE_STORES(82200D78, game_state_set_tls_604, { return SetterThunk(ctx, stores, run, 604); })
H3_REPLACE_STORES(82202A30, game_state_set_tls_716, { return SetterThunk(ctx, stores, run, 716); })
H3_REPLACE_STORES(82202A40, game_state_set_tls_636, { return SetterThunk(ctx, stores, run, 636); })
H3_REPLACE_STORES(82205E70, game_state_set_tls_376, { return SetterThunk(ctx, stores, run, 376); })
H3_REPLACE_STORES(82205E80, game_state_set_tls_100, { return SetterThunk(ctx, stores, run, 100); })
H3_REPLACE_STORES(8220ED00, game_state_set_tls_608, { return SetterThunk(ctx, stores, run, 608); })
H3_REPLACE_STORES(82211D50, game_state_set_tls_120, { return SetterThunk(ctx, stores, run, 120); })
H3_REPLACE_STORES(82211D60, game_state_set_tls_328, { return SetterThunk(ctx, stores, run, 328); })
H3_REPLACE_STORES(82217640, game_state_set_tls_196, { return SetterThunk(ctx, stores, run, 196); })
H3_REPLACE_STORES(82223158, game_state_set_tls_276, { return SetterThunk(ctx, stores, run, 276); })
H3_REPLACE_STORES(82223D50, game_state_set_tls_212, { return SetterThunk(ctx, stores, run, 212); })
H3_REPLACE_STORES(822261A8, game_state_set_tls_228, { return SetterThunk(ctx, stores, run, 228); })
H3_REPLACE_STORES(82226898, game_state_set_tls_644, { return SetterThunk(ctx, stores, run, 644); })
H3_REPLACE_STORES(82229AE0, game_state_set_tls_172, { return SetterThunk(ctx, stores, run, 172); })
H3_REPLACE_STORES(8222D2F8, game_state_set_tls_424, { return SetterThunk(ctx, stores, run, 424); })
H3_REPLACE_STORES(8222E628, game_state_set_tls_628, { return SetterThunk(ctx, stores, run, 628); })
H3_REPLACE_STORES(82232D00, game_state_set_tls_592, { return SetterThunk(ctx, stores, run, 592); })
H3_REPLACE_STORES(82232D20, game_state_set_tls_612, { return SetterThunk(ctx, stores, run, 612); })
H3_REPLACE_STORES(8223E3D0, game_state_set_tls_204, { return SetterThunk(ctx, stores, run, 204); })
H3_REPLACE_STORES(8223F330, game_state_set_tls_184, { return SetterThunk(ctx, stores, run, 184); })
H3_REPLACE_STORES(8223F340, game_state_set_tls_156, { return SetterThunk(ctx, stores, run, 156); })
H3_REPLACE_STORES(8223F350, game_state_set_tls_704, { return SetterThunk(ctx, stores, run, 704); })
H3_REPLACE_STORES(82290ED0, game_state_set_tls_140, { return SetterThunk(ctx, stores, run, 140); })
H3_REPLACE_STORES(82317478, game_state_set_tls_632, { return SetterThunk(ctx, stores, run, 632); })
H3_REPLACE_STORES(82317488, game_state_set_tls_176, { return SetterThunk(ctx, stores, run, 176); })
H3_REPLACE_STORES(823174B0, game_state_set_tls_560, { return SetterThunk(ctx, stores, run, 560); })
H3_REPLACE_STORES(823174C0, game_state_set_tls_712, { return SetterThunk(ctx, stores, run, 712); })
H3_REPLACE_STORES(82317648, game_state_set_tls_20, { return SetterThunk(ctx, stores, run, 20); })
H3_REPLACE_STORES(82317690, game_state_set_tls_32, { return SetterThunk(ctx, stores, run, 32); })
H3_REPLACE_STORES(8232EBB0, game_state_set_tls_264, { return SetterThunk(ctx, stores, run, 264); })
H3_REPLACE_STORES(8232FE48, game_state_set_tls_300, { return SetterThunk(ctx, stores, run, 300); })
H3_REPLACE_STORES(82333310, game_state_set_tls_44, { return SetterThunk(ctx, stores, run, 44); })
H3_REPLACE_STORES(82333370, game_state_set_tls_736, { return SetterThunk(ctx, stores, run, 736); })
H3_REPLACE_STORES(82333380, game_state_set_tls_452, { return SetterThunk(ctx, stores, run, 452); })
H3_REPLACE_STORES(824470B0, game_state_set_tls_284, { return SetterThunk(ctx, stores, run, 284); })
H3_REPLACE_STORES(824470C0, game_state_set_tls_540, { return SetterThunk(ctx, stores, run, 540); })
H3_REPLACE_STORES(8244A490, game_state_set_tls_356, { return SetterThunk(ctx, stores, run, 356); })
H3_REPLACE_STORES(8244A9D8, game_state_set_tls_480, { return SetterThunk(ctx, stores, run, 480); })
H3_REPLACE_STORES(8244D1F0, game_state_set_tls_164, { return SetterThunk(ctx, stores, run, 164); })
H3_REPLACE_STORES(8244D620, game_state_set_tls_224, { return SetterThunk(ctx, stores, run, 224); })
H3_REPLACE_STORES(8244DE80, game_state_set_tls_660, { return SetterThunk(ctx, stores, run, 660); })
H3_REPLACE_STORES(82467070, game_state_set_tls_468, { return SetterThunk(ctx, stores, run, 468); })
H3_REPLACE_STORES(82468EF0, game_state_set_tls_740, { return SetterThunk(ctx, stores, run, 740); })
H3_REPLACE_STORES(82471330, game_state_set_tls_220, { return SetterThunk(ctx, stores, run, 220); })
H3_REPLACE_STORES(82471340, game_state_set_tls_348, { return SetterThunk(ctx, stores, run, 348); })
H3_REPLACE_STORES(824731D8, game_state_set_tls_728, { return SetterThunk(ctx, stores, run, 728); })
H3_REPLACE_STORES(824731E8, game_state_set_tls_724, { return SetterThunk(ctx, stores, run, 724); })
H3_REPLACE_STORES(82487820, game_state_set_tls_248, { return SetterThunk(ctx, stores, run, 248); })
H3_REPLACE_STORES(824F71C8, game_state_set_tls_112, { return SetterThunk(ctx, stores, run, 112); })

// Batch 49: setters that the rich recordings reach.
H3_REPLACE_STORES(821BA860, game_state_set_tls_624, { return SetterThunk(ctx, stores, run, 624); })
H3_REPLACE_STORES(821F6B90, game_state_set_tls_700, { return SetterThunk(ctx, stores, run, 700); })
H3_REPLACE_STORES(821FAE40, game_state_set_tls_552, { return SetterThunk(ctx, stores, run, 552); })
H3_REPLACE_STORES(821FBEC8, game_state_set_tls_256, { return SetterThunk(ctx, stores, run, 256); })
H3_REPLACE_STORES(821FBED8, game_state_set_tls_448, { return SetterThunk(ctx, stores, run, 448); })
H3_REPLACE_STORES(82217060, game_state_set_tls_412, { return SetterThunk(ctx, stores, run, 412); })
H3_REPLACE_STORES(822263D8, game_state_set_tls_556, { return SetterThunk(ctx, stores, run, 556); })
H3_REPLACE_STORES(82232D10, game_state_set_tls_304, { return SetterThunk(ctx, stores, run, 304); })
H3_REPLACE_STORES(8223DC08, game_state_set_tls_720, { return SetterThunk(ctx, stores, run, 720); })
H3_REPLACE_STORES(8223E278, game_state_set_tls_616, { return SetterThunk(ctx, stores, run, 616); })
H3_REPLACE_STORES(82242A40, game_state_set_tls_364, { return SetterThunk(ctx, stores, run, 364); })
H3_REPLACE_STORES(822432F0, game_state_set_tls_280, { return SetterThunk(ctx, stores, run, 280); })
H3_REPLACE_STORES(82247FE0, game_state_set_tls_316, { return SetterThunk(ctx, stores, run, 316); })
H3_REPLACE_STORES(8224BA40, game_state_set_tls_336, { return SetterThunk(ctx, stores, run, 336); })
H3_REPLACE_STORES(823306D0, game_state_set_tls_432, { return SetterThunk(ctx, stores, run, 432); })
H3_REPLACE_STORES(82330BC8, game_state_set_tls_656, { return SetterThunk(ctx, stores, run, 656); })
H3_REPLACE_STORES(823362C8, game_state_set_tls_344, { return SetterThunk(ctx, stores, run, 344); })
H3_REPLACE_STORES(82112D48, game_state_set_tls_288, { return SetterThunk(ctx, stores, run, 288); })
H3_REPLACE_STORES(824FAC20, game_state_set_tls_388, { return SetterThunk(ctx, stores, run, 388); })
H3_REPLACE_STORES(824FD610, game_state_set_tls_524, { return SetterThunk(ctx, stores, run, 524); })
H3_REPLACE_STORES(8250D018, game_state_set_tls_732, { return SetterThunk(ctx, stores, run, 732); })
H3_REPLACE_STORES(8251E388, game_state_set_tls_600, { return SetterThunk(ctx, stores, run, 600); })
H3_REPLACE_STORES(82524598, game_state_set_tls_444, { return SetterThunk(ctx, stores, run, 444); })
H3_REPLACE_STORES(825245A8, game_state_set_tls_640, { return SetterThunk(ctx, stores, run, 640); })
