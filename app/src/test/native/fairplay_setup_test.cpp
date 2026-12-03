/*
 * Fenpo Cast: host test for the FairPlay setup reply selection (FNP-TV-02).
 *
 * Not part of the Android build. Host build, from the app/src/main/cpp directory, see
 * alac_decoder_test.cpp for the clang switches. Compile third_party/uxplay/lib/fairplay_playfair.c
 * and third_party/uxplay/lib/playfair/*.c with clang (C), then link this file with them.
 *
 * This file is part of Fenpo Cast and is licensed under the GNU General Public License v3.0.
 */

#include <cstdio>
#include <cstring>

extern "C" {
#include "fairplay.h"
}

namespace {

int g_failures = 0;

void Check(bool condition, const char *name) {
    std::printf("%s: %s\n", condition ? "ok  " : "FAIL", name);
    if (!condition) {
        ++g_failures;
    }
}

// Builds the 16 byte challenge FairPlay setup reads: "FPLY", version 3 at byte 4, mode at byte 14.
void MakeChallenge(unsigned char req[16], unsigned char mode) {
    static const unsigned char header[] = {0x46, 0x50, 0x4c, 0x59, 0x03, 0x01, 0x01, 0, 0, 0, 0, 0x04, 0x02, 0x00};
    std::memcpy(req, header, sizeof(header));
    req[14] = mode;
    req[15] = 0xbb;
}

}  // namespace

int main() {
    fairplay_t *fp = fairplay_init(nullptr);
    Check(fp != nullptr, "fairplay context created");
    if (fp == nullptr) {
        return 1;
    }

    unsigned char req[16];
    unsigned char res[142];

    for (unsigned char mode = 0; mode <= 3; ++mode) {
        MakeChallenge(req, mode);
        std::memset(res, 0, sizeof(res));
        int rc = fairplay_setup(fp, req, res);
        char name[64];
        std::snprintf(name, sizeof(name), "mode %u is answered with the FPLY reply", mode);
        Check(rc == 0 && std::memcmp(res, "FPLY", 4) == 0, name);
    }

    const unsigned char bad_modes[] = {4, 5, 128, 200, 255};
    for (unsigned char mode : bad_modes) {
        MakeChallenge(req, mode);
        std::memset(res, 0, sizeof(res));
        int rc = fairplay_setup(fp, req, res);
        char name[64];
        std::snprintf(name, sizeof(name), "mode %u is rejected", mode);
        Check(rc == -1, name);
    }

    fairplay_destroy(fp);
    std::printf("%s (%d failures)\n", g_failures == 0 ? "PASS" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
