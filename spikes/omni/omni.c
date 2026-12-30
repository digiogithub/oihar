/* Thin façade over llama.cpp-omni's C interface: opaque handles, slices, no C++ types. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "omni-ios.h"
uint64_t oh_omni_open(const char *llm, const char *vision, const char *audio, const char *tts, const char *t2w, int32_t n_ctx) {
  char err[256] = ""; void *s = omni_ios_create_live(llm, *vision ? vision : NULL, audio, tts, t2w, 5, n_ctx, 0, err, sizeof err);
  if (!s) fprintf(stderr, "omni: %s\n", err); return (uint64_t)s;
}
int32_t oh_omni_begin(uint64_t h, const char *voice, const char *prompt) { return omni_ios_begin_live((omni_ios_session *)h, voice, prompt); }
void oh_omni_end(uint64_t h) { omni_ios_end((omni_ios_session *)h); }
/* One second of 16 kHz audio. Returns the 24 kHz sample count (0 in text mode) or < 0. info = {speak, final, text length, ms} */
int32_t oh_omni_unit(uint64_t h, int64_t seq, const int16_t *pcm, size_t n, int32_t text_only, uint8_t *text, size_t text_cap, int16_t *audio, size_t audio_cap, int32_t *info, size_t info_n) {
  omni_ios_result r; memset(&r, 0, sizeof r); int32_t final = 0; if (info_n < 4) return -3;
  int32_t k = omni_ios_process_unit((omni_ios_session *)h, seq, pcm, (int32_t)n, NULL, 0, NULL, 1.0f, text_only ? OMNI_LIVE_TEXT_OUTPUT : 0, &r, audio, (int32_t)audio_cap, &final);
  size_t l = strnlen(r.text, sizeof r.text); if (l > text_cap) l = text_cap; memcpy(text, r.text, l);
  info[0] = r.is_speak; info[1] = final; info[2] = (int32_t)l; info[3] = (int32_t)r.ms_total; return k;
}
