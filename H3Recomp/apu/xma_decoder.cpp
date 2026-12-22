// In short: Sounds are packed in a format called XMA, and the console has a chip that unpacks them.
// This does what that chip does, with the help of FFmpeg.
//
// XMA decoder (xma_decoder.h): the context data layout, frame/packet
// parsing, and decoding through FFmpeg's xmaframes decoder.

#include "hooks/tick_rate.h"
#include "kernel/thread.h"
#include "apu/xma_decoder.h"
#include "apu/audio_system.h"

#include "memory.h"
#include "config/env.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
}

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <string>
#include <mutex>
#include <thread>
#include <tuple>

// A port of Xenia's XmaContext (src/xenia/apu/xma_context.cc): packets are
// split into frames here (frames span packets), and each frame goes to the
// xmaframes decoder on its own.
namespace h3::apu
{
    namespace
    {
        // There are 320 decoders. The game reaches them at this address
        constexpr uint32_t kContextCount = 320;
        constexpr uint32_t kRegisterBase = 0x7FEA0000;
        constexpr uint32_t kRegContextArrayAddress = 0x0600;

        // The data comes in packets of 2048 bytes; a frame has 512 samples for each channel
        constexpr uint32_t kBytesPerPacket = 2048;
        constexpr uint32_t kBitsPerPacket = kBytesPerPacket * 8;
        constexpr uint32_t kBitsPerHeader = 33;
        constexpr uint32_t kBytesPerSample = 2;
        constexpr uint32_t kSamplesPerFrame = 512;
        constexpr uint32_t kSamplesPerSubframe = 128;
        constexpr uint32_t kBytesPerFrameChannel = kSamplesPerFrame * kBytesPerSample;
        constexpr uint32_t kBytesPerSubframeChannel = kSamplesPerSubframe * kBytesPerSample;
        constexpr uint32_t kMaxFrameLength = 0x7FFF;

        // The XMA hardware works with physical addresses (the context data and
        // buffers hold them); this is where one is in guest memory.
        uint8_t* Physical(uint32_t address) { return GuestPtr<uint8_t>(PhysicalToGuest(address)); }

        // H3_LOG_XMA=1: per-context diagnostics (loops, buffer swaps, bad
        // frames, frames repeated exactly, and context fields the game
        // changed while a decode was running).
        bool LogXma()
        {
            static const bool log = EnvFlag("H3_LOG_XMA");
            return log;
        }

        // XMA_CONTEXT_DATA: 16 big-endian dwords; the bit fields below are
        // laid out for the dwords after byte swapping (LSB first).
        struct ContextData
        {
            // DWORD 0
            uint32_t input_buffer_0_packet_count : 12;
            uint32_t loop_count : 8;
            uint32_t input_buffer_0_valid : 1;
            uint32_t input_buffer_1_valid : 1;
            uint32_t output_buffer_block_count : 5;
            uint32_t output_buffer_write_offset : 5;
            // DWORD 1
            uint32_t input_buffer_1_packet_count : 12;
            uint32_t loop_subframe_start : 2;
            uint32_t loop_subframe_end : 3;
            uint32_t loop_subframe_skip : 3;
            uint32_t subframe_decode_count : 4;
            // Output blocks to keep free per decoded frame (Xenia canary's
            // name and use; once thought to be a subframe skip count).
            uint32_t output_buffer_padding : 3;
            uint32_t sample_rate : 2;
            uint32_t is_stereo : 1;
            uint32_t unk_dword_1_c : 1;
            uint32_t output_buffer_valid : 1;
            // DWORD 2
            uint32_t input_buffer_read_offset : 26;
            uint32_t error_status : 5;
            uint32_t error_set : 1;
            // DWORD 3
            uint32_t loop_start : 26;
            uint32_t unk_dword_3 : 6;
            // DWORD 4
            uint32_t loop_end : 26;
            uint32_t packet_metadata : 5;
            uint32_t current_buffer : 1;
            // DWORDs 5-8
            uint32_t input_buffer_0_ptr;
            uint32_t input_buffer_1_ptr;
            uint32_t output_buffer_ptr;
            uint32_t work_buffer_ptr;
            // DWORD 9
            uint32_t output_buffer_read_offset : 5;
            uint32_t : 25;
            uint32_t stop_when_done : 1;
            uint32_t interrupt_when_done : 1;
            // DWORDs 10-15
            uint32_t unk_dwords_10_15[6];

            // Reads the context from guest memory (16 big-endian dwords).
            void Load(const uint8_t* guest)
            {
                uint32_t* words = reinterpret_cast<uint32_t*>(this);
                for (uint32_t i = 0; i < 16; i++)
                {
                    uint32_t word;
                    std::memcpy(&word, guest + i * 4, 4);
                    words[i] = __builtin_bswap32(word);
                }
            }
            // Writes the context back to guest memory.
            void Store(uint8_t* guest) const
            {
                const uint32_t* words = reinterpret_cast<const uint32_t*>(this);
                for (uint32_t i = 0; i < 16; i++)
                {
                    uint32_t word = __builtin_bswap32(words[i]);
                    std::memcpy(guest + i * 4, &word, 4);
                }
            }
        };
        static_assert(sizeof(ContextData) == 64);

        // Xenia's BitStream: big-endian bit order.
        class BitStream
        {
        public:
            // A reader over sizeBits bits of buffer, starting at bit 0.
            BitStream(uint8_t* buffer, size_t sizeBits) : m_buffer(buffer), m_sizeBits(sizeBits) {}
            // Moves the read position (clamped to the end).
            void SetOffset(size_t offset) { m_offset = std::min(offset, m_sizeBits); }
            // The read position, in bits from the start.
            size_t Offset() const { return m_offset; }
            // Bits left to read.
            size_t BitsRemaining() const { return m_sizeBits - m_offset; }
            // The next `bits` bits (at most 57) without advancing.
            uint64_t Peek(size_t bits) const
            {
                size_t bytes = m_offset >> 3, rel = m_offset & 7;
                uint64_t value;
                std::memcpy(&value, m_buffer + bytes, 8);
                value = __builtin_bswap64(value);
                value >>= 64 - (rel + bits);
                return value & ((1ull << bits) - 1);
            }
            // The next `bits` bits, advancing past them.
            uint64_t Read(size_t bits)
            {
                uint64_t value = Peek(bits);
                Advance(bits);
                return value;
            }
            // Skips bits.
            void Advance(size_t bits) { SetOffset(m_offset + bits); }
            // Copies bits keeping their position within a byte; returns it.
            size_t Copy(uint8_t* dest, size_t bits)
            {
                // At which byte are we, and at which bit in it?
                size_t bytes = m_offset >> 3, rel = m_offset & 7;
                size_t left = bits, out = 0;
                // First the rest of a byte that has already begun
                if (rel)
                {
                    uint64_t value = Peek(8 - rel);
                    dest[out] &= uint8_t(~((1u << rel) - 1));
                    dest[out] |= uint8_t(value);
                    left -= 8 - rel;
                    Advance(8 - rel);
                    out++;
                }
                // Then whole bytes
                if (left >= 8)
                {
                    std::memcpy(dest + out, m_buffer + bytes + out, left / 8);
                    out += left / 8;
                    Advance((left / 8) * 8);
                    left -= (left / 8) * 8;
                }
                // And the first bits of the last one
                if (left)
                {
                    uint64_t value = Peek(left) << (8 - left);
                    dest[out] &= uint8_t((1u << (8 - left)) - 1);
                    dest[out] |= uint8_t(value);
                    Advance(left);
                }
                return rel;
            }

        private:
            uint8_t* m_buffer;
            size_t m_sizeBits;
            size_t m_offset = 0;
        };

        // The output ring (Xenia's RingBuffer): read == write means empty.
        struct Ring
        {
            uint8_t* buffer;
            uint32_t capacity, read, write;
            // Bytes that can be written before reaching the read offset.
            uint32_t WriteCount() const
            {
                if (read == write)
                    return capacity;
                return write < read ? read - write : capacity - write + read;
            }
            // Appends count bytes, wrapping at the end.
            void Write(const uint8_t* data, uint32_t count)
            {
                uint32_t first = std::min(count, capacity - write);
                std::memcpy(buffer + write, data, first);
                std::memcpy(buffer, data + first, count - first);
                write = (write + count) % capacity;
            }
        };

        // XMA packet header (32 bits): frame count : 6, first frame's bit
        // offset : 15, metadata : 3, skip count : 8. The first frame starts
        // after the header.
        uint32_t PacketFrameOffset(const uint8_t* packet)
        {
            return uint32_t(((packet[0] & 3) << 13) | (packet[1] << 5) | (packet[2] >> 3)) + 32;
        }
        // How many following packets belong to other streams (skip them to find
        // this stream's next packet).
        uint32_t PacketSkipCount(const uint8_t* packet) { return packet[3]; }

        // ContextData::sample_rate to Hz.
        int SampleRate(uint32_t id)
        {
            static constexpr int kRates[] = { 24000, 32000, 44100, 48000 };
            return kRates[id & 3];
        }

        // One XMA hardware decoder context. The game fills in its ContextData in
        // guest memory (input buffers of packets, an output ring buffer, loop and
        // sample rate settings) and "kicks" it; the worker thread then decodes
        // frames with FFmpeg into the output ring and updates the guest's copy,
        // as the console's XMA hardware does.
        class Context
        {
        public:
            uint32_t id = 0;
            uint32_t guest = 0;  // guest address of the context data
            std::mutex lock;
            bool allocated = false;
            bool enabled = false;

            void LogKick(const ContextData& before, const ContextData& after)
            {
                // H3_LOG_XMA_KICKS=1 (debugging, determinism): every decode
                // with the game tick and thread, and the buffer state before
                // and after ([xmakick]), to compare two replays kick by kick.
                static const bool logKicks = EnvFlag("H3_LOG_XMA_KICKS");
                if (!logKicks)
                    return;
                {
                    // For the log: where it reads and where it writes
                    auto state = [](const ContextData& d) {
                        char text[96];
                        snprintf(text, sizeof text, "v%u%u cur%u rd%u wr%u ord%u ovalid%u", unsigned(d.input_buffer_0_valid),
                                 unsigned(d.input_buffer_1_valid), unsigned(d.current_buffer), unsigned(d.input_buffer_read_offset),
                                 unsigned(d.output_buffer_write_offset), unsigned(d.output_buffer_read_offset), unsigned(d.output_buffer_valid));
                        return std::string(text);
                    };
                    kernel::GuestThread* thread = kernel::CurrentThread();
                    fprintf(stderr, "[xmakick] tick %u ctx %u thread %08X %s -> %s\n", hooks::CurrentGameTick(), id,
                            thread ? thread->kthread : 0u, state(before).c_str(), state(after).c_str());
                }
            }

            // Decodes as much as the context's buffers allow, if it's been
            // kicked. Returns whether it did anything.
            bool Work()
            {
                // Only when the game has started it
                std::lock_guard guard(lock);
                if (!allocated || !enabled)
                    return false;
                enabled = false;
                // The record that the game and the decoder share: read it, work, and write it back
                uint8_t* pointer = g_base + guest;
                ContextData data;
                data.Load(pointer);
                ContextData before = data;
                if (SubframeModel())
                {
                    WorkSubframes(data, before, pointer);
                    ContextData after;
                    after.Load(pointer);
                    LogKick(before, after);
                    return true;
                }
                Decode(data);
                LogKick(before, data);
                if (LogXma())
                {
                    // Anything the game wrote while we decoded would be
                    // overwritten by the store below.
                    ContextData now;
                    now.Load(pointer);
                    const uint32_t* a = reinterpret_cast<const uint32_t*>(&before);
                    const uint32_t* b = reinterpret_cast<const uint32_t*>(&now);
                    for (uint32_t i = 0; i < 16; i++)
                        if (a[i] != b[i])
                            fprintf(stderr, "[xma] ctx %u: game changed dword %u during decode (%08X -> %08X)\n", id, i, a[i], b[i]);
                }
                data.Store(pointer);
                return true;
            }

            // Kick: decode on the next worker pass.
            void Enable()
            {
                std::lock_guard guard(lock);
                enabled = true;
            }

            // Lock: stop decoding.
            void Disable()
            {
                std::lock_guard guard(lock);
                enabled = false;
            }

            // XMAReleaseContext: frees the context and zeroes its data.
            void Release()
            {
                std::lock_guard guard(lock);
                allocated = false;
                enabled = false;
                std::memset(g_base + guest, 0, sizeof(ContextData));
                ResetDecoder();
            }

        private:
            AVCodecContext* m_codec = nullptr;
            AVPacket* m_packet = nullptr;
            AVFrame* m_frame = nullptr;
            int m_sampleRate = 0, m_channels = 0;

            // A frame can begin in one packet and end in a later one. This is what we have of it so
            // far
            uint32_t m_packetsSkip = 0;
            uint32_t m_splitFrameLen = 0;
            uint32_t m_splitFrameLenPartial = 0;
            uint8_t m_splitFramePaddingStart = 0;
            std::array<uint8_t, 1 + 4096> m_frameData{};
            std::array<uint8_t, kBytesPerFrameChannel * 2> m_rawFrame{};

            // H3_LOG_XMA: hashes of the last few frames output, to spot a
            // frame output twice (which real audio practically never does).
            static constexpr uint32_t kRecentFrames = 16;
            std::array<uint64_t, kRecentFrames> m_recentFrames{};
            uint32_t m_recentIndex = 0;
            uint64_t m_framesOut = 0;
            // H3_LOG_XMA: each input buffer's last data hash, and whether
            // it was used up since.
            std::array<uint64_t, 2> m_bufferHash{};
            std::array<bool, 2> m_bufferDone{};

            // Notes an output frame; logs it if it repeats a recent one.
            void NoteFrame(uint32_t byteCount, const ContextData& data)
            {
                // Near-silent frames repeat naturally.
                // Too quiet to say anything about it
                const int16_t* samples = reinterpret_cast<const int16_t*>(m_rawFrame.data());
                int peak = 0;
                for (uint32_t i = 0; i < byteCount / 2; i++)
                    peak = std::max(peak, std::abs(int(int16_t(__builtin_bswap16(uint16_t(samples[i]))))));
                m_framesOut++;
                if (peak < 64)
                    return;
                // A checksum of the frame: is it one of the last ones?
                uint64_t hash = 0xCBF29CE484222325ull;
                for (uint32_t i = 0; i < byteCount; i++)
                    hash = (hash ^ m_rawFrame[i]) * 0x100000001B3ull;
                for (uint32_t i = 0; i < kRecentFrames; i++)
                    if (m_recentFrames[i] == hash)
                    {
                        uint32_t age = (m_recentIndex + kRecentFrames - i) % kRecentFrames;
                        fprintf(stderr, "[xma] ctx %u: frame %llu repeats the one %u frames ago (read bit %u, buffer %u, valid %u%u, peak %d)\n",
                            id, (unsigned long long)m_framesOut, age, data.input_buffer_read_offset, data.current_buffer,
                            data.input_buffer_0_valid, data.input_buffer_1_valid, peak);
                        break;
                    }
                m_recentFrames[m_recentIndex] = hash;
                m_recentIndex = (m_recentIndex + 1) % kRecentFrames;
            }

            // Forgets any partly read frame.
            void ResetDecoder()
            {
                m_packetsSkip = 0;
                m_splitFrameLen = m_splitFrameLenPartial = 0;
                m_splitFramePaddingStart = 0;
                m_frameSubframesLeft = 0;
                m_loopFrameLimit = 0;
                m_loopStartSkipPending = false;
            }

            // (Re)opens the FFmpeg decoder for the context's rate/channels.
            bool PrepareDecoder(uint32_t sampleRateId, bool stereo)
            {
                // The old decoder fits, so go on with it
                int rate = SampleRate(sampleRateId), channels = stereo ? 2 : 1;
                if (m_codec && rate == m_sampleRate && channels == m_channels)
                    return true;
                avcodec_free_context(&m_codec);
                static const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_XMAFRAMES);
                if (!codec)
                    return false;
                // A new one with the right speed and number of channels
                m_codec = avcodec_alloc_context3(codec);
                m_codec->sample_rate = rate;
                av_channel_layout_default(&m_codec->ch_layout, channels);
                if (avcodec_open2(m_codec, codec, nullptr) < 0)
                {
                    avcodec_free_context(&m_codec);
                    return false;
                }
                if (!m_packet)
                    m_packet = av_packet_alloc();
                if (!m_frame)
                    m_frame = av_frame_alloc();
                m_sampleRate = rate;
                m_channels = channels;
                return true;
            }

            // The current input buffer is used up: invalidate it and move to
            // the other one.
            void SwapInputBuffer(ContextData& data)
            {
                if (LogXma())
                    fprintf(stderr, "[xma] ctx %u: input buffer %u done (read bit %u)\n", id, data.current_buffer,
                        data.input_buffer_read_offset);
                m_bufferDone[data.current_buffer] = true;
                if (data.current_buffer == 0)
                    data.input_buffer_0_valid = 0;
                else
                    data.input_buffer_1_valid = 0;
                data.current_buffer ^= 1;
                data.input_buffer_read_offset = 0;
            }

            // Jumps back to the loop start if looping and past the loop end
            // (or at the buffer's end). Returns whether it looped.
            bool TrySetupNextLoop(ContextData& data, bool ignoreInputBufferOffset)
            {
                // Has it reached the end of the part that repeats?
                if (data.loop_count > 0 && data.loop_start < data.loop_end &&
                    (ignoreInputBufferOffset || data.input_buffer_read_offset >= data.loop_end))
                {
                    if (LogXma())
                        fprintf(stderr, "[xma] ctx %u: loop %u -> %u (count %u, subframes start %u end %u skip %u)\n", id,
                            data.input_buffer_read_offset, data.loop_start, data.loop_count, data.loop_subframe_start,
                            data.loop_subframe_end, data.loop_subframe_skip);
                    // Back to its beginning, and one time less. 255 means forever
                    data.input_buffer_read_offset = data.loop_start;
                    if (data.loop_count < 255)
                        data.loop_count--;
                    return true;
                }
                return false;
            }

            // Index of the packet containing a bit offset, or -1 past the end.
            static int FramePacketNumber(size_t size, size_t bitOffset)
            {
                if (bitOffset >= size * 8)
                    return -1;
                return int((bitOffset >> 3) / kBytesPerPacket);
            }

            // Whether a bit offset is the start of a frame in its packet.
            static bool ValidFrameOffset(uint8_t* block, size_t size, size_t frameOffset)
            {
                int packetNumber = FramePacketNumber(size, frameOffset);
                if (packetNumber < 0)
                    return false;
                // The packet says where its first frame begins
                uint8_t* packet = block + packetNumber * kBytesPerPacket;
                size_t relative = frameOffset % kBitsPerPacket;
                uint32_t first = PacketFrameOffset(packet);
                if (first > kBitsPerPacket)
                    return false;
                BitStream stream(packet, kBitsPerPacket);
                stream.SetOffset(first);
                // Go from frame to frame: the first 15 bits say how long one is, the last bit whether
                // another one follows
                for (;;)
                {
                    if (stream.Offset() == relative)
                        return true;
                    if (stream.BitsRemaining() < 15)
                        return false;
                    uint64_t length = stream.Read(15);
                    if (length - 15 > stream.BitsRemaining() || length == 0x7FFF)
                        return false;
                    stream.Advance(length - 16);
                    if (stream.Read(1) == 0)
                        return false;
                }
            }

            // Bit offset of the frame after the one at bitOffset within the
            // same packet, or 0 if that was the packet's last.
            static size_t NextFrame(uint8_t* block, size_t size, size_t bitOffset)
            {
                // The first 15 bits of a frame say how long it is
                int packetIndex = FramePacketNumber(size, bitOffset);
                BitStream stream(block, size * 8);
                stream.SetOffset(bitOffset);
                if (stream.BitsRemaining() < 15)
                    return 0;
                uint64_t length = stream.Read(15);
                if (length - 15 > stream.BitsRemaining() || length >= kMaxFrameLength)
                    return 0;
                stream.Advance(length - 16);
                // The last bit says whether another one follows
                if (stream.Read(1) == 0)
                    return 0;
                bitOffset += length;
                if (packetIndex < FramePacketNumber(size, bitOffset))
                    return 0;
                return bitOffset;
            }

            // (packet index, frame index within it) of the frame at bitOffset.
            static std::tuple<int, int> FrameNumber(uint8_t* block, size_t size, size_t bitOffset)
            {
                int packetIndex = FramePacketNumber(size, bitOffset);
                if (packetIndex < 0 || (packetIndex + 1) * kBytesPerPacket > size)
                    return { packetIndex, -2 };
                if (bitOffset == 0)
                    return { packetIndex, -1 };
                uint8_t* packet = block + packetIndex * kBytesPerPacket;
                // Begin at the packet's first frame, and count until we are there
                BitStream stream(block, size * 8);
                stream.SetOffset(packetIndex * kBitsPerPacket + PacketFrameOffset(packet));
                int frameIndex = 0;
                for (;;)
                {
                    if (stream.BitsRemaining() < 15 || stream.Offset() == bitOffset)
                        break;
                    uint64_t length = stream.Read(15);
                    if (length - 15 > stream.BitsRemaining() || length == 0x7FFF)
                        break;
                    stream.Advance(length - 16);
                    if (stream.Read(1) == 0)
                        break;
                    frameIndex++;
                }
                return { packetIndex, frameIndex };
            }

            // Frames in the packet (counting a truncated last one), and
            // whether the last continues in a later packet.
            static std::tuple<int, bool> PacketFrameCount(uint8_t* packet)
            {
                uint32_t first = PacketFrameOffset(packet);
                if (first > kBitsPerPacket - kBitsPerHeader)
                    return { 0, false };
                // Go from frame to frame: the first 15 bits say how long one is, the last bit whether
                // another one follows
                BitStream stream(packet, kBitsPerPacket);
                stream.SetOffset(first);
                int count = 0;
                for (;;)
                {
                    count++;
                    // Not even its length fits in here: it goes on in the next packet
                    if (stream.BitsRemaining() < 15)
                        return { count, true };
                    uint64_t length = stream.Read(15);
                    if (length - 15 > stream.BitsRemaining() || length == 0x7FFF)
                        return { count, true };
                    stream.Advance(length - 16);
                    if (stream.Read(1) == 0)
                        return { count, false };
                }
            }

            // Planar floats to big-endian 16-bit, interleaved when stereo.
            void ConvertFrame(bool stereo)
            {
                auto out = reinterpret_cast<uint16_t*>(m_rawFrame.data());
                uint32_t channels = stereo ? 2 : 1;
                for (uint32_t c = 0; c < channels; c++)
                {
                    const float* in = reinterpret_cast<const float*>(m_frame->data[c]);
                    for (uint32_t i = 0; i < kSamplesPerFrame; i++)
                    {
                        float value = std::clamp(in[i] * 32767.0f, -32768.0f, 32767.0f);
                        out[i * channels + c] = __builtin_bswap16(uint16_t(int16_t(std::lrintf(value))));
                    }
                }
            }

            // Ends the current input buffer: loop back if looping, else move
            // to the other buffer.
            void EndOfBuffer(ContextData& data, bool& reuseInputBuffer)
            {
                if (!reuseInputBuffer)
                    reuseInputBuffer = TrySetupNextLoop(data, true);
                if (!reuseInputBuffer)
                    SwapInputBuffer(data);
            }

            // Decodes frames from the input buffers into the output ring
            // until the ring is full or the input runs out (Xenia's
            // XmaContext::Decode).
            void Decode(ContextData& data)
            {
                // No room for the result, or nothing to decode
                if (!data.output_buffer_valid)
                    return;
                if (!data.input_buffer_0_valid && !data.input_buffer_1_valid)
                {
                    data.output_buffer_valid = 0;
                    return;
                }

                // There are two pieces of input, which are used in turn. "current_buffer" says which
                // one now
                uint8_t* in0 = data.input_buffer_0_valid ? Physical(data.input_buffer_0_ptr) : nullptr;
                uint8_t* in1 = data.input_buffer_1_valid ? Physical(data.input_buffer_1_ptr) : nullptr;
                uint8_t* input = data.current_buffer ? in1 : in0;
                size_t size0 = size_t(data.input_buffer_0_packet_count) * kBytesPerPacket;
                size_t size1 = size_t(data.input_buffer_1_packet_count) * kBytesPerPacket;
                size_t inputSize = data.current_buffer ? size1 : size0;
                size_t inputPackets = inputSize / kBytesPerPacket;
                if (!input || inputSize == 0)
                {
                    SwapInputBuffer(data);
                    return;
                }
                if (LogXma() && data.input_buffer_read_offset < kBitsPerPacket)
                {
                    // A buffer (re)started after it was used up or refilled,
                    // with a hash of its data: the same hash right after
                    // "done" means stale data decoded twice (heard as
                    // repeated notes).
                    // For the log: a checksum tells whether the game plays the same data again
                    uint64_t hash = 0xCBF29CE484222325ull;
                    for (size_t i = 0; i < inputSize; i += 61)
                        hash = (hash ^ input[i]) * 0x100000001B3ull;
                    if (m_bufferDone[data.current_buffer] || hash != m_bufferHash[data.current_buffer])
                        fprintf(stderr,
                            "[xma] ctx %u: start buffer %u ptr %08X packets %zu bit %u hash %016llx stereo %u subframes decode %u skip %u "
                            "loop %u (%u-%u, subframes %u-%u skip %u)%s\n",
                            id, data.current_buffer, data.current_buffer ? data.input_buffer_1_ptr : data.input_buffer_0_ptr, inputPackets,
                            data.input_buffer_read_offset, (unsigned long long)hash, data.is_stereo, data.subframe_decode_count,
                            data.output_buffer_padding, data.loop_count, data.loop_start, data.loop_end, data.loop_subframe_start,
                            data.loop_subframe_end, data.loop_subframe_skip, hash == m_bufferHash[data.current_buffer] ? " SAME DATA AGAIN" : "");
                    m_bufferHash[data.current_buffer] = hash;
                    m_bufferDone[data.current_buffer] = false;
                }

                // The result goes into a ring: after the last place comes the first one again
                Ring output{ Physical(data.output_buffer_ptr), data.output_buffer_block_count * kBytesPerSubframeChannel,
                    data.output_buffer_read_offset * kBytesPerSubframeChannel,
                    data.output_buffer_write_offset * kBytesPerSubframeChannel };
                if (output.capacity == 0)
                    return;
                // Only whole frames
                uint32_t outputRemaining = output.WriteCount();
                outputRemaining -= outputRemaining % (kBytesPerFrameChannel << data.is_stereo);

                bool reuseInputBuffer = false;
                // One frame after the other, as long as there is something to read and room to write
                while (outputRemaining > 0)
                {
                    if (!data.input_buffer_0_valid && !data.input_buffer_1_valid)
                        break;
                    reuseInputBuffer = TrySetupNextLoop(data, false);

                    int packetIndex, frameIndex, frameCount;
                    bool frameLastSplit;
                    uint8_t* packet;
                    BitStream stream(input, inputSize * 8);
                    stream.SetOffset(data.input_buffer_read_offset);

                    // Packets of other sounds can lie between ours: skip them
                    if (m_packetsSkip > 0)
                    {
                        packetIndex = FramePacketNumber(inputSize, data.input_buffer_read_offset);
                        while (m_packetsSkip > 0)
                        {
                            m_packetsSkip--;
                            packetIndex++;
                            if (packetIndex >= int(inputPackets))
                            {
                                EndOfBuffer(data, reuseInputBuffer);
                                return;
                            }
                        }
                        data.input_buffer_read_offset = packetIndex * kBitsPerPacket;
                    }

                    if (m_splitFrameLen)
                    {
                        // The rest of a frame that began in an earlier packet.
                        packetIndex = FramePacketNumber(inputSize, data.input_buffer_read_offset);
                        packet = input + packetIndex * kBytesPerPacket;
                        std::tie(frameCount, frameLastSplit) = PacketFrameCount(packet);
                        frameIndex = -1;
                        stream = BitStream(input, (packetIndex + 1) * kBitsPerPacket);
                        stream.SetOffset(packetIndex * kBitsPerPacket + 32);
                        if (m_splitFrameLen > kMaxFrameLength)
                        {
                            // Even the length was split: finish reading it.
                            size_t offset = stream.Offset();
                            stream.Copy(m_frameData.data() + 1 + ((m_splitFrameLenPartial + m_splitFramePaddingStart) / 8),
                                15 - m_splitFrameLenPartial);
                            stream.SetOffset(offset);
                            BitStream length(m_frameData.data() + 1, 15 + m_splitFramePaddingStart);
                            length.Advance(m_splitFramePaddingStart);
                            m_splitFrameLen = uint32_t(length.Read(15));
                        }
                        stream.Copy(m_frameData.data() + 1 + ((m_splitFrameLenPartial + m_splitFramePaddingStart) / 8),
                            m_splitFrameLen - m_splitFrameLenPartial);
                    }
                    else
                    {
                        if (data.input_buffer_read_offset % kBitsPerPacket == 0)
                        {
                            // At a packet start: go to its first frame.
                            int packetNumber = FramePacketNumber(inputSize, data.input_buffer_read_offset);
                            if (packetNumber < 0)
                                return;
                            data.input_buffer_read_offset +=
                                PacketFrameOffset(input + kBytesPerPacket * packetNumber);
                        }
                        // Not at the beginning of a frame: something is wrong with this data
                        if (!ValidFrameOffset(input, inputSize, data.input_buffer_read_offset))
                        {
                            SwapInputBuffer(data);
                            return;
                        }
                        std::tie(packetIndex, frameIndex) = FrameNumber(input, inputSize, data.input_buffer_read_offset);
                        if (packetIndex < 0 || frameIndex < 0)
                        {
                            SwapInputBuffer(data);
                            return;
                        }
                        // What do we know about this packet?
                        packet = input + packetIndex * kBytesPerPacket;
                        std::tie(frameCount, frameLastSplit) = PacketFrameCount(packet);
                        if (!PrepareDecoder(data.sample_rate, data.is_stereo))
                        {
                            data.output_buffer_valid = 0;
                            return;
                        }
                        bool frameIsSplit = frameLastSplit && frameIndex >= frameCount - 1;

                        // Copy the frame. One that goes on in another packet isn't complete yet
                        stream = BitStream(input, (packetIndex + 1) * kBitsPerPacket);
                        stream.SetOffset(data.input_buffer_read_offset);
                        m_splitFrameLenPartial = uint32_t(stream.BitsRemaining());
                        m_splitFrameLen = m_splitFrameLenPartial >= 15 ? uint32_t(stream.Peek(15)) : kMaxFrameLength + 1;
                        m_frameData.fill(0);
                        m_splitFramePaddingStart =
                            uint8_t(stream.Copy(m_frameData.data() + 1, std::min(m_splitFrameLen, m_splitFrameLenPartial)));

                        if (frameIsSplit)
                        {
                            // Continue in the next packet that belongs to
                            // this stream.
                            m_packetsSkip = PacketSkipCount(packet) + 1;
                            while (m_packetsSkip > 0)
                            {
                                m_packetsSkip--;
                                packetIndex++;
                                if (packetIndex >= int(inputPackets))
                                {
                                    EndOfBuffer(data, reuseInputBuffer);
                                    return;
                                }
                            }
                            data.input_buffer_read_offset = packetIndex * kBitsPerPacket;
                            continue;
                        }
                    }

                    // One whole frame in m_frameData, after a padding byte.
                    uint32_t bits = m_splitFramePaddingStart + m_splitFrameLen;
                    m_packet->data = m_frameData.data();
                    m_packet->size = int(1 + bits / 8 + (bits % 8 ? 1 : 0));
                    uint32_t paddingEnd = uint32_t(m_packet->size) * 8 - (8 + bits);
                    m_frameData[0] = uint8_t(((m_splitFramePaddingStart & 7) << 5) | ((paddingEnd & 7) << 2));
                    m_splitFrameLen = m_splitFrameLenPartial = 0;
                    m_splitFramePaddingStart = 0;

                    if (!m_codec || avcodec_send_packet(m_codec, m_packet) < 0 || avcodec_receive_frame(m_codec, m_frame) < 0)
                    {
                        if (LogXma())
                            fprintf(stderr, "[xma] ctx %u: bad frame at bit %u (packet %d frame %d)\n", id, data.input_buffer_read_offset,
                                packetIndex, frameIndex);
                        // A bad frame: drop the rest of this buffer.
                        SwapInputBuffer(data);
                        break;
                    }
                    ConvertFrame(data.is_stereo);
                    uint32_t byteCount = kBytesPerFrameChannel << data.is_stereo;
                    if (LogXma())
                        NoteFrame(byteCount, data);
                    output.Write(m_rawFrame.data(), byteCount);
                    outputRemaining -= byteCount;
                    data.output_buffer_write_offset = output.write / 256;

                    uint32_t offset = uint32_t(NextFrame(input, inputSize, data.input_buffer_read_offset));
                    if (frameIndex + 1 >= frameCount)
                    {
                        // Past the packet's last frame: next packet of this
                        // stream.
                        // The packet says how many follow that don't belong to us
                        m_packetsSkip = PacketSkipCount(packet) + 1;
                        while (m_packetsSkip > 0)
                        {
                            m_packetsSkip--;
                            packetIndex++;
                            if (packetIndex >= int(inputPackets))
                            {
                                EndOfBuffer(data, reuseInputBuffer);
                                return;
                            }
                        }
                        packet = input + packetIndex * kBytesPerPacket;
                        offset = PacketFrameOffset(packet) + packetIndex * kBitsPerPacket;
                    }
                    if (offset == 0 || frameIndex == -1)
                    {
                        if (packetIndex >= int(inputPackets))
                        {
                            EndOfBuffer(data, reuseInputBuffer);
                            break;
                        }
                        offset = PacketFrameOffset(packet) + packetIndex * kBitsPerPacket;
                    }
                    data.input_buffer_read_offset = offset;
                }

                // The ring is full: the game has to read first
                if (output.write == output.read)
                {
                    if (LogXma())
                        fprintf(stderr, "[xma] ctx %u: output ring filled completely (%u blocks, padding %u)\n", id,
                            data.output_buffer_block_count, data.output_buffer_padding);
                    data.output_buffer_valid = 0;
                }
            }

            // --- Subframe model (default; H3_XMA_SUBFRAMES=0 turns it off) -
            //
            // A port of Xenia canary's XmaContextNew (src/xenia/apu/
            // xma_context_new.cc, 2024-2026; private/refs/xenia): output goes
            // out in 256-byte subframe blocks (128 samples per channel), at
            // most subframe_decode_count per pass, so loops can start and
            // end inside a frame (loop_subframe_skip / loop_subframe_end),
            // output_buffer_padding blocks stay free per frame, packets
            // with no frame start (skip count 0xFF) are stepped over, and
            // only the decoder's own fields are stored back. The default
            // model above writes whole frames and ignores all of that, which
            // repeated music notes where the game trims sounds with one-frame
            // loops (The Ark's "Roll Call", The Covenant's start; fixed by
            // this model, confirmed by ear 2026-10-26). The whole-frame model
            // stays for A/B comparison.

            // The subframe model's state: blocks left of the decoded frame
            // (in m_rawFrame), the loop end frame's block limit (0: none),
            // and whether the next frame starts a loop (skips blocks).
            uint8_t m_frameSubframesLeft = 0;
            uint8_t m_loopFrameLimit = 0;
            bool m_loopStartSkipPending = false;
            int32_t m_blocksFree = 0;  // output blocks free this pass
            // The frame's packet data, then the next packet's (headers
            // dropped), so frames spanning packets read straight through.
            std::array<uint8_t, (kBytesPerPacket - 4) * 2> m_packetData{};

            static constexpr uint32_t kBytesPerBlock = 256;
            static constexpr uint32_t kBitsPerPacketHeader = 32;
            static constexpr uint32_t kMaxFrameOffset = 0x4000 - kBitsPerPacketHeader;
            static constexpr uint8_t kSkipWholePacket = 0xFF;
            static constexpr uint32_t kDecodeError = 4;  // error_status

            // Whether the subframe model above runs (H3_XMA_SUBFRAMES=0: the
            // whole-frame model, for comparison).
            static bool SubframeModel()
            {
                static const bool enabled = EnvNumber("H3_XMA_SUBFRAMES", 1) != 0;
                return enabled;
            }

            // Whether the game has given the context any input to decode.
            static bool AnyInputValid(const ContextData& data) { return data.input_buffer_0_valid || data.input_buffer_1_valid; }
            // Input buffer 0 or 1's fields (the context alternates between the two:
            // the game refills one while the other is decoded).
            static bool InputValid(const ContextData& data, uint32_t buffer)
            {
                return buffer == 0 ? data.input_buffer_0_valid : data.input_buffer_1_valid;
            }
            // Input buffer 0 or 1's physical address.
            static uint32_t InputAddress(const ContextData& data, uint32_t buffer)
            {
                return buffer == 0 ? data.input_buffer_0_ptr : data.input_buffer_1_ptr;
            }
            // How many 2 KB packets input buffer 0 or 1 holds.
            static uint32_t InputPackets(const ContextData& data, uint32_t buffer)
            {
                return buffer == 0 ? data.input_buffer_0_packet_count : data.input_buffer_1_packet_count;
            }
            // Subframe blocks in one decoded frame: 4 per channel.
            static uint8_t FrameBlocks(const ContextData& data) { return uint8_t((kBytesPerFrameChannel / kBytesPerBlock) << data.is_stereo); }

            // Work() for the subframe model.
            void WorkSubframes(ContextData& data, const ContextData& initial, uint8_t* pointer)
            {
                if (!data.output_buffer_valid)
                    return;
                Ring output{ Physical(data.output_buffer_ptr), data.output_buffer_block_count * kBytesPerBlock,
                    data.output_buffer_read_offset * kBytesPerBlock, data.output_buffer_write_offset * kBytesPerBlock };
                if (output.capacity == 0)
                    return;
                m_blocksFree = int32_t(output.WriteCount() / kBytesPerBlock);

                // A context with no input at all only drains a frame
                // already decoded; touching it otherwise would reset the
                // game's output offsets.
                if (InputPackets(data, 0) == 0 && InputPackets(data, 1) == 0)
                {
                    if (m_frameSubframesLeft == 0)
                        return;
                    Consume(output, data);
                    data.output_buffer_write_offset = output.write / kBytesPerBlock;
                    if (output.read == output.write)
                        data.output_buffer_valid = 0;
                    StoreMerged(data, initial, pointer);
                    return;
                }

                // Room for one pass: subframe_decode_count blocks (at least
                // one) plus the padding.
                int32_t decodeCount = int32_t(std::max(1u, uint32_t(data.subframe_decode_count)));
                int32_t needed = decodeCount + int32_t(data.output_buffer_padding);
                if (needed > m_blocksFree)
                {
                    // No room for a pass: wait for the game to read some.
                    StoreMerged(data, initial, pointer);
                    return;
                }
                while (m_blocksFree >= needed)
                {
                    uint32_t offsetBefore = data.input_buffer_read_offset;
                    uint8_t leftBefore = m_frameSubframesLeft;
                    DecodeSubframes(data);
                    Consume(output, data);
                    // Out of input (or failed), with the frame delivered.
                    if ((!AnyInputValid(data) || data.error_status == kDecodeError) && m_frameSubframesLeft == 0)
                        break;
                    // No progress: wait for the next kick.
                    if (leftBefore == 0 && data.input_buffer_read_offset == offsetBefore && m_frameSubframesLeft == 0)
                        break;
                }

                if (AnyInputValid(initial))
                    data.output_buffer_write_offset = output.write / kBytesPerBlock;
                else if (data.output_buffer_write_offset != data.output_buffer_read_offset)
                {
                    // Starved: games read write == read as "stalled".
                    data.output_buffer_write_offset = data.output_buffer_read_offset;
                    data.output_buffer_valid = 0;
                }
                // The output ring is full: tell the game.
                if (m_blocksFree == 0 && output.read == output.write)
                    data.output_buffer_valid = 0;
                StoreMerged(data, initial, pointer);
            }

            // Writes up to subframe_decode_count blocks of the decoded frame,
            // within the loop end limit.
            void Consume(Ring& output, const ContextData& data)
            {
                if (m_frameSubframesLeft == 0)
                    return;
                uint8_t total = FrameBlocks(data);
                uint8_t consumed = uint8_t(total - m_frameSubframesLeft);
                if (m_loopFrameLimit > 0 && consumed >= m_loopFrameLimit)
                {
                    // The loop end cut: drop the rest of the frame (charging
                    // the padding as a finished frame would).
                    m_blocksFree -= data.output_buffer_padding;
                    m_frameSubframesLeft = 0;
                    m_loopFrameLimit = 0;
                    return;
                }
                int32_t count = std::min<int32_t>(m_frameSubframesLeft, int32_t(std::max(1u, uint32_t(data.subframe_decode_count))));
                if (m_loopFrameLimit > 0)
                    count = std::min<int32_t>(count, m_loopFrameLimit - consumed);
                output.Write(m_rawFrame.data() + kBytesPerBlock * consumed, uint32_t(count) * kBytesPerBlock);
                if (LogXma())
                    NoteFrame(uint32_t(count) * kBytesPerBlock, data);
                // The padding is charged once, when the frame is done.
                int32_t padding = m_frameSubframesLeft - count == 0 ? int32_t(data.output_buffer_padding) : 0;
                m_blocksFree -= count + padding;
                m_frameSubframesLeft = uint8_t(m_frameSubframesLeft - count);
            }

            // Jumps back to the loop start when the read offset is at the
            // loop end (one-frame loops, start == end, trim a sound's end).
            void UpdateLoop(ContextData& data)
            {
                // It doesn't repeat, or hasn't come to the end of the part that does
                if (data.loop_count == 0)
                    return;
                uint32_t loopStart = std::max(kBitsPerPacketHeader, uint32_t(data.loop_start));
                uint32_t loopEnd = std::max(kBitsPerPacketHeader, uint32_t(data.loop_end));
                if (data.input_buffer_read_offset != loopEnd)
                    return;
                if (LogXma())
                    fprintf(stderr, "[xma] ctx %u: subframe loop %u -> %u (count %u, subframes end %u skip %u)\n", id,
                        data.input_buffer_read_offset, loopStart, data.loop_count, data.loop_subframe_end, data.loop_subframe_skip);
                // Back to the beginning of it, and one time less. 255 means forever
                data.input_buffer_read_offset = loopStart;
                m_loopStartSkipPending = true;
                if (data.loop_count != 255)
                    data.loop_count--;
            }

            // Moves to the other input buffer (this one's used up).
            void SwapInputSubframes(ContextData& data)
            {
                if (LogXma())
                    fprintf(stderr, "[xma] ctx %u: input buffer %u done (read bit %u)\n", id, data.current_buffer,
                        data.input_buffer_read_offset);
                m_bufferDone[data.current_buffer] = true;
                if (data.current_buffer == 0)
                    data.input_buffer_0_valid = 0;
                else
                    data.input_buffer_1_valid = 0;
                data.current_buffer ^= 1;
                data.input_buffer_read_offset = kBitsPerPacketHeader;
            }

            // A packet `index` packets into the current buffer (past its end:
            // into the other buffer), if that buffer is valid and long
            // enough. Returns the buffer and packet index, or false.
            bool PacketAt(const ContextData& data, uint32_t index, uint32_t& buffer, uint32_t& packet) const
            {
                buffer = data.current_buffer;
                uint32_t currentPackets = InputPackets(data, buffer);
                if (index >= currentPackets)
                {
                    buffer ^= 1;
                    index -= currentPackets;
                }
                if (!InputValid(data, buffer) || !InputAddress(data, buffer) || index >= InputPackets(data, buffer))
                    return false;
                packet = index;
                return true;
            }
            // The packet `index` packets past the current position (continuing into
            // the other input buffer), or null if the game hasn't supplied it yet.
            const uint8_t* NextPacket(const ContextData& data, uint32_t index) const
            {
                uint32_t buffer, packet;
                if (!PacketAt(data, index, buffer, packet))
                    return nullptr;
                return Physical(InputAddress(data, buffer)) + packet * kBytesPerPacket;
            }

            // Bit offset of the first frame starting at or after packet
            // `index` of a buffer (following skip counts past packets that
            // only continue a frame), or the header size if none.
            static uint32_t NextFrameOffset(const uint8_t* buffer, uint32_t index, uint32_t packets)
            {
                while (index < packets)
                {
                    const uint8_t* packet = buffer + index * kBytesPerPacket;
                    uint32_t first = PacketFrameOffset(packet);
                    if (first <= kMaxFrameOffset)
                        return index * kBitsPerPacket + first;
                    uint8_t skip = uint8_t(PacketSkipCount(packet));
                    if (skip == kSkipWholePacket)
                        break;
                    index += skip + 1u;
                }
                return kBitsPerPacketHeader;
            }
            // The same, across the context's two input buffers.
            uint32_t NextFrameOffset(const ContextData& data, uint32_t index) const
            {
                uint32_t buffer, packet;
                if (!PacketAt(data, index, buffer, packet))
                    return kBitsPerPacketHeader;
                return NextFrameOffset(Physical(InputAddress(data, buffer)), packet, InputPackets(data, buffer));
            }

            // The frames of a packet: how many there are, which one starts at
            // frameOffset (bits from the packet start) and its length (0:
            // its length field itself continues in the next packet).
            struct PacketInfo
            {
                uint32_t frameCount = 0, frame = 0, frameLength = 0;
                // Whether the frame found is the packet's last (it may continue into the
                // next packet).
                bool LastFrame() const { return frameCount == 0 || frame == frameCount - 1; }
            };
            // Walks a packet's frames (each starts with a 15-bit length) to find the
            // one at frameOffset and how many the packet holds.
            static PacketInfo ReadPacketInfo(const uint8_t* packet, uint32_t frameOffset)
            {
                PacketInfo info;
                uint32_t first = PacketFrameOffset(packet);
                BitStream stream(const_cast<uint8_t*>(packet), kBitsPerPacket);
                stream.SetOffset(first);
                if (frameOffset < first)
                    info.frameLength = first - frameOffset;  // the tail of a split frame
                for (;;)
                {
                    if (stream.BitsRemaining() < 15)
                    {
                        // The length field runs into the next packet: count
                        // the frame, length unknown here.
                        if (stream.BitsRemaining() > 0)
                        {
                            if (stream.Offset() == frameOffset)
                            {
                                info.frame = info.frameCount;
                                info.frameLength = 0;
                            }
                            info.frameCount++;
                        }
                        break;
                    }
                    // The first 15 bits say how long a frame is. These lengths mean "nothing here"
                    uint64_t length = stream.Peek(15);
                    if (length == 0 || length == kMaxFrameLength)
                        break;
                    // That is the frame which we are looking for
                    if (stream.Offset() == frameOffset)
                    {
                        info.frame = info.frameCount;
                        info.frameLength = uint32_t(length);
                    }
                    info.frameCount++;
                    if (length > stream.BitsRemaining())
                        break;  // the last frame, split
                    stream.Advance(length - 1);
                    if (stream.Read(1) == 0)
                        break;
                }
                // XMA2 packets give their frame count (packet metadata 1).
                if ((packet[2] & 7) == 1)
                {
                    uint32_t headerCount = packet[0] >> 2;
                    if (headerCount > info.frameCount)
                    {
                        if (info.frameLength == 0)
                            info.frame = info.frameCount;
                        info.frameCount = headerCount;
                    }
                }
                return info;
            }

            // Decodes the frame at the read offset into m_rawFrame (unless one
            // is still being consumed) and moves the read offset on (Xenia
            // canary's XmaContextNew::Decode).
            void DecodeSubframes(ContextData& data)
            {
                if (!AnyInputValid(data) || m_frameSubframesLeft > 0)
                    return;
                if (!InputValid(data, data.current_buffer))
                {
                    SwapInputSubframes(data);
                    if (!InputValid(data, data.current_buffer))
                        return;
                }
                uint8_t* input = Physical(InputAddress(data, data.current_buffer));
                m_packetData.fill(0);

                // The loop end frame (decided before the loop jumps back).
                bool loopEndFrame = data.loop_count > 0 &&
                    data.input_buffer_read_offset == std::max(kBitsPerPacketHeader, uint32_t(data.loop_end));
                UpdateLoop(data);
                if (!data.output_buffer_block_count)
                    return;
                // An offset inside a packet header: start at the data.
                if (data.input_buffer_read_offset < kBitsPerPacketHeader)
                    data.input_buffer_read_offset = kBitsPerPacketHeader;

                uint32_t packets = InputPackets(data, data.current_buffer);
                size_t inputSize = size_t(packets) * kBytesPerPacket;
                if (data.input_buffer_read_offset >= inputSize * 8)
                    return;
                uint32_t packetIndex = data.input_buffer_read_offset / kBitsPerPacket;
                uint8_t* packet = input + packetIndex * kBytesPerPacket;
                uint32_t firstFrame = PacketFrameOffset(packet);
                uint32_t relative = data.input_buffer_read_offset % kBitsPerPacket;
                if (relative < firstFrame)
                {
                    // The tail of a frame begun in an earlier packet (we don't
                    // have its start): go to the packet's first frame.
                    data.input_buffer_read_offset = packetIndex * kBitsPerPacket + firstFrame;
                    relative = firstFrame;
                }
                uint8_t skip = uint8_t(PacketSkipCount(packet));
                if (skip == kSkipWholePacket)
                {
                    // No frame starts in this packet: on to the next one.
                    uint32_t next = NextFrameOffset(data, packetIndex + 1);
                    if (packetIndex + 1 >= packets || next == kBitsPerPacketHeader)
                        SwapInputSubframes(data);
                    data.input_buffer_read_offset = next;
                    return;
                }

                PacketInfo info = ReadPacketInfo(packet, relative);
                uint32_t nextPacketIndex = packetIndex + skip + 1u;
                constexpr uint32_t kDataBytes = kBytesPerPacket - 4;
                if (info.frameLength == 0)
                {
                    // The length field is split: read it across both packets.
                    const uint8_t* next = NextPacket(data, nextPacketIndex);
                    if (!next)
                    {
                        SwapInputSubframes(data);
                        return;
                    }
                    // Put both packets together, without their first 4 bytes
                    std::memcpy(m_packetData.data(), packet + 4, kDataBytes);
                    std::memcpy(m_packetData.data() + kDataBytes, next + 4, kDataBytes);
                    BitStream combined(m_packetData.data(), (kBitsPerPacket - kBitsPerPacketHeader) * 2);
                    combined.SetOffset(relative - kBitsPerPacketHeader);
                    uint64_t length = combined.Peek(15);
                    if (length == kMaxFrameLength)
                    {
                        data.error_status = kDecodeError;
                        return;
                    }
                    info.frameLength = uint32_t(length);
                }

                // How much of the frame is in this packet?
                BitStream inPacket(input, (packetIndex + 1) * kBitsPerPacket);
                inPacket.SetOffset(data.input_buffer_read_offset);
                uint32_t bitsToCopy = std::min(uint32_t(inPacket.BitsRemaining()), info.frameLength);
                if (bitsToCopy == 0)
                {
                    SwapInputSubframes(data);
                    return;
                }
                if (info.LastFrame() && inPacket.BitsRemaining() < info.frameLength)
                {
                    // The frame continues in the stream's next packet.
                    const uint8_t* next = NextPacket(data, nextPacketIndex);
                    if (!next)
                    {
                        data.error_status = kDecodeError;
                        return;
                    }
                    std::memcpy(m_packetData.data() + kDataBytes, next + 4, kDataBytes);
                }
                std::memcpy(m_packetData.data(), packet + 4, kDataBytes);

                // Copy the frame, then let FFmpeg decode it. It wants to know in the first byte how
                // many bits at both ends don't count
                BitStream stream(m_packetData.data(), (kBitsPerPacket - kBitsPerPacketHeader) * 2);
                stream.SetOffset(relative - kBitsPerPacketHeader);
                m_frameData.fill(0);
                uint32_t paddingStart = uint32_t(stream.Copy(m_frameData.data() + 1, info.frameLength));
                if (PrepareDecoder(data.sample_rate, data.is_stereo))
                {
                    m_packet->data = m_frameData.data();
                    uint32_t bits = paddingStart + info.frameLength;
                    m_packet->size = int(1 + bits / 8 + (bits % 8 ? 1 : 0));
                    uint32_t paddingEnd = uint32_t(m_packet->size) * 8 - (8 + bits);
                    m_frameData[0] = uint8_t(((paddingStart & 7) << 5) | ((paddingEnd & 7) << 2));
                    if (avcodec_send_packet(m_codec, m_packet) >= 0 && avcodec_receive_frame(m_codec, m_frame) >= 0)
                    {
                        ConvertFrame(data.is_stereo);
                        m_frameSubframesLeft = FrameBlocks(data);
                        // Loop end: only blocks 0..loop_subframe_end.
                        m_loopFrameLimit = loopEndFrame ? uint8_t((data.loop_subframe_end + 1) << data.is_stereo) : 0;
                        // Loop start: skip the first loop_subframe_skip blocks.
                        if (m_loopStartSkipPending)
                        {
                            uint8_t skipBlocks = uint8_t(data.loop_subframe_skip << data.is_stereo);
                            if (skipBlocks < m_frameSubframesLeft)
                                m_frameSubframesLeft = uint8_t(m_frameSubframesLeft - skipBlocks);
                            m_loopStartSkipPending = false;
                        }
                    }
                    else if (LogXma())
                        fprintf(stderr, "[xma] ctx %u: bad frame at bit %u (packet %u frame %u)\n", id, data.input_buffer_read_offset,
                            packetIndex, info.frame);
                }

                // Where the next frame is.
                if (!info.LastFrame())
                {
                    uint32_t next = (data.input_buffer_read_offset + bitsToCopy) % kBitsPerPacket;
                    data.input_buffer_read_offset = packetIndex * kBitsPerPacket + next;
                    return;
                }
                uint32_t nextOffset = NextFrameOffset(data, nextPacketIndex);
                if (nextPacketIndex >= packets || nextOffset == kBitsPerPacketHeader)
                    SwapInputSubframes(data);
                if (nextOffset == kBitsPerPacketHeader && AnyInputValid(data))
                {
                    // At the start of the next buffer: its first frame.
                    nextOffset = PacketFrameOffset(Physical(InputAddress(data, data.current_buffer)));
                    if (nextOffset > kMaxFrameOffset)
                    {
                        SwapInputSubframes(data);
                        return;
                    }
                }
                data.input_buffer_read_offset = nextOffset;
            }

            // Stores only the fields the decoder owns into the context as it
            // is now, keeping anything the game changed meanwhile.
            static void StoreMerged(const ContextData& data, const ContextData& initial, uint8_t* pointer)
            {
                // Read what the game has there now, and only change what is ours
                ContextData fresh;
                fresh.Load(pointer);
                fresh.loop_count = data.loop_count;
                fresh.output_buffer_write_offset = data.output_buffer_write_offset;
                // We only ever say that something is used up, never that something new is there
                if (initial.input_buffer_0_valid && !data.input_buffer_0_valid)
                    fresh.input_buffer_0_valid = 0;
                if (initial.input_buffer_1_valid && !data.input_buffer_1_valid)
                    fresh.input_buffer_1_valid = 0;
                if (initial.output_buffer_valid && !data.output_buffer_valid)
                    fresh.output_buffer_valid = 0;
                fresh.input_buffer_read_offset = data.input_buffer_read_offset;
                fresh.error_status = data.error_status;
                fresh.current_buffer = data.current_buffer;
                fresh.output_buffer_read_offset = data.output_buffer_read_offset;
                fresh.Store(pointer);
            }
        };

        Context g_contexts[kContextCount];
        uint32_t g_arrayBase = 0;  // guest address of context 0
        std::mutex g_allocMutex;
        std::mutex g_wakeMutex;
        std::condition_variable g_wake;
        std::atomic<bool> g_pending{ false };

        // H3_AUDIO_LOCKSTEP (testing; see apu/audio_system.cpp): no decoder
        // thread; a kick decodes at once on the thread that kicks. Open
        // issue: the game's two audio pipeline threads share contexts, and
        // the one decoding can race the other reading the same context's
        // output (its read offset): Tsavo, context 24 at tick 3685, output
        // read offset 4 in one run and 5 in the other.
        bool SynchronousDecode()
        {
            static const bool on = EnvFlag("H3_AUDIO_LOCKSTEP");
            return on;
        }

        // The decoder thread: works every kicked context, sleeping when idle.
        void Worker()
        {
            for (;;)
            {
                bool didWork = false;
                for (Context& context : g_contexts)
                    didWork = context.Work() || didWork;
                if (!didWork)
                {
                    std::unique_lock lock(g_wakeMutex);
                    g_wake.wait_for(lock, std::chrono::milliseconds(5), [] { return g_pending.load(); });
                    g_pending = false;
                }
            }
        }
    }

    // Boot: allocates the guest's context array in physical memory (the game
    // gets context addresses from it) and starts the decoder worker thread.
    void InitXma()
    {
        // 256-aligned physical memory for the context array.
        g_arrayBase = PhysicalHeap().Alloc(kContextCount * sizeof(ContextData), 0x1000);
        if (!g_arrayBase)
        {
            fprintf(stderr, "[xma] can't allocate the context array\n");
            return;
        }
        std::memset(g_base + g_arrayBase, 0, kContextCount * sizeof(ContextData));
        for (uint32_t i = 0; i < kContextCount; i++)
        {
            g_contexts[i].id = i;
            g_contexts[i].guest = g_arrayBase + i * sizeof(ContextData);
        }
        // The game reads the registers byte-reversed (lwbrx): store them in
        // host order.
        uint32_t physical = GuestToPhysical(g_arrayBase);
        std::memcpy(g_base + kRegisterBase + kRegContextArrayAddress * 4, &physical, 4);
        if (!SynchronousDecode())
            std::thread(Worker).detach();
    }

    // XMACreateContext: the first free context's guest address (0 if all
    // are taken).
    uint32_t AllocateXmaContext()
    {
        std::lock_guard lock(g_allocMutex);
        for (Context& context : g_contexts)
        {
            std::lock_guard guard(context.lock);
            if (!context.allocated)
            {
                context.allocated = true;
                context.enabled = false;
                return context.guest;
            }
        }
        return 0;
    }

    // XMAReleaseContext: frees a context by its guest address.
    void ReleaseXmaContext(uint32_t guestAddress)
    {
        if (guestAddress < g_arrayBase || guestAddress >= g_arrayBase + kContextCount * sizeof(ContextData))
            return;
        g_contexts[(guestAddress - g_arrayBase) / sizeof(ContextData)].Release();
    }

    // The game wrote the kick register: start decoding this context and wake
    // the worker.
    void EnableXmaContext(uint32_t id)
    {
        if (id >= kContextCount)
            return;
        g_contexts[id].Enable();
        if (SynchronousDecode())
        {
            // Decoded at the kick. (Deferring every decode to the audio
            // frame's end made replays diverge from the level's first tick
            // instead of tick ~3685.)
            BeforeXmaDecode();
            g_contexts[id].Work();
            return;
        }
        g_pending = true;
        g_wake.notify_one();
    }

    // The lock register: stop decoding this context.
    void DisableXmaContext(uint32_t id)
    {
        if (id < kContextCount)
            g_contexts[id].Disable();
    }
}
