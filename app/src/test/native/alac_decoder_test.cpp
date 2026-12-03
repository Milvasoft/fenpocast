/*
 * Fenpo Cast: host tests for the ALAC wrapper used by the native receiver.
 *
 * Not part of the Android build. Host build (Windows, clang 21 with AddressSanitizer), from the
 * app/src/main/cpp directory, with the ALAC sources compiled as C for the .c files:
 *
 *   clang -c -g -O1 -fsanitize=address -DTARGET_RT_LITTLE_ENDIAN=1 -Ithird_party/alac -w third_party/alac/*.c
 *   clang++ -std=c++17 -c -g -O1 -fsanitize=address -DTARGET_RT_LITTLE_ENDIAN=1 -D__clang_major__=22
 *       -Ithird_party/alac -Ireceiver -w third_party/alac/*.cpp receiver/alac_decoder.cpp
 *   clang++ -std=c++17 -c -g -O1 -fsanitize=address -D__clang_major__=22 -w ../../test/native/alac_decoder_test.cpp
 *   clang++ -fsanitize=address -o alac_decoder_test.exe *.o
 *
 * The -D__clang_major__=22 switch only satisfies the MSVC STL version check for clang 21.
 *
 *
 * This file is part of Fenpo Cast and is licensed under the GNU General Public License v3.0.
 */

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

extern "C" {
void *alac_decoder_create(void);
int alac_decoder_decode(void *decoder, const unsigned char *data, int data_len, int16_t *pcm, int max_frames);
void alac_decoder_destroy(void *decoder);
}

namespace {

constexpr unsigned kFrameLength = 352;
constexpr unsigned kIdCpe = 1;
constexpr unsigned kIdEnd = 7;

int g_failures = 0;

void Check(bool condition, const char *name) {
    std::printf("%s: %s\n", condition ? "ok  " : "FAIL", name);
    if (!condition) {
        ++g_failures;
    }
}

// MSB-first bit writer that builds ALAC element streams.
class BitWriter {
public:
    void Put(uint32_t value, unsigned bits) {
        for (int i = static_cast<int>(bits) - 1; i >= 0; --i) {
            if (bit_count_ % 8 == 0) {
                bytes_.push_back(0);
            }
            if ((value >> i) & 1u) {
                bytes_.back() = static_cast<uint8_t>(bytes_.back() | (0x80u >> (bit_count_ % 8)));
            }
            ++bit_count_;
        }
    }

    const std::vector<uint8_t> &Bytes() const { return bytes_; }

private:
    std::vector<uint8_t> bytes_;
    unsigned bit_count_ = 0;
};

// One stereo element with the escape flag set, so samples are stored uncompressed.
// Optionally carries a partial frame length, which the decoder reads from the stream.
std::vector<uint8_t> EscapeStereoPacket(const std::vector<int16_t> &left, const std::vector<int16_t> &right,
                                        bool partial, uint32_t partial_samples) {
    BitWriter w;
    w.Put(kIdCpe, 3);     // element tag
    w.Put(0, 4);          // element instance tag
    w.Put(0, 12);         // unused header bits
    w.Put(partial ? 1 : 0, 1);
    w.Put(0, 2);          // bytes shifted
    w.Put(1, 1);          // escape: uncompressed samples
    if (partial) {
        w.Put(partial_samples >> 16, 16);
        w.Put(partial_samples & 0xffffu, 16);
    }
    for (size_t i = 0; i < left.size(); ++i) {
        w.Put(static_cast<uint16_t>(left[i]), 16);
        w.Put(static_cast<uint16_t>(right[i]), 16);
    }
    w.Put(kIdEnd, 3);
    return w.Bytes();
}

// Bit-exact copy of the 15 byte payload from the security report (FNP-TV-01): partial frame
// with numSamples = 0x00010000 (65 536) and the escape flag set.
const unsigned char kAttackPacket[15] = {0x20, 0x00, 0x12, 0x00, 0x02, 0x00, 0x00, 0x00,
                                         0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

void TestAttackPacket(void *decoder) {
    std::vector<int16_t> pcm(4096 * 2, 0);
    int frames = alac_decoder_decode(decoder, kAttackPacket, sizeof(kAttackPacket), pcm.data(), 4096);
    std::printf("     attack packet returned %d\n", frames);
    Check(frames == -1, "15 byte attack packet is rejected");
}

void TestValidFullFrame(void *decoder) {
    std::vector<int16_t> left(kFrameLength), right(kFrameLength);
    for (unsigned i = 0; i < kFrameLength; ++i) {
        left[i] = static_cast<int16_t>(i * 37 - 5000);
        right[i] = static_cast<int16_t>(-static_cast<int>(i) * 19 + 3000);
    }
    auto packet = EscapeStereoPacket(left, right, false, 0);
    std::vector<int16_t> pcm(4096 * 2, 0);
    int frames = alac_decoder_decode(decoder, packet.data(), static_cast<int>(packet.size()), pcm.data(), 4096);
    bool same = frames == static_cast<int>(kFrameLength);
    for (unsigned i = 0; same && i < kFrameLength; ++i) {
        same = pcm[2 * i] == left[i] && pcm[2 * i + 1] == right[i];
    }
    Check(same, "uncompressed 352 frame decodes to the original samples");
}

void TestValidPartialFrame(void *decoder) {
    std::vector<int16_t> left(100), right(100);
    for (unsigned i = 0; i < 100; ++i) {
        left[i] = static_cast<int16_t>(i * 11);
        right[i] = static_cast<int16_t>(1000 - static_cast<int>(i) * 7);
    }
    auto packet = EscapeStereoPacket(left, right, true, 100);
    std::vector<int16_t> pcm(4096 * 2, 0);
    int frames = alac_decoder_decode(decoder, packet.data(), static_cast<int>(packet.size()), pcm.data(), 4096);
    bool same = frames == 100;
    for (unsigned i = 0; same && i < 100; ++i) {
        same = pcm[2 * i] == left[i] && pcm[2 * i + 1] == right[i];
    }
    Check(same, "partial frame of 100 samples decodes");
}

void TestPartialFrameLimit(void *decoder) {
    // One sample more than the frame length the mix buffers were sized for must be rejected.
    std::vector<int16_t> left(kFrameLength + 1, 1), right(kFrameLength + 1, 2);
    auto packet = EscapeStereoPacket(left, right, true, kFrameLength + 1);
    std::vector<int16_t> pcm(4096 * 2, 0);
    int frames = alac_decoder_decode(decoder, packet.data(), static_cast<int>(packet.size()), pcm.data(), 4096);
    Check(frames == -1, "partial frame of 353 samples is rejected");
}

void TestBadArguments(void *decoder) {
    std::vector<int16_t> pcm(4096 * 2, 0);
    Check(alac_decoder_decode(nullptr, kAttackPacket, 15, pcm.data(), 4096) == -1, "null decoder is rejected");
    Check(alac_decoder_decode(decoder, nullptr, 15, pcm.data(), 4096) == -1, "null data is rejected");
    Check(alac_decoder_decode(decoder, kAttackPacket, 0, pcm.data(), 4096) == -1, "empty packet is rejected");
    Check(alac_decoder_decode(decoder, kAttackPacket, 15, pcm.data(), 100) == -1, "small output is rejected");
    std::vector<unsigned char> huge(4096, 0x20);
    Check(alac_decoder_decode(decoder, huge.data(), static_cast<int>(huge.size()), pcm.data(), 4096) == -1,
          "oversized packet is rejected");
}

// Random packets must never crash or write out of bounds. Run under AddressSanitizer.
void TestRandomPackets(void *decoder) {
    std::mt19937 rng(20261202u);
    std::vector<int16_t> pcm(4096 * 2, 0);
    std::vector<unsigned char> packet;
    int accepted = 0;
    for (int round = 0; round < 20000; ++round) {
        size_t length = 1 + rng() % 256;
        packet.assign(length, 0);
        for (auto &byte : packet) {
            byte = static_cast<unsigned char>(rng());
        }
        if (rng() % 2 == 0 && length > 0) {
            packet[0] = 0x20;  // bits 001 (ID_CPE) so the decoder goes past the first tag
        }
        int frames = alac_decoder_decode(decoder, packet.data(), static_cast<int>(length), pcm.data(), 4096);
        if (frames > 0) {
            ++accepted;
            if (frames > static_cast<int>(kFrameLength)) {
                Check(false, "random packet produced more than one frame length");
                return;
            }
        }
    }
    std::printf("     random packets decoded without a fault (%d accepted)\n", accepted);
    Check(true, "20000 random packets without memory faults");
}

}  // namespace

int main() {
    void *decoder = alac_decoder_create();
    Check(decoder != nullptr, "decoder created");
    if (decoder == nullptr) {
        return 1;
    }
    TestAttackPacket(decoder);
    TestValidFullFrame(decoder);
    TestValidPartialFrame(decoder);
    TestPartialFrameLimit(decoder);
    TestBadArguments(decoder);
    TestRandomPackets(decoder);
    alac_decoder_destroy(decoder);
    std::printf("%s (%d failures)\n", g_failures == 0 ? "PASS" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
