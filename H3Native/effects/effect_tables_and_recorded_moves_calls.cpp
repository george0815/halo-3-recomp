// Functions for the tables of the effects (particles, trails, beams), for shapes that are hit, and for characters that move as recorded.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(8219E8C8, vector3d_normalize_in_place);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821E8CE0, stored_file_head_make_for_game);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82228C40, stored_file_make_begin);
H3_GAME_FUNCTION(822B8E68, cinematic_light_delete);
H3_GAME_FUNCTION(822B8EE0, object_light_find_or_add);
H3_GAME_FUNCTION(822B9858, recorded_angles_add);
H3_GAME_FUNCTION(822B98B0, recorded_angles_to_vector);
H3_GAME_FUNCTION(823010C0, recorded_move_unpack);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(823AD410, file_write_content_block);
H3_GAME_FUNCTION(8245F4D8, particle_gpu_stores_make);
H3_GAME_FUNCTION(8245F5B8, particle_shaders_find);
H3_GAME_FUNCTION(82461210, contrail_gpu_stores_make);
H3_GAME_FUNCTION(824614B0, trail_shaders_find);
H3_GAME_FUNCTION(82463AF0, light_volume_shaders_find);
H3_GAME_FUNCTION(82464AE0, beam_shaders_find);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kNumberMinus0_5 = 0x820254E4;  // -0.5
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kUpX = 0x8203AAE4;  // the direction "up": 0, 0, 1
    constexpr uint32_t kUpY = 0x8203AAE8;  // numbers at a fixed place
    constexpr uint32_t kUpZ = 0x8203AAEC;  // 1
    constexpr uint32_t kTextHalo3SavedScreenshot = 0x820416A4;  // the text "halo 3 saved screenshot"
    constexpr uint32_t kTextParticles = 0x820416D0;  // the text "particles"
    constexpr uint32_t kTextParticleSystem = 0x820416E4;  // the text "particle_system"
    constexpr uint32_t kTextContrailSystem = 0x82041770;  // the text "contrail_system"
    constexpr uint32_t kTextContrail = 0x82041780;  // the text "contrail"
    constexpr uint32_t kTextContrailProfile = 0x8204178C;  // the text "contrail_profile"
    constexpr uint32_t kTextParticleLocation = 0x820417C0;  // the text "particle_location"
    constexpr uint32_t kTextParticleEmitter = 0x82042918;  // the text "particle_emitter"
    constexpr uint32_t kToRadians = 0x820587DC;  // 0.0031415927: pi / 1000
    constexpr uint32_t kEventActions = 0x8273FEB0;  // what to do for each kind of recorded event
    constexpr uint32_t kCurveSteps = 0x82743A48;  // the first numbers of the 90 points of a curve
    constexpr uint32_t kParticlesOwner = 0x8279D308;  // who asks for the memory of a table; the table's functions belong to it
    constexpr uint32_t kParticleSystemsOwner = 0x8279D324;  // numbers at a fixed place
    constexpr uint32_t kContrailSystemsOwner = 0x8279D334;  // numbers at a fixed place
    constexpr uint32_t kContrailsOwner = 0x8279D340;  // numbers at a fixed place
    constexpr uint32_t kContrailsSecondOwner = 0x8279D34C;  // numbers at a fixed place
    constexpr uint32_t kContrailProfilesOwner = 0x8279D358;  // numbers at a fixed place
    constexpr uint32_t kParticleLocationsOwner = 0x8279D370;  // numbers at a fixed place
    constexpr uint32_t kParticleEmittersOwner = 0x8279D80C;  // numbers at a fixed place
    constexpr uint32_t kParticleShaderInputs = 0x827BE7FC;  // where the shaders for particles expect their numbers
    constexpr uint32_t kParticleUpdateInputs = 0x827BE888;  // numbers at a fixed place
    constexpr uint32_t kParticleUpdateConstants = 0x827BE8A8;  // numbers at a fixed place
    constexpr uint32_t kParticleSpawnInputs = 0x827BE900;  // numbers at a fixed place
    constexpr uint32_t kTrailShaderInputs = 0x827BE9E4;  // where the shaders for trails expect their numbers
    constexpr uint32_t kTrailUpdateInputs = 0x827BEA64;  // numbers at a fixed place
    constexpr uint32_t kParticleRows = 0x8313D920;  // the store for particles on the graphics chip; +1064 how many are in it
    constexpr uint32_t kContrailRows = 0x8313E320;  // the store for trails on the graphics chip; +840 how many are in it
}

// Takes the memory for the table of the particles. It comes from the block that holds the state of the game, so that a saved game
// includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B3D58, particles_take_memory, {
    constexpr uint32_t kGameStateConnectTls520 = 0x822B3798;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticles, kGameStateConnectTls520);
})

// Forgets the table of the particles and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B3DF8, particles_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kParticles + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the groups of particles that belong together ("particle systems"). It comes from the block that
// holds the state of the game, so that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B41F0, particle_systems_take_memory, {
    constexpr uint32_t kGameStateConnectParticleSystem = 0x822B3E18;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticleSystems, kGameStateConnectParticleSystem);
})

// Forgets the table of the groups of particles that belong together ("particle systems") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B4290, particle_systems_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kParticleSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the groups of trails ("contrail systems"). It comes from the block that holds the state of the game,
// so that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B60D0, contrail_systems_take_memory, {
    constexpr uint32_t kGameStateConnectContrailSystem = 0x822B4530;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrailSystems, kGameStateConnectContrailSystem);
})

// Forgets the table of the groups of trails ("contrail systems") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B6170, contrail_systems_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kContrailSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the trails that things leave behind ("contrails"). It comes from the block that holds the state of
// the game, so that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B6190, contrails_take_memory, {
    constexpr uint32_t kGameStateConnectTls496 = 0x822B4D10;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrails, kGameStateConnectTls496);
})

// Forgets the table of the trails that things leave behind ("contrails") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B6230, contrails_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kContrails + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the trails ("contrails"), second table. It comes from the block that holds the state of the game, so
// that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B6250, contrails_second_take_memory, {
    constexpr uint32_t kGameStateConnectTls528 = 0x822B52F0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrailsSecond, kGameStateConnectTls528);
})

// Forgets the table of the trails ("contrails"), second table and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B62F0, contrails_second_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kContrailsSecond + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the cross sections of the trails. It comes from the block that holds the state of the game, so that
// a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B6310, contrail_profiles_take_memory, {
    constexpr uint32_t kGameStateConnectTls596 = 0x822B5E50;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrailProfiles, kGameStateConnectTls596);
})

// Forgets the table of the cross sections of the trails and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B63B0, contrail_profiles_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kContrailProfiles + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the places where particles come from. It comes from the block that holds the state of the game, so
// that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B64C0, particle_locations_take_memory, {
    constexpr uint32_t kGameStateConnectTls396 = 0x822B64A8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticleLocations, kGameStateConnectTls396);
})

// Forgets the table of the places where particles come from and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B6560, particle_locations_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kParticleLocations + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the groups of beams of light ("light volume systems"). It comes from the block that holds the state
// of the game, so that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B6878, light_volume_systems_take_memory, {
    constexpr uint32_t kGameStateConnectLightVolumeSystem = 0x822B6580;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kLightVolumeSystems, kGameStateConnectLightVolumeSystem);
})

// Forgets the table of the groups of beams of light ("light volume systems") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B6918, light_volume_systems_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kLightVolumeSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the beams of light ("light volumes"). It comes from the block that holds the state of the game, so
// that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B6938, light_volumes_take_memory, {
    constexpr uint32_t kGameStateConnectTls500 = 0x822B6620;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kLightVolumes, kGameStateConnectTls500);
})

// Forgets the table of the beams of light ("light volumes") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B69D8, light_volumes_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kLightVolumes + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the beams of light, second table. It comes from the block that holds the state of the game, so that
// a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B69F8, light_volumes_second_take_memory, {
    constexpr uint32_t kGameStateConnectTls532 = 0x822B66E8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kLightVolumesSecond, kGameStateConnectTls532);
})

// Forgets the table of the beams of light, second table and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B6A98, light_volumes_second_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kLightVolumesSecond + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the groups of rays ("beam systems"). It comes from the block that holds the state of the game, so
// that a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B78E8, beam_systems_take_memory, {
    constexpr uint32_t kGameStateConnectBeamSystem = 0x822B6AB8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kBeamSystems, kGameStateConnectBeamSystem);
})

// Forgets the table of the groups of rays ("beam systems") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B7988, beam_systems_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kBeamSystems + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the rays ("beams"). It comes from the block that holds the state of the game, so that a saved game
// includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B79A8, beams_take_memory, {
    constexpr uint32_t kGameStateConnectTls504 = 0x822B6FF8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kBeams, kGameStateConnectTls504);
})

// Forgets the table of the rays ("beams") and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B7A48, beams_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kBeams + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Takes the memory for the table of the rays ("beams"), second table. It comes from the block that holds the state of the game, so that
// a saved game includes the table.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822B7A68, beams_second_take_memory, {
    constexpr uint32_t kGameStateConnectTls536 = 0x822B7278;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kBeamsSecond, kGameStateConnectTls536);
})

// Forgets the table of the rays ("beams"), second table and gives its memory back.
//   In:  r3 store: the object that looks after the table's memory: +4 the number of the piece of memory
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B7B08, beams_second_give_back_memory, {
    const uint32_t store = ctx.r3.u32;
    Store32(tls::kBeamsSecond + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(store + 4));
})

// Packs a direction into 19 bits, to send it over the network. The longest of the three numbers only needs its place and sign (3 bits);
// the two others are divided by it and take 8 bits each.
//   In:  r3 vector: the direction (three numbers)
//   Out: r3 = the packed direction
H3_REPLACE_INT(822AFB18, vector3d_pack_19_bits, {
    constexpr uint32_t kX = 0, kY = 1, kZ = 2, kIsNegative = 3, kBits = 8;
    const uint32_t vector = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const auto Number = [&](uint32_t axis) { return Real(vector + axis * 4); };
    const auto Size = [&](uint32_t axis) { return std::fabs(Number(axis)); };
    // Which of the three is the longest?
    const uint32_t longest = Size(kX) > Size(kY) ? (Size(kX) > Size(kZ) ? kX : kZ) : Size(kY) > Size(kZ) ? kY : kZ;
    const uint32_t side = longest + (Number(longest) > Real(kZero) ? 0 : kIsNegative);
    // The two others, divided by it, are between -1 and 1. The last one comes first
    const double one = Real(kOne), scale = Single(one / Size(longest));
    const auto Pack = [&](uint32_t axis) {
        ctx.f1.f64 = Single(scale * Number(axis));
        ctx.f2.f64 = Real(kMinusOne);
        ctx.f3.f64 = one;
        return Call(ctx, base, real_quantize, 0u, 0u, 0u, kBits, 1u, 0u);
    };
    const uint32_t last = Pack(longest == kZ ? kY : kZ);
    const uint32_t before = Pack(longest == kX ? kY : kX);
    return (last << kBits | before) << 3 | side;
})

// Unpacks a direction that vector3d_pack_19_bits has packed. Think of a cube around the place: the direction goes through one of its six
// sides. So one of x, y and z is 1 or -1, and the two others say where on that side.
//   In:  r3 packed: the packed direction: 3 bits for the side (0 to 2: x, y or z is 1; 3 to 5: it is -1), then two times 8 bits, each a
//          number from -1 to 1
//        r4 to: where the direction goes
//   Out: r3 = the same place
H3_REPLACE_INT(822AFC18, vector3d_unpack_19_bits, {
    const uint32_t packed = ctx.r3.u32, to = ctx.r4.u32, side = packed & 7;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double one = Real(kOne), minusOne = Real(kMinusOne);
    const auto Unpack = [&](uint32_t bits) {
        ctx.f1.f64 = minusOne;
        ctx.f2.f64 = one;
        Call(ctx, base, real_dequantize, bits, 0u, 0u, 8u, 1u);
        return ctx.f1.f64;
    };
    // The two numbers that say where on the side
    const double first = Unpack(packed >> 3 & 0xFF);
    const double second = Unpack(packed >> 11 & 0xFF);
    if (side > 5)
    {
        // There is no such side: straight up
        Store32(to, Load32(kUpX));
        Store32(to + 4, Load32(kUpY));
        Store32(to + 8, Load32(kUpZ));
    }
    else
    {
        const uint32_t axis = side % 3;
        StoreFloat(to + (axis == 0 ? 4 : 0), first);
        StoreFloat(to + (axis == 2 ? 4 : 8), second);
        StoreFloat(to + axis * 4, side < 3 ? one : minusOne);
    }
    // Gives the direction the length one again
    Call(ctx, base, vector3d_normalize, to);
    return to;
})

// Says whether two directions are still the same after they were packed for the network.
//   In:  r3 one: the first direction
//        r4 two: the second one
//   Out: r3 = 1 if they are the same
H3_REPLACE_INT(822AFD40, vector3d_equal_when_packed, {
    const uint32_t one = ctx.r3.u32, two = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double first[] = {Real(one), Real(one + 4), Real(one + 8)}, second[] = {Real(two), Real(two + 4), Real(two + 8)};
    // Both are divided by their longest number, so that all are from -1 to 1
    const double plusOne = Real(kOne), minusOne = Real(kMinusOne);
    const auto ScaleOf = [&](const double(&direction)[3]) {
        double longest = 0;
        for (uint32_t i = 0; i < 3; ++i)
            if (const double length = std::fabs(direction[i]); i == 0 || !(longest > length))
                longest = length;
        return Single(plusOne / longest);
    };
    const double firstScale = ScaleOf(first), secondScale = ScaleOf(second);
    // Then compare the numbers one by one, with 8 bits each, as they are packed for the network
    for (uint32_t i = 0; i < 3; ++i)
    {
        ctx.f1.f64 = Single(firstScale * first[i]);
        ctx.f2.f64 = Single(secondScale * second[i]);
        ctx.f3.f64 = minusOne;
        ctx.f4.f64 = plusOne;
        if (!True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, 8u, 1u, 0u)))
            return 0;
    }
    return 1;
})

// Fills in the first and the last part of the file of a saved screenshot. The picture itself comes in between.
//   In:  r3 file: the memory for the file
//        r4 pictureSize: the size of the picture in bytes
//        r5 third: handed on to the function that describes the picture
//        r7 name
//        r8 description
//        r9 seventh
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822AFE68, screenshot_file_header_make, {
    const h3::native::Whole seventh{ctx.r9.u64};
    const uint32_t file = ctx.r3.u32, pictureSize = ctx.r4.u32, third = ctx.r5.u32, name = ctx.r7.u32, description = ctx.r8.u32;
    GuestFrame frame(ctx, base, 432);
    // {+0 the last part (17 bytes), +32 the first part (328 bytes)}
    Call(ctx, base, stored_file_make_begin, frame.Address(32));
    Store32(frame.Address(356), pictureSize);
    // The last part is called "_eof", and the part with the picture "scnd"
    Store32(frame.Address(0), 0x5F656F66);
    Store32(frame.Address(344), 0x73636E64);
    Store8(frame.Address(16), 0);
    Store32(frame.Address(4), 17);
    Store16(frame.Address(352), 1);
    Store16(frame.Address(354), 1);
    Store16(frame.Address(8), 1);
    Store16(frame.Address(10), 1);
    Store32(frame.Address(348), pictureSize + 16);
    // Its name, and a description of the level that is being played
    Call(ctx, base, csstrncpy, frame.Address(46), kTextHalo3SavedScreenshot, 32u);
    Store8(frame.Address(77), 0);
    const uint32_t endAt = pictureSize + 328;
    Store32(frame.Address(12), endAt);
    Call(ctx, base, file_write_content_block, frame.Address(80));
    Call(ctx, base, stored_file_head_make_for_game, frame.Address(96), third, 13u, name, description, seventh);
    // Copy both to their places
    Call(ctx, base, memory_copy, file, frame.Address(32), 328u);
    return Call(ctx, base, memory_copy, endAt + file, frame.Address(0), 17u);
})

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(822B19F4, unused_function_822b19f4, {
    return ctx.r3.u32;
})

// Says whether a point lies in a ball.
//   In:  r3 the point
//        r4 center: the middle of the ball
//        f1 radius: its size; a ball smaller than 0.0001 contains nothing
//   Out: r3 = 1 if the point is inside
H3_REPLACE_INT(822B1E90, point_in_sphere, {
    const double radius = ctx.f1.f64;
    const uint32_t point = ctx.r3.u32, center = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    if (!(radius > Real(kTenThousandth)))
        return 0;
    // How far the point is away from the middle, along each axis
    const double pointX = Real(point);
    const double centerX = Real(center);
    const double centerZ = Real(center + 8);
    const double pointZ = Real(point + 8);
    const double pointY = Real(point + 4);
    const double centerY = Real(center + 4);
    uint32_t isInside = 1;
    const double y = Single(centerY - pointY);
    const double x = Single(centerX - pointX);
    const double z = Single(centerZ - pointZ);
    // Further away than the radius? Compares the squares, which saves a root
    if (Single(y * y + Single(x * x + Single(z * z))) > Single(radius * radius))
        isInside = 0;
    return uint32_t(uint8_t(isInside));
})

// Says whether a point lies in a tube with round ends, which stands in the middle of a place and points upwards from it.
//   In:  r3 the point
//        r4 matrix: where the tube is and how it is turned
//        f1 radius: how thick it is
//        f2 height: how long it is
//   Out: r3 = 1 if the point is inside
H3_REPLACE_INT(822B2090, capsule_contains_point, {
    const double height = ctx.f2.f64;
    const double radius = ctx.f1.f64;
    const uint32_t point = ctx.r3.u32, matrix = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (!(radius > Real(kTenThousandth)))
        return 0;
    const double zero = Real(kZero);
    if (height < zero)
        return 0;
    // The line in the middle of the tube, from one end to the other
    Store32(frame.Address(0), Load32(matrix + 28));
    const uint32_t upZ = Load32(matrix + 36);
    Store32(frame.Address(4), Load32(matrix + 32));
    Store32(frame.Address(8), upZ);
    Call(ctx, base, vector3d_normalize_in_place, frame.Address(0));
    StoreFloat(frame.Address(0), Single(Real(frame.Address(0)) * height));
    StoreFloat(frame.Address(4), Single(Real(frame.Address(4)) * height));
    StoreFloat(frame.Address(8), Single(Real(frame.Address(8)) * height));
    const double minusHalf = Real(kNumberMinus0_5);
    // It begins half the height below the middle
    StoreFloat(frame.Address(16), zero);
    StoreFloat(frame.Address(20), zero);
    StoreFloat(frame.Address(24), Single(height * minusHalf));
    // Turns this point into the level's space, and asks how far the point is from the line
    Call(ctx, base, matrix4x3_transform_point, matrix, frame.Address(16), frame.Address(16));
    ctx.f1.f64 = radius;
    return Call(ctx, base, ray_intersects_sphere, frame.Address(16), frame.Address(0), point);
})

// Says whether a point lies in a box that can be turned in any direction.
//   In:  r3 the point
//        r4 matrix: where the middle of the box is and how it is turned
//        f1 width: the size of the box, front to back
//        f2 depth: side to side
//        f3 height: up and down
//   Out: r3 = 1 if the point is inside
H3_REPLACE_INT(822B2170, box_contains_point, {
    // The middle of the box and how it is turned: {.., +4 forward, +16 left, +28 up, +40 the middle}
    const uint32_t point = ctx.r3.u32, matrix = ctx.r4.u32;
    const double width = ctx.f1.f64, depth = ctx.f2.f64, height = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // A box that is thinner than 0.0001 contains nothing
    const double least = Real(kTenThousandth);
    if (!(width > least && depth > least && height > least))
        return 0;
    // Along one of the box's directions: is the point at most half the box's size away from the middle?
    const auto IsWithin = [&](uint32_t direction, double size) {
        const uint32_t normal = frame.Address(0), kept = frame.Address(16);
        Copy(normal, direction, 12);
        Call(ctx, base, vector3d_normalize_in_place, normal);
        Copy(kept, normal, 12);
        const double x = Real(kept), y = Real(kept + 4), z = Real(kept + 8), middle = Real(matrix + 40);
        const double pointAt = Single(Real(point) * x + Single(Real(point + 8) * z + Single(Real(point + 4) * y)));
        const double middleAt = Single(middle * x + Single(Real(matrix + 44) * y + Single(Real(matrix + 48) * z)));
        return !(std::fabs(Single(pointAt - middleAt)) > Single(size * Real(kHalf)));
    };
    return IsWithin(matrix + 4, width) && IsWithin(matrix + 16, depth) && IsWithin(matrix + 28, height) ? 1 : 0;
})

// Makes the tables for the particles, when the program starts.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B3E30, particles_initialize, {
    GuestFrame frame(ctx, base, 16);
    // Four tables {how many entries, how long each is}; every thread notes in its own memory where they are
    const uint32_t systems = Call(ctx, base, data_make, kTextParticleSystem, 320u, 88u, 0u, kParticleSystemsOwner);
    Store32(Load32(ctx.r13.u32) + tls::kParticleSystems, systems);
    const uint32_t particles = Call(ctx, base, data_make, kTextParticles, 512u, 124u, 0u, kParticlesOwner);
    Store32(Load32(ctx.r13.u32) + tls::kParticles, particles);
    const uint32_t emitters = Call(ctx, base, data_make, kTextParticleEmitter, 576u, 144u, 0u, kParticleEmittersOwner);
    Store32(Load32(ctx.r13.u32) + tls::kParticleEmitters, emitters);
    const uint32_t locations = Call(ctx, base, data_make, kTextParticleLocation, 576u, 96u, 0u, kParticleLocationsOwner);
    Store32(Load32(ctx.r13.u32) + tls::kParticleLocations, locations);
    // .. and those for the particles that the graphics chip moves
    return Call(ctx, base, particle_gpu_stores_make);
})

// Empties the tables of the particles and makes them usable, when a level begins.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B3F08, particles_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kParticleSystems) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticleSystems));
    Store8(TlsSlot(ctx, tls::kParticles) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticles));
    Store8(TlsSlot(ctx, tls::kParticleEmitters) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticleEmitters));
    Store8(TlsSlot(ctx, tls::kParticleLocations) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticleLocations));
    Call(ctx, base, particle_shaders_find);
    // No particles are on the graphics chip yet
    Store32(Load32(kParticleRows) + 1064, 0);
    Store32(Load32(kParticleBuffers) + 1064, 0);
    Store8(TlsSlot(ctx, tls::kParticleGpu) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticleGpu));
    Store8(TlsSlot(ctx, tls::kParticleGpuRows) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kParticleGpuRows));
})

// Makes the tables of the particles unusable, when a level ends.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822B3FC0, particles_dispose_from_old_map, {
    // +41: nobody may use the table any more
    Store8(TlsSlot(ctx, tls::kParticleGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kParticleGpu) + 41, 0);
    // Forget what was loaded for the shaders
    Store32(Load32(kParticleRows) + 1064, 0);
    Store32(Load32(kParticleBuffers) + 1064, 0);
    Store32(kParticleShaderEntry, 0);
    Store32(kParticleShaderInputs, 0);
    Store32(kParticleUpdateEntry, 0);
    Store32(kParticleUpdateInputs, 0);
    Store32(kParticleUpdateConstants, 0);
    Store32(kParticleSpawnInputs, 0);
    Store8(TlsSlot(ctx, tls::kParticleLocations) + 41, 0);
    Store8(TlsSlot(ctx, tls::kParticleEmitters) + 41, 0);
    Store8(TlsSlot(ctx, tls::kParticles) + 41, 0);
    Store8(TlsSlot(ctx, tls::kParticleSystems) + 41, 0);
    return ctx.r3.u32;
})

// Finds out again in which room each group of particles is, after parts of the level were loaded or removed. Only groups in parts that
// are not loaded any more are looked at.
//   Out: r3 = always 0
H3_REPLACE_INT(822B4060, particles_find_places_again, {
    constexpr uint32_t kMostParts = 16;
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = frame.Address(0), entryAt = frame.Address(16);
    const uint32_t search = frame.Address(20);  // the way through the table {the table, two numbers for the place in it}
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, TlsSlot(ctx, tls::kParticleSystems));
    const auto Next = [&] {
        const uint32_t next = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, next);
        return next;
    };
    uint32_t group = Next();
    const uint32_t loaded = Load32(kActiveParts);  // one bit for each part of the level
    for (; group != 0; group = Next())
    {
        // +32 is where the group is {(byte) the part of the level, the room}
        const uint32_t part = Signed8(Load8(group + 32));
        if (part < kMostParts && (ShiftBit(part) & loaded) != 0)
            continue;
        // In which room does its first place (+64) lie now?
        if (const uint32_t location = Load32(group + 64); location != kNone)
            Call(ctx, base, cluster_reference_from_point, found, TlsElement(ctx, tls::kParticleLocations, location, 96) + 64);
        else
            Store32(found, kNone);
        Store32(group + 32, Load32(found));
    }
    return 0;
})

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(822B4528, unused_function_822b4528, {
    return ctx.r3.u32;
})

// Makes the tables for the trails, when the program starts.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B4548, contrails_initialize, {
    GuestFrame frame(ctx, base, 32);
    // Four tables {how many entries, how long each is}; every thread notes in its own memory where they are
    const uint32_t systems = Call(ctx, base, data_make, kTextContrailSystem, 160u, 48u, 0u, kContrailSystemsOwner);
    Store32(Load32(ctx.r13.u32) + tls::kContrailSystems, systems);
    const uint32_t contrails = Call(ctx, base, data_make, kTextContrail, 160u, 96u, 0u, kContrailsOwner);
    Store32(Load32(ctx.r13.u32) + tls::kContrails, contrails);
    const uint32_t contrailsToo = Call(ctx, base, data_make, kTextContrail, 160u, 76u, 0u, kContrailsSecondOwner);
    Store32(Load32(ctx.r13.u32) + tls::kContrailsSecond, contrailsToo);
    const uint32_t profiles = Call(ctx, base, data_make, kTextContrailProfile, 1u, 76u, 0u, kContrailProfilesOwner);
    Store32(Load32(ctx.r13.u32) + tls::kContrailProfiles, profiles);
    // .. and those for the trails that the graphics chip moves
    return Call(ctx, base, contrail_gpu_stores_make);
})

// Empties the tables of the trails and makes them usable, when a level begins.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B4620, contrails_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kContrailSystems) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrailSystems));
    Store8(TlsSlot(ctx, tls::kContrails) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrails));
    Store8(TlsSlot(ctx, tls::kContrailsSecond) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrailsSecond));
    Store8(TlsSlot(ctx, tls::kContrailProfiles) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrailProfiles));
    Call(ctx, base, trail_shaders_find);
    // No trails are on the graphics chip yet
    Store32(Load32(kContrailRows) + 840, 0);
    Store32(Load32(kContrailBuffers) + 840, 0);
    Store8(TlsSlot(ctx, tls::kContrailGpu) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrailGpu));
    Store8(TlsSlot(ctx, tls::kContrailGpuRows) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kContrailGpuRows));
})

// Makes the tables of the trails unusable, when a level ends.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822B46D8, contrails_dispose_from_old_map, {
    // +41: nobody may use the table any more
    Store8(TlsSlot(ctx, tls::kContrailGpuRows) + 41, 0);
    Store8(TlsSlot(ctx, tls::kContrailGpu) + 41, 0);
    // Forget what was loaded for the shaders
    Store32(Load32(kContrailRows) + 840, 0);
    Store32(Load32(kContrailBuffers) + 840, 0);
    Store32(kTrailShaderEntry, 0);
    Store32(kTrailShaderInputs, 0);
    Store32(kTrailUpdateEntry, 0);
    Store32(kTrailUpdateInputs, 0);
    Store32(kTrailInputs, 0);
    Store8(TlsSlot(ctx, tls::kContrailProfiles) + 41, 0);
    Store8(TlsSlot(ctx, tls::kContrailsSecond) + 41, 0);
    Store8(TlsSlot(ctx, tls::kContrails) + 41, 0);
    Store8(TlsSlot(ctx, tls::kContrailSystems) + 41, 0);
    return ctx.r3.u32;
})

// Empties the tables of the beams of light and makes them usable, when a level begins.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B6598, light_volumes_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kLightVolumeSystems) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLightVolumeSystems));
    Store8(TlsSlot(ctx, tls::kLightVolumes) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLightVolumes));
    Store8(TlsSlot(ctx, tls::kLightVolumesSecond) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLightVolumesSecond));
    // The two tables for what the graphics chip moves
    Call(ctx, base, light_volume_shaders_find);
    Store8(TlsSlot(ctx, tls::kLightVolumeGpu) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLightVolumeGpu));
    Store8(TlsSlot(ctx, tls::kLightVolumeGpuRows) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kLightVolumeGpuRows));
})

// Empties the tables of the rays and makes them usable, when a level begins.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B6AD0, beams_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // +41 allows to use the table; then it is emptied
    Store8(TlsSlot(ctx, tls::kBeamSystems) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBeamSystems));
    Store8(TlsSlot(ctx, tls::kBeams) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBeams));
    Store8(TlsSlot(ctx, tls::kBeamsSecond) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBeamsSecond));
    // The two tables for what the graphics chip moves
    Call(ctx, base, beam_shaders_find);
    Store8(TlsSlot(ctx, tls::kBeamGpu) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBeamGpu));
    Store8(TlsSlot(ctx, tls::kBeamGpuRows) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kBeamGpuRows));
})

// Fills a curve with 90 points. The first numbers come from a fixed table, the second ones from the caller.
//   In:  r3 the curve: 90 points of 16 bytes, +8192 how many there are
//        r5 values: the second numbers, or 0 for none
// (name unconfirmed)
H3_REPLACE_INT(822B8E00, curve_fill_from_table, {
    const uint32_t curve = ctx.r3.u32, values = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPoints = 90, kPointBytes = 16;
    Store32(curve + 8192, kPoints);
    const double zero = Real(kZero);
    for (uint32_t i = 0; i < kPoints; i++)
    {
        // A point is {from the table, from the caller, 0, 0}
        const uint32_t point = curve + i * kPointBytes;
        StoreFloat(point, Real(kCurveSteps + i * 4));
        StoreFloat(point + 4, values != 0 ? Real(values + i * 4) : zero);
        StoreFloat(point + 8, zero);
        StoreFloat(point + 12, zero);
    }
    return ctx.r3.u32;
})

// Deletes one of the lights that a cinematic has put on an object.
//   In:  r3 entry: the object's entry: +8 its lights, 8 bytes each
//        r4 index: which light
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B8E68, cinematic_light_delete, {
    const uint32_t entry = ctx.r3.u32, index = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t entryNumber = index + 1;
    // The lights begin at +8, so it is entry index + 1
    const uint32_t offset = entryNumber << 3;
    const uint32_t light = Load32(offset + entry);
    if (light == kNone)
        return entry;
    // It may be gone already
    const uint32_t lightData = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kLights), light);
    uint32_t leftover = lightData;
    if (lightData != 0)
        leftover = Call(ctx, base, light_delete, light, 1u);
    Store32(offset + entry, kNone);
    return leftover;
})

// Takes all lights away that a cinematic has put on an object.
//   In:  r3 the object
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822B95D0, cinematic_light_object_off, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (object == kNone)
        return object;
    const uint32_t objectData = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (objectData == 0)
        return 0;
    // Does the cinematic light this object? Then there is an entry of 708 bytes for it
    const uint32_t index = Call(ctx, base, object_light_find_or_add, TlsSlot(ctx, tls::kCinematicLights), object, 0u);
    uint32_t last = index;
    if (index != kNone)
    {
        const uint32_t offset = index * 708;
        const uint32_t entry = offset + TlsSlot(ctx, tls::kCinematicLights);
        const uint32_t lightObject = Load32(entry + 136);
        last = lightObject;
        if (lightObject != kNone)
        {
            const uint32_t lightData = Call(ctx, base, object_try_and_get_and_verify_type, lightObject, kNone);
            // The object that was lit specially goes back to the usual light
            if (lightData != 0)
                Store32(lightData + 4, Load32(lightData + 4) & 0xFEFFFFFF);
            Store32(entry + 136, kNone);
            last = lightData;
        }
    }
    if (int32_t(Load32(TlsSlot(ctx, tls::kCinematicLights))) <= 0)
        return last;
    uint32_t entryAt = TlsSlot(ctx, tls::kCinematicLights) + 4;
    uint32_t lastResult = last;
    // Delete its light in the list
    // {how many, +4 the objects, 8 bytes for each}
    for (uint32_t number = 0; int32_t(number) < int32_t(Load32(TlsSlot(ctx, tls::kCinematicLights))); ++number)
    {
        if (Load32(entryAt) == object)
            lastResult = Call(ctx, base, cinematic_light_delete, TlsSlot(ctx, tls::kCinematicLights), number);
        entryAt = entryAt + 8;
    }
    return lastResult;
})

// Turns the texts in a level's scripts into addresses, after the level was loaded: until then they are only distances from the start of
// all texts.
//   Out: r3 = always kNone
H3_REPLACE_INT(822B96A0, script_texts_connect, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t texts = Load32(scenario + 1004);
    const uint32_t nodes = Load32(kScriptNodes);
    // Goes through all steps of all scripts: 24 bytes each
    const uint32_t first = Call(ctx, base, data_next_handle, nodes, kNone);
    if (first == kNone)
        return first;
    uint32_t node = first;
    do
    {
        const uint32_t entries = Load32(nodes + 68);
        const uint32_t offset = uint32_t(uint16_t(node)) * 24;
        const uint32_t entry = offset + entries;
        // A text that is written in the script, and that was not turned into an address yet
        // {.., +4 the kind of value (9 a text), +6 bits, .., +12 the distance, +16 the value}
        if ((uint32_t(Load16(entry + 6)) & 1) != 0 && Load16(entry + 4) == 9 && (uint32_t(Load16(entry + 6)) & 4) == 0)
            Store32(entry + 16, Load32(entry + 12) + texts);
        const uint32_t nextIndex = Call(ctx, base, data_next_index, nodes, uint32_t(uint16_t(node + 1)));
        node = nextIndex != kNone ? std::rotl(uint32_t(Load16(Load32(nodes + 36) * nextIndex + Load32(nodes + 68))),
            16) | nextIndex : kNone;
    } while (node != kNone);
    return node;
})

// Reads one part of the first state of a recorded character: what it does with its body (standing, crouching ..).
//   In:  r4 the state: +0
//        r6 readAt: where the reading stands; moves on by one byte
//   Out: r3 as it was
H3_REPLACE_INT(822B9788, recorded_state_read_animation, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    Store32(state, Signed8(Load8(Load32(readAt))));
    Store32(readAt, Load32(readAt) + 1);
    return ctx.r3.u32;
})

// Reads one part of the first state of a recorded character: how fast it aims.
//   In:  r4 the state: +4
//        r6 readAt: where the reading stands; moves on by one byte
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(822B97A8, recorded_state_read_aiming_speed, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    Store16(state + 4, Signed8(Load8(Load32(readAt))));
    Store32(readAt, Load32(readAt) + 1);
    return ctx.r3.u32;
})

// Reads one part of the first state of a recorded character: which buttons it holds.
//   In:  r4 the state: +16
//        r6 readAt: where the reading stands; moves on by four bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B97C8, recorded_state_read_control_flags, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    Store32(state + 16, Load32(Load32(readAt)));
    Store32(readAt, Load32(readAt) + 4);
    return ctx.r3.u32;
})

// Reads one part of the first state of a recorded character: which weapon it holds.
//   In:  r4 the state: +8
//        r6 readAt: where the reading stands; moves on by two bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B97E8, recorded_state_read_weapon, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    Store8(state + 8, Load16(Load32(readAt)));
    Store32(readAt, Load32(readAt) + 2);
    return ctx.r3.u32;
})

// Reads one part of the first state of a recorded character: which kind of grenade it uses.
//   In:  r4 the state: +9
//        r6 readAt: where the reading stands; moves on by two bytes
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(822B9808, recorded_state_read_grenade, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    Store8(state + 9, Load16(Load32(readAt)));
    Store32(readAt, Load32(readAt) + 2);
    return ctx.r3.u32;
})

// Reads one part of the first state of a recorded character: where it walks.
//   In:  r4 the state: +20 forward, +24 sideways, +28 up (always 0)
//        r6 readAt: where the reading stands; moves on by eight bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9828, recorded_state_read_throttle, {
    const uint32_t state = ctx.r4.u32, readAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t from = Load32(readAt);
    const double zero = Real(kZero);
    StoreFloat(state + 20, Real(from));
    StoreFloat(state + 24, Real(from + 4));
    StoreFloat(state + 28, zero);
    // Two numbers of 4 bytes were read
    Store32(readAt, from + 8);
    return ctx.r3.u32;
})

// Adds a small change (one byte each) to two angles. The first angle goes around: a full circle has 2000 steps, from -1000 to 1000.
//   In:  r3 change: the two changes
//        r4 angles: the two angles (16 bits each)
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(822B9858, recorded_angles_add, {
    const uint32_t change = ctx.r3.u32, angles = ctx.r4.u32;
    const uint32_t changeByte = Load8(change);
    const uint32_t before = Load16(angles);
    // One step is 0.18 degrees, and one byte can say -128 to 127 steps
    const uint32_t now = Signed8(changeByte) + before;
    Store16(angles, now);
    // Once around
    if (int16_t(now) > 1000)
    {
        Store16(angles, Signed16(now) - 1000);
        Store16(angles + 2, Signed8(Load8(change + 1)) + uint32_t(Load16(angles + 2)));
        return ctx.r3.u32;
    }
    // Once around the other way. The second angle (up and down) never goes around
    if (int16_t(now) < -1000)
        Store16(angles, uint32_t(Load16(angles)) + 1000);
    Store16(angles + 2, Signed8(Load8(change + 1)) + uint32_t(Load16(angles + 2)));
    return ctx.r3.u32;
})

// Turns two recorded angles into a direction. 1000 steps are half a circle.
//   In:  r3 to: where the direction goes
//        r4 angles: the two angles
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822B98B0, recorded_angles_to_vector, {
    const uint32_t to = ctx.r3.u32, angles = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t around = SignedShort(angles);
    const uint32_t up = SignedShort(angles + 2);
    // Leftovers of the original's way to turn whole numbers into fractions
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(around))));
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(up))));
    const double toRadians = Real(kToRadians);
    StoreFloat(frame.Address(0), Single(ToReal(around) * toRadians));
    StoreFloat(frame.Address(4), Single(ToReal(up) * toRadians));
    return Call(ctx, base, vector3d_from_angles, to, frame.Address(0));
})

// Plays a recorded event in which a character turns a little. The event's number says what turns: 7 plus 1 for the body, 2 for the weapon and
// 4 for the head.
//   In:  r3 angles: the angles so far: +0 body, +4 weapon, +8 head (two numbers of 2 bytes each: sideways and up)
//        r4 the state: +40 body, +52 weapon, +64 head: the same as directions (x, y and z)
//        r5 the event
//        r6 readAt: where the reading stands; moves on by two bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(822B9920, recorded_event_turn_small, {
    enum Turns : uint32_t { kBody = 1, kWeapon = 2, kHead = 4 };
    const uint32_t angles = ctx.r3.u32, state = ctx.r4.u32, event = ctx.r5.u32, readAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t turns = (Load8(event) & 0x3F) - 7;  // the two upper bits of the event mean something else
    const uint32_t change = Load32(readAt);
    const uint32_t bodyAngles = angles, weaponAngles = angles + 4, headAngles = angles + 8;
    const uint32_t bodyDirection = state + 40, weaponDirection = state + 52, headDirection = state + 64;

    // Turns something by what stands in the recording
    const auto Turn = [&](uint32_t part, uint32_t direction) {
        Call(ctx, base, recorded_angles_add, change, part);
        Call(ctx, base, recorded_angles_to_vector, direction, part);
    };
    // Something points where another part has just turned to
    const auto Follow = [&](uint32_t part, uint32_t direction, uint32_t otherPart, uint32_t otherDirection) {
        Copy(part, otherPart, 4);
        Copy(direction, otherDirection, 12);
    };

    if ((turns & kBody) != 0)
        Turn(bodyAngles, bodyDirection);
    if ((turns & kWeapon) != 0)
    {
        if ((turns & kBody) != 0)
            Follow(weaponAngles, weaponDirection, bodyAngles, bodyDirection);
        else
            Turn(weaponAngles, weaponDirection);
    }
    if ((turns & kHead) != 0)
    {
        if ((turns & kBody) != 0)
            Follow(headAngles, headDirection, bodyAngles, bodyDirection);
        else if ((turns & kWeapon) != 0)
            Follow(headAngles, headDirection, weaponAngles, weaponDirection);
        else
            Turn(headAngles, headDirection);
    }
    Store32(readAt, Load32(readAt) + 2);
    return ctx.r3.u32;
})

// Plays a recorded event in which a character turns by a larger angle (16 bits instead of 8). The event's number says what turns: 1 its
// body, 2 its weapon, 4 its head.
//   In:  r3 angles: the angles so far: +0 body, +4 weapon, +8 head
//        r4 the state: +40 body, +52 weapon, +64 head (three numbers each)
//        r5 the event
//        r6 readAt: where the reading stands; moves on by four bytes
//   Out: r3 = a leftover
H3_REPLACE_INT(822B9AA8, recorded_event_turn_large, {
    constexpr uint32_t kFirstEvent = 15;  // events 16 to 22 are turns: the number less 15 says which parts
    constexpr uint32_t kTurnsBody = 1, kTurnsWeapon = 2, kTurnsHead = 4;
    const uint32_t bodyAngles = ctx.r3.u32, weaponAngles = bodyAngles + 4, headAngles = bodyAngles + 8;
    const uint32_t state = ctx.r4.u32, event = ctx.r5.u32, readAt = ctx.r6.u32;
    const uint32_t body = state + 40, weapon = state + 52, head = state + 64;
    GuestFrame frame(ctx, base, 64);
    const uint32_t change = Load32(readAt);  // {+0 how far around, +2 how far up or down}, 16 bits each
    const uint32_t which = (Load8(event) & 0x3F) - kFirstEvent;

    // Adds the change to one pair of angles, and works out the direction that belongs to them
    const auto Turn = [&](uint32_t angles, uint32_t direction) {
        // Around: a whole turn is 1000, and then it begins again
        const int32_t around = int16_t(Load16(angles) + Load16(change));
        Store16(angles, uint32_t(around > 1000 ? around - 1000 : around < -1000 ? around + 1000 : around));
        Store16(angles + 2, uint32_t(Load16(angles + 2)) + Load16(change + 2));
        Call(ctx, base, recorded_angles_to_vector, direction, angles);
    };
    const auto TurnWith = [&](uint32_t angles, uint32_t direction, uint32_t otherAngles, uint32_t otherDirection) {
        Copy(angles, otherAngles, 4);
        Copy(direction, otherDirection, 12);
    };

    // A part that turns together with another one looks where that one looks afterwards; only a part that turns alone gets the change
    if ((which & kTurnsBody) != 0)
        Turn(bodyAngles, body);
    if ((which & kTurnsWeapon) != 0)
    {
        if ((which & kTurnsBody) != 0)
            TurnWith(weaponAngles, weapon, bodyAngles, body);
        else
            Turn(weaponAngles, weapon);
    }
    if ((which & kTurnsHead) != 0)
    {
        if ((which & kTurnsBody) != 0)
            TurnWith(headAngles, head, bodyAngles, body);
        else if ((which & kTurnsWeapon) != 0)
            TurnWith(headAngles, head, weaponAngles, weapon);
        else
            Turn(headAngles, head);
    }
    // The next event begins behind the two numbers
    Store32(readAt, Load32(readAt) + 4);
    return 0;
})

// Begins to play recorded moves: reads the character's first state and its first angles.
//   In:  r3 angles: gets the first angles
//        r4 state: the character's state
//        r5 readAt: where the reading stands
//        r6 level: how much was recorded: 1 or more groups of numbers
//   Out: r3 = what the first function gives
// (name unconfirmed)
H3_REPLACE_INT(822B9CF8, recorded_moves_begin, {
    const uint32_t angles = ctx.r3.u32, state = ctx.r4.u32, readAt = ctx.r5.u32, level = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t begun = Call(ctx, base, recorded_move_unpack, state, readAt, level);
    // Six numbers of 2 bytes: two angles each for body, weapon and head
    CopyBytes(angles, Load32(readAt), 12);
    Store32(readAt, Load32(readAt) + 12);
    return begun;
})

// Plays the recorded events whose time has come. Each event says after how many steps the next one follows.
//   In:  r3 angles: the character's angles
//        r4 state: its state
//        r5 waitsAt: how many steps have passed since the last event
//        r6 readAt: where the reading stands
//   Out: r3 = 0 if the end of the recording is reached, otherwise 1
H3_REPLACE_INT(822B9D70, recorded_moves_play_step, {
    constexpr uint32_t kIsEnd = 1;
    const uint32_t angles = ctx.r3.u32, state = ctx.r4.u32, waitsAt = ctx.r5.u32, readAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const auto KindOf = [](uint32_t event) { return uint32_t(Load8(event)) & 0x3F; };
    for (;;)
    {
        // The upper two bits of an event say how the time is written behind it: not at all (0 or 1 step), in one byte or in two bytes
        const uint32_t event = Load32(readAt), timeKind = uint32_t(Load8(event)) >> 6;
        const uint32_t length = timeKind < 2 ? 1 : timeKind == 2 ? 2 : 3;
        const uint32_t wait = timeKind < 2 ? timeKind : timeKind == 2 ? uint32_t(Load8(event + 1)) : uint32_t(Load16(event + 1));
        // Its time hasn't come yet, or it is the end
        if (int32_t(Load32(waitsAt)) < int32_t(wait) || KindOf(event) == kIsEnd)
            return KindOf(event) != kIsEnd || Load32(waitsAt) != wait ? 1 : 0;
        // Play it
        Store32(readAt, event + length);
        if (const uint32_t action = Load32(kEventActions + KindOf(event) * 4); action != 0)
            CallIndirect(ctx, base, action, angles, state, event, readAt);
        Store32(waitsAt, Load32(waitsAt) - wait);
    }
})

// Plays a recorded event: what the character does with its body changes.
//   In:  r3 state: the character's state: +0
//        r4 the event: +4 the new value
//        r5 readAt: where the reading stands; moves on by six bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9E88, recorded_event_set_animation, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    Store32(state, Signed8(Load8(event + 4)));
    Store32(readAt, Load32(readAt) + 6);
    return ctx.r3.u32;
})

// Plays a recorded event: how fast the character aims changes.
//   In:  r3 state: the character's state: +4
//        r4 the event: +4 the new value
//        r5 readAt: where the reading stands; moves on by six bytes
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(822B9EA8, recorded_event_set_aiming_speed, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    Store16(state + 4, Signed8(Load8(event + 4)));
    Store32(readAt, Load32(readAt) + 6);
    return ctx.r3.u32;
})

// Plays a recorded event: the buttons that the character holds change.
//   In:  r3 state: the character's state: +16
//        r4 the event: +4 the new value
//        r5 readAt: where the reading stands; moves on by six bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9EC8, recorded_event_set_control_flags, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    Store32(state + 16, Load16(event + 4));
    Store32(readAt, Load32(readAt) + 6);
    return ctx.r3.u32;
})

// Plays a recorded event: the character takes another weapon.
//   In:  r3 state: the character's state: +8
//        r4 the event: +4 the new value
//        r5 readAt: where the reading stands; moves on by six bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9EE0, recorded_event_set_weapon, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    Store8(state + 8, Load16(event + 4));
    Store32(readAt, Load32(readAt) + 6);
    return ctx.r3.u32;
})

// Plays a recorded event: the character uses another kind of grenade.
//   In:  r3 state: the character's state: +9
//        r4 the event: +4 the new value
//        r5 readAt: where the reading stands; moves on by six bytes
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(822B9EF8, recorded_event_set_grenade, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    Store8(state + 9, Load16(event + 4));
    Store32(readAt, Load32(readAt) + 6);
    return ctx.r3.u32;
})

// Plays a recorded event: the character walks in another direction.
//   In:  r3 state: the character's state: +20 forward, +24 sideways, +28 up (always 0)
//        r4 the event: +4 and +8 the new values
//        r5 readAt: where the reading stands; moves on by twelve bytes
//   Out: r3 as it was
H3_REPLACE_INT(822B9F10, recorded_event_set_throttle, {
    const uint32_t state = ctx.r3.u32, event = ctx.r4.u32, readAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t before = Load32(readAt);
    StoreFloat(state + 20, Real(event + 4));
    StoreFloat(state + 24, Real(event + 8));
    StoreFloat(state + 28, Real(kZero));
    // This kind of event has 12 bytes: its number and time, then the two values
    Store32(readAt, before + 12);
    return ctx.r3.u32;
})
