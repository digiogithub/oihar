#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "c-api.h"
static char *join(const char *d, const char *f) { size_t n = strlen(d) + strlen(f) + 2; char *p = malloc(n); snprintf(p, n, "%s/%s", d, f); return p; }
uint64_t oh_now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }
/* streaming ASR */
typedef struct { const SherpaOnnxOnlineRecognizer *r; const SherpaOnnxOnlineStream *s; } Asr;
uint64_t oh_asr_open(const char *d) {
  SherpaOnnxOnlineRecognizerConfig c; memset(&c, 0, sizeof c);
  c.feat_config.sample_rate = 16000; c.feat_config.feature_dim = 80;
  c.model_config.transducer.encoder = join(d, "encoder.int8.onnx");
  c.model_config.transducer.decoder = join(d, "decoder.int8.onnx");
  c.model_config.transducer.joiner = join(d, "joiner.int8.onnx");
  c.model_config.tokens = join(d, "tokens.txt");
  c.model_config.num_threads = 4; c.model_config.provider = "cpu"; c.decoding_method = "greedy_search";
  Asr *a = calloc(1, sizeof *a); a->r = SherpaOnnxCreateOnlineRecognizer(&c); if (!a->r) return 0;
  a->s = SherpaOnnxCreateOnlineStream(a->r); SherpaOnnxOnlineStreamSetOption(a->s, "language", "auto"); return (uint64_t)a;
}
int32_t oh_asr_feed(uint64_t h, int32_t rate, const float *x, size_t n, uint8_t *out, size_t cap) {
  Asr *a = (Asr *)h;
  if (n) SherpaOnnxOnlineStreamAcceptWaveform(a->s, rate, x, (int32_t)n); else SherpaOnnxOnlineStreamInputFinished(a->s);
  while (SherpaOnnxIsOnlineStreamReady(a->r, a->s)) SherpaOnnxDecodeOnlineStream(a->r, a->s);
  const SherpaOnnxOnlineRecognizerResult *r = SherpaOnnxGetOnlineStreamResult(a->r, a->s);
  size_t l = strlen(r->text); if (l > cap) l = cap; memcpy(out, r->text, l); SherpaOnnxDestroyOnlineRecognizerResult(r); return (int32_t)l;
}
void oh_asr_reset(uint64_t h) { Asr *a = (Asr *)h; SherpaOnnxDestroyOnlineStream(a->s); a->s = SherpaOnnxCreateOnlineStream(a->r); SherpaOnnxOnlineStreamSetOption(a->s, "language", "auto"); }
/* TTS */
uint64_t oh_tts_open(const char *d) {
  SherpaOnnxOfflineTtsConfig c; memset(&c, 0, sizeof c);
  SherpaOnnxOfflineTtsSupertonicModelConfig *s = &c.model.supertonic;
  s->duration_predictor = join(d, "duration_predictor.int8.onnx"); s->text_encoder = join(d, "text_encoder.int8.onnx");
  s->vector_estimator = join(d, "vector_estimator.int8.onnx"); s->vocoder = join(d, "vocoder.int8.onnx");
  s->tts_json = join(d, "tts.json"); s->unicode_indexer = join(d, "unicode_indexer.bin"); s->voice_style = join(d, "voice.bin");
  c.model.num_threads = 4; c.model.provider = "cpu"; c.max_num_sentences = 1; return (uint64_t)SherpaOnnxCreateOfflineTts(&c);
}
int32_t oh_tts_say(uint64_t h, const char *text, const char *lang, int32_t sid, float *out, size_t cap, int32_t *rate) {
  SherpaOnnxGenerationConfig g; memset(&g, 0, sizeof g); g.speed = 1.0f; g.sid = sid; g.silence_scale = 0.2f; g.num_steps = 5; char extra[32]; snprintf(extra, sizeof extra, "{\"lang\": \"%.2s\"}", lang); g.extra = extra;
  const SherpaOnnxGeneratedAudio *a = SherpaOnnxOfflineTtsGenerateWithConfig((const SherpaOnnxOfflineTts *)h, text, &g, NULL, NULL);
  if (!a) return -1; size_t n = (size_t)a->n < cap ? (size_t)a->n : cap; memcpy(out, a->samples, n * 4); *rate = a->sample_rate; SherpaOnnxDestroyOfflineTtsGeneratedAudio(a); return (int32_t)n;
}
/* speaker embedding */
uint64_t oh_spk_open(const char *m) { SherpaOnnxSpeakerEmbeddingExtractorConfig c; memset(&c, 0, sizeof c); c.model = m; c.num_threads = 2; c.provider = "cpu"; return (uint64_t)SherpaOnnxCreateSpeakerEmbeddingExtractor(&c); }
int32_t oh_spk_embed(uint64_t h, int32_t rate, const float *x, size_t n, float *out, size_t cap) {
  const SherpaOnnxSpeakerEmbeddingExtractor *e = (const void *)h; const SherpaOnnxOnlineStream *s = SherpaOnnxSpeakerEmbeddingExtractorCreateStream(e);
  SherpaOnnxOnlineStreamAcceptWaveform(s, rate, x, (int32_t)n); SherpaOnnxOnlineStreamInputFinished(s);
  const float *v = SherpaOnnxSpeakerEmbeddingExtractorComputeEmbedding(e, s); int32_t d = SherpaOnnxSpeakerEmbeddingExtractorDim(e);
  if ((size_t)d > cap) d = (int32_t)cap; memcpy(out, v, d * 4); SherpaOnnxSpeakerEmbeddingExtractorDestroyEmbedding(v); SherpaOnnxDestroyOnlineStream(s); return d;
}
void oh_sleep_ms(uint32_t ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000l }; nanosleep(&t, NULL); }
/* 44.1 kHz float -> 16 kHz int16: box low-pass, enough for a spike */
int32_t oh_to_16k(int32_t rate, const float *x, size_t n, int16_t *out, size_t cap) {
  double r = rate / 16000.0; size_t m = (size_t)(n / r); if (m > cap) m = cap;
  for (size_t i = 0; i < m; i++) { size_t a = (size_t)(i * r), b = (size_t)((i + 1) * r); if (b > n) b = n; if (b <= a) b = a + 1;
    double s = 0; for (size_t k = a; k < b; k++) s += x[k]; s /= (double)(b - a); if (s > 1) s = 1; if (s < -1) s = -1; out[i] = (int16_t)(s * 32767); }
  return (int32_t)m;
}
/* 16 kHz mono WAV, used as the reference voice of the omni model */
int32_t oh_wav_write(const char *path, const int16_t *x, size_t n) {
  FILE *f = fopen(path, "wb"); if (!f) return -1; uint32_t d = (uint32_t)n * 2, h[11] = { 0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00010001, 16000, 32000, 0x00100002, 0x61746164, d };
  int ok = fwrite(h, 4, 11, f) == 11 && fwrite(x, 2, n, f) == n; return fclose(f) || !ok ? -1 : 0;
}
