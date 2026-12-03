/*
 * Fenpo Cast: wraps Apple's ALAC decoder for the C receiver.
 *
 * This file is part of Fenpo Cast and is licensed under the GNU General Public License v3.0.
 */

#include <cstring>
#include <new>

#include "ALACBitUtilities.h"
#include "ALACDecoder.h"

#include "receiver.h"

namespace {

// The 'alac' atom AirPlay implies for ct = 2 (the same cookie UxPlay hands GStreamer):
// 352 frames per packet, 16 bit, rice parameters 40/10/14, 2 channels, 44100 Hz.
const unsigned char kMagicCookie[] = {
    0x00, 0x00, 0x00, 0x24, 0x61, 0x6c, 0x61, 0x63, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x60, 0x00, 0x10, 0x28, 0x0a, 0x0e, 0x02, 0x00, 0xff,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xac, 0x44,
};

constexpr uint32_t kChannels = 2;

// AirPlay ALAC packets are a few hundred bytes; a larger one is not audio this receiver expects.
constexpr int kMaxPacketBytes = 2048;

// The decoder's bit reader loads bytes past the end of the packet, up to about 3.6 KB for a
// full frame with a bad header. The packet is copied into zeroed scratch memory with room for that.
constexpr size_t kScratchBytes = 8192;

}  // namespace

extern "C" void *alac_decoder_create(void) {
    ALACDecoder *decoder = new (std::nothrow) ALACDecoder();
    if (decoder == nullptr) {
        return nullptr;
    }
    if (decoder->Init(const_cast<unsigned char *>(kMagicCookie), sizeof(kMagicCookie)) != 0) {
        delete decoder;
        return nullptr;
    }
    return decoder;
}

extern "C" int alac_decoder_decode(void *handle, const unsigned char *data, int data_len, int16_t *pcm,
                                   int max_frames) {
    ALACDecoder *decoder = static_cast<ALACDecoder *>(handle);
    if (decoder == nullptr || data == nullptr || data_len <= 0 || data_len > kMaxPacketBytes) {
        return -1;
    }
    uint32_t frame_length = decoder->mConfig.frameLength;
    if (frame_length > static_cast<uint32_t>(max_frames)) {
        return -1;
    }
    uint8_t scratch[kScratchBytes];
    std::memset(scratch, 0, sizeof(scratch));
    std::memcpy(scratch, data, static_cast<size_t>(data_len));
    BitBuffer bits;
    BitBufferInit(&bits, scratch, static_cast<uint32_t>(data_len));
    uint32_t frames = 0;
    if (decoder->Decode(&bits, reinterpret_cast<uint8_t *>(pcm), frame_length, kChannels, &frames) != 0) {
        return -1;
    }
    return static_cast<int>(frames);
}

extern "C" void alac_decoder_destroy(void *handle) {
    delete static_cast<ALACDecoder *>(handle);
}
