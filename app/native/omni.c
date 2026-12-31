// MiniCPM-o through llama.cpp-omni: hears one second at a time and answers in text.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "omni-ios.h"

// `ram_layers`: how many layers keep their experts in RAM. More layers, less graphics memory.
uint64_t oh_omni_open(const char *dir, size_t dir_n, int32_t ram_layers, int32_t n_ctx) {
    char p[5][1024], err[256] = "", n[16];
    static const char *const file[5] = {"llm.gguf", "vision.gguf", "audio.gguf", "tts.gguf", "token2wav-gguf"};
    for (int i = 0; i < 5; i++) snprintf(p[i], sizeof p[i], "%.*s/omni/%s", (int)dir_n, dir, file[i]);
    snprintf(n, sizeof n, "%d", ram_layers);
    setenv("OMNI_N_CPU_MOE", n, 0);
    // Free sampling drops accented vowels in Spanish.
    setenv("OMNI_TEXT_TEMPERATURE", "0", 0);
    setenv("OMNI_TEXT_REPEAT_PENALTY", "1.0", 0);
    void *s = omni_ios_create_live(p[0], p[1], p[2], p[3], p[4], 5, n_ctx, 0, err, sizeof err);
    if (!s) fprintf(stderr, "oihar: the omni model did not load: %s\n", err);
    return (uint64_t)s;
}
// The reference voice also steers the language of the replies.
int32_t oh_omni_begin(uint64_t h, const char *dir, size_t dir_n, const char *prompt) {
    char voice[1024];
    snprintf(voice, sizeof voice, "%.*s/reference.wav", (int)dir_n, dir);
    return omni_ios_begin_live((omni_ios_session *)h, voice, prompt);
}
void oh_omni_end(uint64_t h) { omni_ios_end((omni_ios_session *)h); }
void oh_omni_close(uint64_t h) { omni_ios_destroy((omni_ios_session *)h); }

// One second of 16 kHz audio. With `only_listen` it cannot start to answer. info = {it speaks, the reply ended, text length}. < 0 is an error.
int32_t oh_omni_unit(uint64_t h, int64_t seq, const int16_t *pcm, size_t n, bool only_listen, uint8_t *text, size_t cap,
                     int32_t *info, size_t info_n) {
    static int16_t unused[24000 * 8];
    if (info_n < 3) return -3;
    omni_ios_result r;
    memset(&r, 0, sizeof r);
    int32_t final = 0;
    int32_t k = omni_ios_process_unit((omni_ios_session *)h, seq, pcm, (int32_t)n, NULL, 0, NULL, 1.0f,
                                      OMNI_LIVE_TEXT_OUTPUT | (only_listen ? OMNI_LIVE_LISTEN_ONLY : 0), &r, unused, 24000 * 8, &final);
    size_t l = strnlen(r.text, sizeof r.text);
    if (l > cap) l = cap;
    memcpy(text, r.text, l);
    info[0] = r.is_speak;
    info[1] = final;
    info[2] = (int32_t)l;
    return k;
}
