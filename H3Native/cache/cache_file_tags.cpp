// Loading and unloading the definitions ("tags") of a level.
//
// This replaces two of the game's functions:
//   sub_821A11D0  cache_file_tags_load(path of the level), gives 1 or 0
//   sub_821A17E8  cache_file_tags_unload()
//
// What they call is still the game's own code: reading from the disc, getting memory, checking the signature,
// telling the player that something is wrong.
//
// What the game knows about the loaded file (kGlobals):
//   +0       whether it is loaded
//   +4       where the definitions are in the memory
//   +16      the beginning of the file (12 KB; cache/cache_file.h explains it)
//   +0x3010  where the tag table is
//
// After loading, our own copies of all definitions are made (tags/tag_cache.h); after unloading they are dropped.
// H3_ORIGINAL=cache_file_tags runs both originals instead. (One alone wouldn't work.)
//
// Checked with a whole film of the first level, which plays just as with the originals. H3_CHECK_TAGS=1 compares
// the loaded table with the file.

#include "game_function.h"
#include "guest_call.h"
#include "memory.h"
#include "native.h"
#include "tags/tag_cache.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <ppc_recomp_shared.h>

#include <cstdint>
#include <cstring>

H3_GAME_FUNCTION(821A19D0, kept_memory_clear);  // clears the signature check's work buffer
H3_GAME_FUNCTION(821F3500, cache_file_header_read);
H3_GAME_FUNCTION(821A0E60, cache_file_header_verify);
H3_GAME_FUNCTION(821980F0, text_is_allowed_language);  // whether a build string is one this executable accepts
H3_GAME_FUNCTION(821A1A30, cache_file_address_in_partition);  // whether an address is inside one of the header's partitions
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);  // physical_memory_allocate(...)
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);  // MmSetAddressProtect(address, size, protect) unless size is 0
H3_GAME_FUNCTION(82589D50, XQueryMemoryProtect);  // MmQueryAddressProtect(address)
H3_GAME_FUNCTION(821F0998, loading_progress_note);  // loading progress: bytes about to be read (0: done)
H3_GAME_FUNCTION(821A1C60, cache_file_read);
H3_GAME_FUNCTION(821A9940, main_idle);  // keeps the main loop's housekeeping alive during long work
H3_GAME_FUNCTION(821A1060, kept_memory_get_if_large_enough);  // the signature check's work buffer, or 0
H3_GAME_FUNCTION(821F5E98, map_header_clear_late_fields);  // clears a header copy's signature fields
H3_GAME_FUNCTION(8219F0C0, sha1_begin);
H3_GAME_FUNCTION(8259E4F8, XeCryptShaUpdate);  // sha1_update(state, data, bytes)
H3_GAME_FUNCTION(8259E500, XeCryptShaFinal);  // sha1_end(state, digest out)
H3_GAME_FUNCTION(8219F058, sha1_make);  // sha1(data, bytes, ..., digest out)
H3_GAME_FUNCTION(8219F1D0, signature_is_right);  // rsa_verify(digest, signature) -> bool
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);  // error report: begin (on a stack buffer)
H3_GAME_FUNCTION(8219F408, stored_settings_release);  // error report: end
H3_GAME_FUNCTION(82084310, tasks_wait_for_all);  // closes what the previous map left open (unknown yet)

namespace h3::native::cache
{
    using namespace h3::native::vars;

    namespace
    {
        // What the game knows about the loaded file, and where it is in there
        // the loaded level's file: whether it is loaded, +4 where its definitions are, +40 how large that is
        constexpr uint32_t kLoaded = 0;            // u8
        constexpr uint32_t kTagMemory = 4;         // u32
        constexpr uint32_t kHeader = 16;           // the map's header
        constexpr uint32_t kHeaderBytes = 12288;
        constexpr uint32_t kTagIndex = 12304;      // u32: the loaded tag index header

        // Where things are at the beginning of the file (cache_file.h has the list)
        constexpr uint32_t kHeaderTagIndex = 0x10;
        constexpr uint32_t kHeaderTagSectionOffset = 0x14;
        constexpr uint32_t kHeaderTagSectionSize = 0x18;
        constexpr uint32_t kHeaderBuild = 0x11C;
        constexpr uint32_t kHeaderTracked = 0x141;     // u8: must be set (builds checked by name)
        constexpr uint32_t kHeaderPartitions = 0x2F0;  // 6 x (address, size)
        constexpr uint32_t kHeaderSignature = 0x36C;   // 256-byte RSA signature
        constexpr uint32_t kPartitionCount = 6;

        // The same for the tag table
        constexpr uint32_t kIndexTagCount = 0x08;
        constexpr uint32_t kIndexTagTable = 0x0C;
        constexpr uint32_t kIndexGlobalCount = 0x10;
        constexpr uint32_t kIndexGlobalTable = 0x14;
        constexpr uint32_t kIndexInteropCount = 0x18;  // (handle, definition index) pairs: D3D resources
        constexpr uint32_t kIndexInteropTable = 0x1C;
        constexpr uint32_t kIndexMagic = 0x24;
        constexpr uint32_t kTagsMagic = 0x74616773;    // 'tags'

        // What the rest of the game gets to know after loading
        constexpr uint32_t kTagTableDescriptor = 0x829DF558;  // the description of the tag table
        constexpr uint32_t kTagTableDescriptorKind = 0x00475449;  // "GTI"
        constexpr uint32_t kTagTableDescriptorPointer = 0x828C29B4;  // where the description of the tag table is
        constexpr uint32_t kGlobalsReference = 1272;     // a datum in 'matg' (whose tag's +80, +84 are copied)
        constexpr uint32_t kScnr = 0x73636E72, kMatg = 0x6D617467;
        constexpr uint32_t kNone = 0xFFFFFFFF;

        // How the memory is wanted: of kind 5, for reading and writing
        constexpr uint32_t kAllocationKind = 5;
        constexpr uint32_t kPageReadWrite = 4;
        constexpr uint32_t kPageReadOnlyProtect = 1028;  // the tag index's partition, after the load
        constexpr uint32_t kProtectedPartition = 4;
        constexpr uint32_t kReadKindTags = 2;
        constexpr uint32_t kPageSize = 4096;

        // How far the loading has come, for the display
        // Room for checking the file's signature
        constexpr uint32_t kWorkHeader = 0;          // the header copy (12 KB)
        constexpr uint32_t kWorkVerified = 12288;    // u8
        constexpr uint32_t kWorkRegionSizes = 12292; // 3 x u32, then 3 x u32 addresses
        constexpr uint32_t kWorkRegionAddresses = 12304;
        constexpr uint32_t kWorkDigests = 12316;     // 3 x 20 bytes
        constexpr uint32_t kWorkSha = 12376;         // SHA-1 state
        constexpr uint32_t kWorkDigest = 13400;      // 20 bytes
        constexpr uint32_t kWorkSignature = 13420;   // 256 bytes
        constexpr uint32_t kRegions = 3;
        constexpr uint32_t kDigestBytes = 20;
        constexpr uint32_t kHashChunk = 1 << 20;
        // Telling somebody when it goes wrong
        constexpr uint32_t kTlsGameState = 116, kTlsError = 152;
        constexpr uint32_t kQuietState = 3;
        constexpr uint32_t kErrorReportBytes = 160;
        // Something that the level before has left open
        // Things that the graphics chip knows about: +44 the function that makes it forget one
        constexpr uint32_t kInteropDefinitions = 0x82746030;  // for each kind of data, where its description is
        constexpr uint32_t kInteropUnregister = 44;

        // Read and write a word in the game's memory
        uint32_t Load32(uint32_t address) { return GuestRef<uint32_t>(address); }
        void Store32(uint32_t address, uint32_t value) { GuestRef<uint32_t>(address) = value; }
        // Something from the beginning of the loaded file
        uint32_t Header(uint32_t field) { return Load32(kLevelFile + kHeader + field); }
        // A place in the current thread's own list of addresses. r13 always points to that list
        uint32_t Tls(PPCContext& ctx, uint32_t slot) { return Load32(Load32(ctx.r13.u32) + slot); }

        // Finds a definition that there is only one of, by its kind; or NONE
        uint32_t FindGlobalTag(uint32_t index, uint32_t group)
        {
            uint32_t datum = kNone;
            int32_t count = int32_t(Load32(index + kIndexGlobalCount));
            uint32_t entry = Load32(index + kIndexGlobalTable);
            for (int32_t i = 0; i < count; i++, entry += 8)
                if (Load32(entry) == group)
                    datum = Load32(entry + 4);
            return datum;
        }

        // Where a definition's data is (without checking the salt)
        uint32_t TagAddress(uint32_t table, uint32_t datum) { return Load32(table + (datum & 0xFFFF) * 8 + 4); }

        // Checks that nobody has changed the file: works out a checksum of its beginning and of both halves of
        // the definitions (SHA-1), and compares it with the file's signature
        bool VerifySignature(PPCContext& ctx, uint8_t* base)
        {
            Call(ctx, base, main_idle);
            // Memory to work in, for the length of this function
            uint32_t work = Call(ctx, base, kept_memory_get_if_large_enough);
            if (!work)
                return false;
            uint32_t digests = work + kWorkDigests;
            GuestRef<uint8_t>(work + kWorkVerified) = 0;
            // The original fills it with these patterns first, so that memory that was never written is easy to see.
            // So do we
            memset(GuestPtr<uint8_t>(digests), 0xBB, kRegions * kDigestBytes);
            for (uint32_t i = 0; i < kDigestBytes; i += 4)
                Store32(work + kWorkDigest + i, 0xCCCCCCCC);
            memset(GuestPtr<uint8_t>(work + kWorkSignature), 0xDD, 256);
            // The beginning of the file is checked as well
            memcpy(GuestPtr<uint8_t>(work + kWorkHeader), GuestPtr<uint8_t>(kLevelFile + kHeader), kHeaderBytes);
            Call(ctx, base, map_header_clear_late_fields, work + kWorkHeader);

            // What the checksums are of: the beginning of the file, and the pieces 0 to 2 and 3 to 5
            uint32_t partitionSize[kPartitionCount];
            for (uint32_t p = 0; p < kPartitionCount; p++)
                partitionSize[p] = Header(kHeaderPartitions + p * 8 + 4);
            uint32_t tagMemory = Load32(kLevelFile + kTagMemory);
            // The sizes of the two halves
            uint32_t low = partitionSize[0] + partitionSize[1] + partitionSize[2];
            uint32_t high = partitionSize[3] + partitionSize[4] + partitionSize[5];
            // So there are three regions, each with a size and an address
            uint32_t sizes[kRegions] = { kHeaderBytes, low, high };
            uint32_t addresses[kRegions] = { work + kWorkHeader, tagMemory, tagMemory + low };
            for (uint32_t i = 0; i < kRegions; i++)
            {
                Store32(work + kWorkRegionSizes + i * 4, sizes[i]);
                Store32(work + kWorkRegionAddresses + i * 4, addresses[i]);
            }
            // Work out the checksum (SHA-1) of each region
            for (uint32_t i = 0; i < kRegions; i++)
            {
                int32_t remaining = int32_t(Load32(work + kWorkRegionSizes + i * 4));
                uint32_t at = Load32(work + kWorkRegionAddresses + i * 4);
                if (!(Call(ctx, base, sha1_begin, work + kWorkSha, 1024, 1) & 0xFF))
                    continue;
                // In small pieces, with a break after each: that way the loading screen keeps moving
                while (remaining > 0)
                {
                    int32_t chunk = remaining > int32_t(kHashChunk) ? int32_t(kHashChunk) : remaining;
                    Call(ctx, base, XeCryptShaUpdate, work + kWorkSha, at, uint32_t(chunk));
                    Call(ctx, base, main_idle);
                    remaining -= chunk;
                    at += uint32_t(chunk);
                }
                Call(ctx, base, XeCryptShaFinal, work + kWorkSha, digests + i * kDigestBytes);
            }
            // Then one checksum over the three checksums. That is the one that was signed
            Call(ctx, base, sha1_make, digests, kRegions * kDigestBytes, 1, work + kWorkDigest);
            // The signature is in the file's header. Only the makers of the game could make one that fits
            memcpy(GuestPtr<uint8_t>(work + kWorkSignature), GuestPtr<uint8_t>(kLevelFile + kHeader + kHeaderSignature), 256);
            Call(ctx, base, main_idle);
            work = Call(ctx, base, kept_memory_get_if_large_enough);
            // Does the signature fit the checksum?
            bool verified = Call(ctx, base, signature_is_right, work + kWorkDigest, work + kWorkSignature) & 0xFF;
            if (verified)
                GuestRef<uint8_t>(work + kWorkVerified) = 1;
            return verified;
        }

        // Closes what is still open
        void ClosePending(PPCContext& ctx, uint8_t* base)
        {
            if (Load32(kLevelCopyInUse) != kNone)
            {
                Call(ctx, base, tasks_wait_for_all);
                Store32(kLevelCopyInUse, kNone);
            }
        }

        // Loads a level's definitions. It reads the beginning of the file (does it fit to this version of the
        // game?), gets memory and reads all definitions into it, checks the table, and protects the memory.
        // Then it tells the rest of the game where the level and the globals are. When something goes wrong, it
        // says so like the original, and forgets the memory
        bool LoadTags(PPCContext& ctx, uint8_t* base, uint32_t path)
        {
            bool headerRead = false, ok = false;
            uint32_t scenario = kNone;
            Call(ctx, base, kept_memory_clear);
            // Read the file's beginning
            if (Call(ctx, base, cache_file_header_read, path, kLevelFile + kHeader) & 0xFF)
            {
                headerRead = true;
                // Is it a level that this version of the game can use?
                bool accepted = (Call(ctx, base, cache_file_header_verify, kLevelFile + kHeader) & 0xFF) &&
                    GuestRef<uint8_t>(kLevelFile + kHeader + kHeaderTracked) &&
                    (Call(ctx, base, text_is_allowed_language, kLevelFile + kHeader + kHeaderBuild) & 0xFF);
                if (accepted)
                {
                    // Get memory, and read the definitions into it
                    uint32_t size = Header(kHeaderTagSectionSize);
                    uint32_t memory = Call(ctx, base, physical_memory_take_piece, kAllocationKind, 0, size, kPageReadWrite);
                    Store32(kLevelFile + kTagMemory, memory);
                    ok = memory != 0;
                    // Make the memory writable, so that the file can be read into it
                    Call(ctx, base, XPhysicalProtect, memory, Header(kHeaderTagSectionSize), kPageReadWrite);
                    if (ok)
                    {
                        // Files are read in whole pages, so round the size up
                        uint32_t rounded = (size & (kPageSize - 1)) ? (size | (kPageSize - 1)) + 1 : size;
                        bool progress = GuestRef<uint8_t>(kLoadingProgress + 12);
                        // If a loading bar is shown, tell it how much is coming
                        if (progress)
                        {
                            Store32(kLoadingProgress + 16, 1);
                            Call(ctx, base, loading_progress_note, rounded);
                        }
                        // Read the definitions from the file
                        ok = Call(ctx, base, cache_file_read, kReadKindTags, Header(kHeaderTagSectionOffset), rounded,
                                 Load32(kLevelFile + kTagMemory)) & 0xFF;
                        // The loading bar is finished with this part
                        if (GuestRef<uint8_t>(kLoadingProgress + 12))
                        {
                            Call(ctx, base, loading_progress_note, 0);
                            Store32(kLoadingProgress + 16, kNone);
                        }
                    }
                    // Has the file been changed since it was made?
                    if (ok)
                        ok = VerifySignature(ctx, base);
                    if (ok)
                    {
                        // Is the table in there, does it have entries, and does it end with 'tags'?
                        uint32_t index = Header(kHeaderTagIndex);
                        ok = (Call(ctx, base, cache_file_address_in_partition, index) & 0xFF) && Load32(index + kIndexTagTable) != 0 &&
                            int32_t(Load32(index + kIndexTagCount)) > 0 && Load32(index + kIndexMagic) == kTagsMagic;
                        if (ok)
                            Store32(kLevelFile + kTagIndex, index);
                    }
                    if (ok)
                    {
                        // Nobody should change these definitions any more: make their memory read-only
                        uint32_t partition = kLevelFile + kHeader + kHeaderPartitions + kProtectedPartition * 8;
                        Call(ctx, base, XPhysicalProtect, Load32(partition), Load32(partition + 4), kPageReadOnlyProtect);
                        Call(ctx, base, XQueryMemoryProtect, Load32(partition));
                        // Note where the table is, for everyone who looks up a definition
                        uint32_t index = Load32(kLevelFile + kTagIndex);
                        uint32_t table = Load32(index + kIndexTagTable);
                        Store32(kTagAddresses, table);
                        Store32(kTagTableDescriptor + 8, kTagTableDescriptorKind);
                        Store32(kTagTableDescriptor + 12, table);
                        Store32(kTagTableDescriptorPointer, kTagTableDescriptor);
                        // Done: the level counts as loaded
                        GuestRef<uint8_t>(kLevelFile + kLoaded) = 1;
                        scenario = FindGlobalTag(index, kScnr);
                    }
                }
            }
            // Something went wrong. Show the console's "disc is dirty" message, if there was a file at all
            if (!ok)
            {
                if (headerRead && Load32(kThreadsRun) != 0 && Tls(ctx, kTlsGameState) != kQuietState)
                {
                    GuestFrame frame(ctx, base, kErrorReportBytes);
                    Call(ctx, base, shared_state_begin_reading, frame.Address(0));
                    uint32_t error = Tls(ctx, kTlsError);
                    Store32(error + 52, 0);
                    GuestRef<uint8_t>(error + 1) = 1;
                    Call(ctx, base, stored_settings_release, frame.Address(0));
                }
                // (The original only forgets the memory, without giving it back)
                if (Load32(kLevelFile + kTagMemory))
                    Store32(kLevelFile + kTagMemory, 0);
                ClosePending(ctx, base);
            }
            // Remember which level this is. "None" means there is nothing more to look up
            Store32(kScenarioTagNumber, scenario);
            if (scenario == kNone)
                return ok;

            uint32_t index = Load32(kLevelFile + kTagIndex);
            uint32_t table = Load32(kTagAddresses);
            // The two definitions the game asks for all the time are kept at a fixed place: the general settings of
            // the game and the level itself
            uint32_t globals = FindGlobalTag(index, kMatg);
            Store32(kGameGlobalsTagNumber, globals);
            uint32_t globalsTag = TagAddress(table, globals);
            Store32(kGameGlobalsTag, globalsTag);
            Store32(kScenario, TagAddress(table, scenario));
            uint32_t referenced = Load32(globalsTag + kGlobalsReference);
            // When there is no such definition, the original reads something senseless (at address 80 and 84)
            uint32_t tag = referenced != kNone ? TagAddress(table, referenced) : 0;
            Store32(kShaderThreadsWanted, Load32(tag + 80));
            Store32(kShaderThreadsWanted + 4, Load32(tag + 84));
            return true;
        }

        // The level is over: waits until nothing is being read any more, forgets the table, and lets the graphics
        // chip forget what belongs to the level
        void UnloadTags(PPCContext& ctx, uint8_t* base)
        {
            ClosePending(ctx, base);
            Call(ctx, base, kept_memory_clear);
            GuestRef<uint8_t>(kLevelFile + kLoaded) = 0;
            Store32(kTagAddresses, 0);
            // Let the graphics chip forget each thing. Read the table's address again each time, like the
            // original: the called function could change it
            uint32_t index = Load32(kLevelFile + kTagIndex);
            for (int32_t i = 0; i < int32_t(Load32(index + kIndexInteropCount)); i++)
            {
                // Each entry names its kind, and the kind has a function for giving it back
                uint32_t entry = Load32(index + kIndexInteropTable) + uint32_t(i) * 8;
                uint32_t definition = Load32(kInteropDefinitions + Load32(entry + 4) * 4);
                uint32_t unregister = Load32(definition + kInteropUnregister);
                if (unregister)
                {
                    CallIndirect(ctx, base, unregister, Load32(entry));
                    index = Load32(kLevelFile + kTagIndex);
                }
            }
            // Nothing is loaded now
            Store32(kLevelFile + kTagMemory, 0);
            memset(GuestPtr<uint8_t>(kLevelFile + kHeader), 0, kHeaderBytes);
            Store32(kLevelFile + kTagIndex, 0);
        }
    }
}

// Our version of cache_file_tags_load: r3 = path of the level; gives 1 or 0
PPC_FUNC_IMPL(__imp__sub_821A11D0);
PPC_FUNC(sub_821A11D0)
{
    static const bool original = h3::native::UseOriginal("cache_file_tags");
    if (original)
    {
        __imp__sub_821A11D0(ctx, base);
        return;
    }
    bool ok = h3::native::cache::LoadTags(ctx, base, ctx.r3.u32);
    if (ok)
        h3::native::tags::OnTagsLoaded();
    ctx.r3.u64 = ok ? 1 : 0;
}

// Our version of cache_file_tags_unload
PPC_FUNC_IMPL(__imp__sub_821A17E8);
PPC_FUNC(sub_821A17E8)
{
    static const bool original = h3::native::UseOriginal("cache_file_tags");
    h3::native::tags::OnTagsUnloaded();
    if (original)
    {
        __imp__sub_821A17E8(ctx, base);
        return;
    }
    h3::native::cache::UnloadTags(ctx, base);
}
