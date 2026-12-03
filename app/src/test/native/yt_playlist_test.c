/*
 * Fenpo Cast: host test for adjust_yt_condensed_playlist() (FNP-TV-06).
 *
 * Not part of the Android build. Host build from app/src/main/cpp/third_party/uxplay/lib with clang
 * (Windows, AddressSanitizer). airplay_video.c has many dependencies that this test does not use, so
 * they are left unresolved: link with /FORCE:UNRESOLVED.
 *
 *   clang -c -g -O1 -fsanitize=address -DNDEBUG -Dssize_t=long -I. -Iplayfair -Illhttp
 *       -I../../boringssl/include -I../../libplist/include -w airplay_video.c
 *   clang -c -g -O1 -fsanitize=address -w ../../../../../test/native/yt_playlist_test.c
 *   clang -fsanitize=address -o yt_playlist_test.exe airplay_video.o yt_playlist_test.o -Wl,/FORCE:UNRESOLVED
 *
 * This file is part of Fenpo Cast and is licensed under the GNU General Public License v3.0.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *adjust_yt_condensed_playlist(const char *media_playlist, int n_chunks);

static int failures = 0;

static void check(int ok, const char *name) {
    printf("%s: %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) {
        failures++;
    }
}

/* The malformed playlist from the security report: the second PARAMS entry has no '/' after it. */
static const char attack[] =
    "#EXTM3U\n"
    "#YT-EXT-CONDENSED-URL:BASE-URI=\"b\",PARAMS=\"p1,p2\",PREFIX=\"s/\"\n"
    "#EXTINF:1,\n"
    "s/x\n";

static const char valid[] =
    "#EXTM3U\n"
    "#YT-EXT-CONDENSED-URL:BASE-URI=\"http://b.example\",PARAMS=\"p1\",PREFIX=\"s/\"\n"
    "#EXTINF:1,\n"
    "s/seg1.ts\n"
    "#EXTINF:1,\n"
    "s/seg2.ts\n";

static const char plain[] =
    "#EXTM3U\n"
    "#EXTINF:1,\n"
    "seg1.ts\n";

int main(void) {
    char *out = adjust_yt_condensed_playlist(attack, 1);
    check(out == NULL, "malformed condensed playlist is refused");
    free(out);

    out = adjust_yt_condensed_playlist(plain, 1);
    check(out != NULL && strcmp(out, plain) == 0, "playlist without condensed tag is copied");
    free(out);

    out = adjust_yt_condensed_playlist(valid, 2);
    check(out != NULL && strstr(out, "http://b.example/") != NULL, "valid condensed playlist is expanded");
    if (out) {
        printf("     expanded:\n%s", out);
    }
    free(out);

    out = adjust_yt_condensed_playlist(valid, 5);
    check(out == NULL, "more segments than the playlist has are refused");
    free(out);

    out = adjust_yt_condensed_playlist("#EXTM3U\n", 1);
    check(out == NULL, "playlist without segments is refused");
    free(out);

    printf("%s (%d failures)\n", failures == 0 ? "PASS" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
