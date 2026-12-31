// Speech models through sherpa-onnx: voice detection, recognition, speaker match and synthesis.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "c-api.h"

#define HZ 16000

struct path { char s[1024]; };
static const char *in(struct path *p, const char *dir, size_t dir_n, const char *file) {
    snprintf(p->s, sizeof p->s, "%.*s/%s", (int)dir_n, dir, file);
    return p->s;
}

static int32_t text_out(const char *s, uint8_t *out, size_t cap) {
    size_t n = s ? strlen(s) : 0;
    if (n > cap) n = cap;
    if (n) memcpy(out, s, n);
    return (int32_t)n;
}

// Voice detection. Feed windows of 512 samples.
uint64_t oh_vad_open(const char *dir, size_t dir_n) {
    struct path m;
    SherpaOnnxVadModelConfig c;
    memset(&c, 0, sizeof c);
    c.silero_vad.model = in(&m, dir, dir_n, "vad.onnx");
    c.silero_vad.threshold = 0.5f;
    c.silero_vad.min_silence_duration = 0.6f;
    c.silero_vad.min_speech_duration = 0.25f;
    c.silero_vad.max_speech_duration = 25;
    c.silero_vad.window_size = 512;
    c.sample_rate = HZ;
    c.num_threads = 1;
    c.provider = "cpu";
    return (uint64_t)SherpaOnnxCreateVoiceActivityDetector(&c, 40);
}
// True while somebody speaks.
bool oh_vad_feed(uint64_t h, const float *x, size_t n) {
    const SherpaOnnxVoiceActivityDetector *v = (const void *)h;
    SherpaOnnxVoiceActivityDetectorAcceptWaveform(v, x, (int32_t)n);
    return SherpaOnnxVoiceActivityDetectorDetected(v);
}
// Ends the phrase in course, at the end of a recording. The detector is not reusable afterwards.
void oh_vad_flush(uint64_t h) { SherpaOnnxVoiceActivityDetectorFlush((const void *)h); }
void oh_vad_close(uint64_t h) { SherpaOnnxDestroyVoiceActivityDetector((const void *)h); }
// A finished stretch of speech, as positions since the start. False when there is none.
bool oh_vad_next(uint64_t h, uint64_t *start, uint64_t *len) {
    const SherpaOnnxVoiceActivityDetector *v = (const void *)h;
    if (SherpaOnnxVoiceActivityDetectorEmpty(v)) return false;
    const SherpaOnnxSpeechSegment *s = SherpaOnnxVoiceActivityDetectorFront(v);
    *start = (uint64_t)s->start;
    *len = (uint64_t)s->n;
    SherpaOnnxDestroySpeechSegment(s);
    SherpaOnnxVoiceActivityDetectorPop(v);
    return true;
}

// Recognition of a whole phrase (Parakeet v3; the language is detected).
uint64_t oh_asr_open(const char *dir, size_t dir_n) {
    struct path e, d, j, t;
    SherpaOnnxOfflineRecognizerConfig c;
    memset(&c, 0, sizeof c);
    c.feat_config.sample_rate = HZ;
    c.feat_config.feature_dim = 80;
    c.model_config.transducer.encoder = in(&e, dir, dir_n, "asr/encoder.int8.onnx");
    c.model_config.transducer.decoder = in(&d, dir, dir_n, "asr/decoder.int8.onnx");
    c.model_config.transducer.joiner = in(&j, dir, dir_n, "asr/joiner.int8.onnx");
    c.model_config.tokens = in(&t, dir, dir_n, "asr/tokens.txt");
    c.model_config.model_type = "nemo_transducer";
    c.model_config.num_threads = 4;
    c.model_config.provider = "cpu";
    c.decoding_method = "greedy_search";
    return (uint64_t)SherpaOnnxCreateOfflineRecognizer(&c);
}
int32_t oh_asr_hear(uint64_t h, const float *x, size_t n, uint8_t *out, size_t cap) {
    const SherpaOnnxOfflineRecognizer *r = (const void *)h;
    const SherpaOnnxOfflineStream *s = SherpaOnnxCreateOfflineStream(r);
    SherpaOnnxAcceptWaveformOffline(s, HZ, x, (int32_t)n);
    SherpaOnnxDecodeOfflineStream(r, s);
    const SherpaOnnxOfflineRecognizerResult *t = SherpaOnnxGetOfflineStreamResult(s);
    int32_t k = text_out(t ? t->text : NULL, out, cap);
    if (t) SherpaOnnxDestroyOfflineRecognizerResult(t);
    SherpaOnnxDestroyOfflineStream(s);
    return k;
}

// Second opinion (Nemotron), for the phrases that Parakeet returns empty.
uint64_t oh_asr2_open(const char *dir, size_t dir_n) {
    struct path e, d, j, t;
    SherpaOnnxOnlineRecognizerConfig c;
    memset(&c, 0, sizeof c);
    c.feat_config.sample_rate = HZ;
    c.feat_config.feature_dim = 80;
    c.model_config.transducer.encoder = in(&e, dir, dir_n, "asr-second/encoder.int8.onnx");
    c.model_config.transducer.decoder = in(&d, dir, dir_n, "asr-second/decoder.int8.onnx");
    c.model_config.transducer.joiner = in(&j, dir, dir_n, "asr-second/joiner.int8.onnx");
    c.model_config.tokens = in(&t, dir, dir_n, "asr-second/tokens.txt");
    c.model_config.num_threads = 4;
    c.model_config.provider = "cpu";
    c.decoding_method = "greedy_search";
    return (uint64_t)SherpaOnnxCreateOnlineRecognizer(&c);
}
int32_t oh_asr2_hear(uint64_t h, const float *x, size_t n, uint8_t *out, size_t cap) {
    static const float silence[HZ];
    const SherpaOnnxOnlineRecognizer *r = (const void *)h;
    const SherpaOnnxOnlineStream *s = SherpaOnnxCreateOnlineStream(r);
    SherpaOnnxOnlineStreamSetOption(s, "language", "auto");
    SherpaOnnxOnlineStreamAcceptWaveform(s, HZ, x, (int32_t)n);
    SherpaOnnxOnlineStreamAcceptWaveform(s, HZ, silence, HZ);
    SherpaOnnxOnlineStreamInputFinished(s);
    while (SherpaOnnxIsOnlineStreamReady(r, s)) SherpaOnnxDecodeOnlineStream(r, s);
    const SherpaOnnxOnlineRecognizerResult *t = SherpaOnnxGetOnlineStreamResult(r, s);
    int32_t k = text_out(t ? t->text : NULL, out, cap);
    if (t) SherpaOnnxDestroyOnlineRecognizerResult(t);
    SherpaOnnxDestroyOnlineStream(s);
    return k;
}

// Who speaks: a unit-length embedding. Returns its size.
uint64_t oh_spk_open(const char *dir, size_t dir_n) {
    struct path m;
    SherpaOnnxSpeakerEmbeddingExtractorConfig c;
    memset(&c, 0, sizeof c);
    c.model = in(&m, dir, dir_n, "speaker.onnx");
    c.num_threads = 2;
    c.provider = "cpu";
    return (uint64_t)SherpaOnnxCreateSpeakerEmbeddingExtractor(&c);
}
int32_t oh_spk_embed(uint64_t h, const float *x, size_t n, float *out, size_t cap) {
    const SherpaOnnxSpeakerEmbeddingExtractor *e = (const void *)h;
    const SherpaOnnxOnlineStream *s = SherpaOnnxSpeakerEmbeddingExtractorCreateStream(e);
    SherpaOnnxOnlineStreamAcceptWaveform(s, HZ, x, (int32_t)n);
    SherpaOnnxOnlineStreamInputFinished(s);
    int32_t dim = 0;
    if (SherpaOnnxSpeakerEmbeddingExtractorIsReady(e, s)) {
        const float *v = SherpaOnnxSpeakerEmbeddingExtractorComputeEmbedding(e, s);
        dim = SherpaOnnxSpeakerEmbeddingExtractorDim(e);
        if (!v || (size_t)dim > cap) dim = 0;
        double sum = 0;
        for (int32_t i = 0; i < dim; i++) sum += (double)v[i] * v[i];
        double k = sum > 0 ? 1 / __builtin_sqrt(sum) : 0;
        for (int32_t i = 0; i < dim; i++) out[i] = (float)(v[i] * k);
        if (v) SherpaOnnxSpeakerEmbeddingExtractorDestroyEmbedding(v);
    }
    SherpaOnnxDestroyOnlineStream(s);
    return dim;
}

// Synthesis (Supertonic 3), 44.1 kHz mono.
uint64_t oh_tts_open(const char *dir, size_t dir_n) {
    struct path p[7];
    SherpaOnnxOfflineTtsConfig c;
    memset(&c, 0, sizeof c);
    SherpaOnnxOfflineTtsSupertonicModelConfig *s = &c.model.supertonic;
    s->duration_predictor = in(&p[0], dir, dir_n, "tts/duration_predictor.int8.onnx");
    s->text_encoder = in(&p[1], dir, dir_n, "tts/text_encoder.int8.onnx");
    s->vector_estimator = in(&p[2], dir, dir_n, "tts/vector_estimator.int8.onnx");
    s->vocoder = in(&p[3], dir, dir_n, "tts/vocoder.int8.onnx");
    s->tts_json = in(&p[4], dir, dir_n, "tts/tts.json");
    s->unicode_indexer = in(&p[5], dir, dir_n, "tts/unicode_indexer.bin");
    s->voice_style = in(&p[6], dir, dir_n, "tts/voice.bin");
    c.model.num_threads = 4;
    c.model.provider = "cpu";
    c.max_num_sentences = 1;
    return (uint64_t)SherpaOnnxCreateOfflineTts(&c);
}
int32_t oh_tts_say(uint64_t h, const char *text, size_t text_n, bool spanish, int32_t voice, float *out, size_t cap) {
    char line[2048];
    snprintf(line, sizeof line, "%.*s", (int)text_n, text);
    SherpaOnnxGenerationConfig g;
    memset(&g, 0, sizeof g);
    g.speed = 1.0f;
    g.sid = voice;
    g.silence_scale = 0.2f;
    g.num_steps = 5;
    g.extra = spanish ? "{\"lang\": \"es\"}" : "{\"lang\": \"en\"}";
    const SherpaOnnxGeneratedAudio *a =
        SherpaOnnxOfflineTtsGenerateWithConfig((const SherpaOnnxOfflineTts *)h, line, &g, NULL, NULL);
    if (!a) return -1;
    size_t n = (size_t)a->n < cap ? (size_t)a->n : cap;
    memcpy(out, a->samples, n * sizeof(float));
    SherpaOnnxDestroyOfflineTtsGeneratedAudio(a);
    return (int32_t)n;
}

// Only the owner of the file may read it.
void oh_private(const char *path, size_t n, bool folder) {
    char name[1024];
    snprintf(name, sizeof name, "%.*s", (int)n, path);
    if (chmod(name, folder ? 0700 : 0600)) perror(name);
}

// 16-bit mono WAV at 16 kHz or 48 kHz, for enrolment. Returns samples at 16 kHz, or -1.
int32_t oh_wav_read(const char *path, size_t path_n, float *out, size_t cap) {
    char name[1024];
    snprintf(name, sizeof name, "%.*s", (int)path_n, path);
    const SherpaOnnxWave *w = SherpaOnnxReadWave(name);
    if (!w) return -1;
    size_t n = 0;
    if (w->sample_rate == HZ) {
        for (; n < (size_t)w->num_samples && n < cap; n++) out[n] = w->samples[n];
    } else if (w->sample_rate > HZ) {
        const SherpaOnnxLinearResampler *r =
            SherpaOnnxCreateLinearResampler(w->sample_rate, HZ, 0.99f * 0.5f * HZ, 6);
        const SherpaOnnxResampleOut *o = SherpaOnnxLinearResamplerResample(r, w->samples, w->num_samples, 1);
        for (; n < (size_t)o->n && n < cap; n++) out[n] = o->samples[n];
        SherpaOnnxLinearResamplerResampleFree(o);
        SherpaOnnxDestroyLinearResampler(r);
    }
    SherpaOnnxFreeWave(w);
    return n ? (int32_t)n : -1;
}
