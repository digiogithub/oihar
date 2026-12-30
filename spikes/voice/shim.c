#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdatomic.h>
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
  a->s = SherpaOnnxCreateOnlineStream(a->r); SherpaOnnxOnlineStreamSetOption(a->s, "language", "es"); return (uint64_t)a;
}
int32_t oh_asr_feed(uint64_t h, int32_t rate, const float *x, size_t n, uint8_t *out, size_t cap) {
  Asr *a = (Asr *)h;
  if (n) SherpaOnnxOnlineStreamAcceptWaveform(a->s, rate, x, (int32_t)n); else SherpaOnnxOnlineStreamInputFinished(a->s);
  while (SherpaOnnxIsOnlineStreamReady(a->r, a->s)) SherpaOnnxDecodeOnlineStream(a->r, a->s);
  const SherpaOnnxOnlineRecognizerResult *r = SherpaOnnxGetOnlineStreamResult(a->r, a->s);
  size_t l = strlen(r->text); if (l > cap) l = cap; memcpy(out, r->text, l); SherpaOnnxDestroyOnlineRecognizerResult(r); return (int32_t)l;
}
void oh_asr_reset(uint64_t h) { Asr *a = (Asr *)h; SherpaOnnxDestroyOnlineStream(a->s); a->s = SherpaOnnxCreateOnlineStream(a->r); SherpaOnnxOnlineStreamSetOption(a->s, "language", "es"); }
/* TTS */
uint64_t oh_tts_open(const char *d) {
  SherpaOnnxOfflineTtsConfig c; memset(&c, 0, sizeof c);
  SherpaOnnxOfflineTtsSupertonicModelConfig *s = &c.model.supertonic;
  s->duration_predictor = join(d, "duration_predictor.int8.onnx"); s->text_encoder = join(d, "text_encoder.int8.onnx");
  s->vector_estimator = join(d, "vector_estimator.int8.onnx"); s->vocoder = join(d, "vocoder.int8.onnx");
  s->tts_json = join(d, "tts.json"); s->unicode_indexer = join(d, "unicode_indexer.bin"); s->voice_style = join(d, "voice.bin");
  c.model.num_threads = 4; c.model.provider = "cpu"; c.max_num_sentences = 1; return (uint64_t)SherpaOnnxCreateOfflineTts(&c);
}
int32_t oh_tts_say(uint64_t h, const char *text, int32_t sid, float *out, size_t cap, int32_t *rate) {
  SherpaOnnxGenerationConfig g; memset(&g, 0, sizeof g); g.speed = 1.0f; g.sid = sid; g.silence_scale = 0.2f; g.num_steps = 5; g.extra = "{\"lang\": \"es\"}";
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
/* PipeWire capture: RT callback -> lock-free ring -> Blood polls */
#define RING (1u << 20)
static float ring[RING]; static _Atomic uint32_t head, tail; static struct pw_stream *st;
static void on_process(void *u) {
  struct pw_buffer *b = pw_stream_dequeue_buffer(st); if (!b) return; struct spa_data *d = &b->buffer->datas[0];
  if (d->data) { const float *x = SPA_PTROFF(d->data, d->chunk->offset, float); uint32_t n = d->chunk->size / 4, h = atomic_load(&head);
    for (uint32_t i = 0; i < n; i++) ring[(h + i) % RING] = x[i]; atomic_store(&head, h + n); }
  pw_stream_queue_buffer(st, b);
}
static const struct pw_stream_events ev = { PW_VERSION_STREAM_EVENTS, .process = on_process };
int32_t oh_cap_start(const char *target) {
  pw_init(NULL, NULL); struct pw_thread_loop *l = pw_thread_loop_new("oihar", NULL); pw_thread_loop_lock(l);
  st = pw_stream_new_simple(pw_thread_loop_get_loop(l), "oihar-lab", pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_TARGET_OBJECT, target, PW_KEY_STREAM_CAPTURE_SINK, "true", PW_KEY_NODE_DONT_RECONNECT, "true", NULL), &ev, NULL);
  uint8_t buf[1024]; struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof buf);
  const struct spa_pod *p[1] = { spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32, .rate = 16000, .channels = 1)) };
  int r = pw_stream_connect(st, PW_DIRECTION_INPUT, PW_ID_ANY, PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS, p, 1);
  pw_thread_loop_unlock(l); pw_thread_loop_start(l); return r;
}
int32_t oh_cap_read(float *out, size_t cap) { uint32_t h = atomic_load(&head), t = atomic_load(&tail), n = h - t; if (n > cap) n = (uint32_t)cap; for (uint32_t i = 0; i < n; i++) out[i] = ring[(t + i) % RING]; atomic_store(&tail, t + n); return (int32_t)n; }
void oh_sleep_ms(uint32_t ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000l }; nanosleep(&t, NULL); }
