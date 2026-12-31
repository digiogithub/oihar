// PipeWire: microphone, what the loudspeakers play, and our own voice.
//
// The real-time callbacks only move samples between PipeWire and lock-free rings. The voice
// task reads the microphone through oh_audio_read, which cancels the echo on the way.
#include <math.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define IN_RING (1u << 17)   // 8 s at 16 kHz
#define OUT_RING (1u << 22)  // 95 s at 44.1 kHz
#define FRAME 160u
#define VOICE_RATE 44100

void *oh_apm_new(int echo, int noise);
void oh_apm_free(void *h);
int oh_apm_frame(void *h, float *near, const float *far);

struct ring {
    float *x;
    uint32_t size;
    _Atomic uint32_t head, tail;
};

static struct {
    struct pw_thread_loop *loop;
    struct pw_stream *mic, *far, *out;
    struct ring near_ring, far_ring, voice;
    _Atomic bool drop;     // empty the voice ring at the next callback
    _Atomic float gain;    // what the voice should fade to
    float now_gain;
    void *apm;
} a;

// Two tasks use this file. The real-time callbacks never take the lock.
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t count(struct ring *r) { return atomic_load(&r->head) - atomic_load(&r->tail); }

static void put(struct ring *r, const float *x, uint32_t n) {
    uint32_t h = atomic_load_explicit(&r->head, memory_order_relaxed), room = r->size - count(r);
    if (n > room) n = room;
    for (uint32_t i = 0; i < n; i++) r->x[(h + i) % r->size] = x[i];
    atomic_store_explicit(&r->head, h + n, memory_order_release);
}

static uint32_t take(struct ring *r, float *x, uint32_t n) {
    uint32_t t = atomic_load_explicit(&r->tail, memory_order_relaxed), have = count(r);
    if (n > have) n = have;
    for (uint32_t i = 0; i < n; i++) x[i] = r->x[(t + i) % r->size];
    atomic_store_explicit(&r->tail, t + n, memory_order_release);
    return n;
}

static void capture(struct pw_stream *s, struct ring *r) {
    struct pw_buffer *b = pw_stream_dequeue_buffer(s);
    if (!b) return;
    struct spa_data *d = &b->buffer->datas[0];
    if (d->data) put(r, SPA_PTROFF(d->data, d->chunk->offset, float), d->chunk->size / sizeof(float));
    pw_stream_queue_buffer(s, b);
}
static void on_mic(void *u) { (void)u; capture(a.mic, &a.near_ring); }
static void on_far(void *u) { (void)u; capture(a.far, &a.far_ring); }

static void on_out(void *u) {
    (void)u;
    struct pw_buffer *b = pw_stream_dequeue_buffer(a.out);
    if (!b) return;
    struct spa_data *d = &b->buffer->datas[0];
    if (d->data) {
        float *x = d->data;
        uint32_t n = d->maxsize / sizeof(float);
        if (b->requested && b->requested < n) n = (uint32_t)b->requested;
        if (atomic_exchange(&a.drop, false)) atomic_store(&a.voice.tail, atomic_load(&a.voice.head));
        uint32_t k = take(&a.voice, x, n);
        float goal = atomic_load(&a.gain);
        for (uint32_t i = 0; i < k; i++) {
            a.now_gain += (goal - a.now_gain) * 0.002f; // about 10 ms, so that it never clicks
            x[i] *= a.now_gain;
        }
        if (k == 0) a.now_gain = goal;
        memset(x + k, 0, (n - k) * sizeof(float));
        d->chunk->offset = 0;
        d->chunk->stride = sizeof(float);
        d->chunk->size = n * sizeof(float);
    }
    pw_stream_queue_buffer(a.out, b);
}

static const struct pw_stream_events mic_events = {PW_VERSION_STREAM_EVENTS, .process = on_mic};
static const struct pw_stream_events far_events = {PW_VERSION_STREAM_EVENTS, .process = on_far};
static const struct pw_stream_events out_events = {PW_VERSION_STREAM_EVENTS, .process = on_out};

static struct pw_stream *stream(const char *name, const char *target, bool playback, bool monitor, int rate,
                                const struct pw_stream_events *ev) {
    struct pw_properties *p = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY,
                                                playback ? "Playback" : "Capture", PW_KEY_NODE_NAME, name, NULL);
    if (target && *target) pw_properties_set(p, PW_KEY_TARGET_OBJECT, target);
    if (monitor) pw_properties_set(p, PW_KEY_STREAM_CAPTURE_SINK, "true");
    struct pw_stream *s = pw_stream_new_simple(pw_thread_loop_get_loop(a.loop), name, p, ev, NULL);
    if (!s) return NULL;
    uint8_t buf[1024];
    struct spa_pod_builder b = SPA_POD_BUILDER_INIT(buf, sizeof buf);
    const struct spa_pod *f = spa_format_audio_raw_build(
        &b, SPA_PARAM_EnumFormat,
        &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32, .rate = (uint32_t)rate, .channels = 1));
    int r = pw_stream_connect(s, playback ? PW_DIRECTION_OUTPUT : PW_DIRECTION_INPUT, PW_ID_ANY,
                              PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS,
                              &f, 1);
    if (r < 0) {
        pw_stream_destroy(s);
        return NULL;
    }
    return s;
}

static bool ring_new(struct ring *r, uint32_t size) {
    r->x = calloc(size, sizeof(float));
    r->size = size;
    atomic_store(&r->head, 0);
    atomic_store(&r->tail, 0);
    return r->x != NULL;
}

static void stop(void) {
    if (!a.loop) return;
    pw_thread_loop_stop(a.loop);
    if (a.mic) pw_stream_destroy(a.mic);
    if (a.far) pw_stream_destroy(a.far);
    if (a.out) pw_stream_destroy(a.out);
    pw_thread_loop_destroy(a.loop);
    if (a.apm) oh_apm_free(a.apm);
    free(a.near_ring.x);
    free(a.far_ring.x);
    free(a.voice.x);
    memset(&a, 0, sizeof a);
}

static int32_t start(const char *mic_name, size_t mic_n, const char *speaker_name, size_t speaker_n) {
    if (a.loop) return 0;
    char mic[256], speaker[256];
    snprintf(mic, sizeof mic, "%.*s", (int)mic_n, mic_name);
    snprintf(speaker, sizeof speaker, "%.*s", (int)speaker_n, speaker_name);
    pw_init(NULL, NULL);
    a.now_gain = 1;
    atomic_store(&a.gain, 1.0f);
    a.loop = pw_thread_loop_new("oihar-audio", NULL);
    a.apm = oh_apm_new(1, 0);
    if (!a.loop || !a.apm || !ring_new(&a.near_ring, IN_RING) || !ring_new(&a.far_ring, IN_RING) ||
        !ring_new(&a.voice, OUT_RING)) {
        stop();
        return -1;
    }
    pw_thread_loop_lock(a.loop);
    int r = pw_thread_loop_start(a.loop);
    if (r == 0) {
        a.mic = stream("oihar-ears", mic, false, false, 16000, &mic_events);
        a.far = stream("oihar-echo", speaker, false, true, 16000, &far_events);
        a.out = stream("oihar-voice", speaker, true, false, VOICE_RATE, &out_events);
    }
    pw_thread_loop_unlock(a.loop);
    if (r || !a.mic || !a.far || !a.out) {
        stop();
        return -2;
    }
    return 0;
}

// Empty names mean the default devices of the session.
int32_t oh_audio_start(const char *mic, size_t mic_n, const char *speaker, size_t speaker_n) {
    pthread_mutex_lock(&lock);
    int32_t r = start(mic, mic_n, speaker, speaker_n);
    pthread_mutex_unlock(&lock);
    return r;
}
void oh_audio_stop(void) {
    pthread_mutex_lock(&lock);
    stop();
    pthread_mutex_unlock(&lock);
}
void oh_audio_rest(uint32_t ms) {
    struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000};
    nanosleep(&t, NULL);
}

// Microphone without echo, 16 kHz mono, in whole frames of 10 ms. Returns the sample count.
int32_t oh_audio_read(float *out, size_t cap) {
    if (!a.loop) return -1;
    uint32_t n = 0, near = count(&a.near_ring), far = count(&a.far_ring);
    // Both rings fill at the same pace. A far side that lags behind by more than 100 ms is stale.
    if (far > near + 1600) atomic_fetch_add(&a.far_ring.tail, far - near);
    while (n + FRAME <= cap && count(&a.near_ring) >= FRAME) {
        float f[FRAME] = {0};
        take(&a.near_ring, out + n, FRAME);
        if (count(&a.far_ring) >= FRAME) take(&a.far_ring, f, FRAME);
        oh_apm_frame(a.apm, out + n, f);
        n += FRAME;
    }
    return (int32_t)n;
}

// Queues our voice, 44.1 kHz mono.
void oh_audio_say(const float *x, size_t n) {
    pthread_mutex_lock(&lock);
    if (a.loop) put(&a.voice, x, (uint32_t)n);
    pthread_mutex_unlock(&lock);
}
void oh_audio_hush(void) { atomic_store(&a.drop, true); }
void oh_audio_gain(float g) { atomic_store(&a.gain, g); }
// Milliseconds of our voice that are still to be heard.
int32_t oh_audio_left(void) {
    pthread_mutex_lock(&lock);
    int32_t ms = a.loop && !atomic_load(&a.drop) ? (int32_t)((uint64_t)count(&a.voice) * 1000 / VOICE_RATE) : 0;
    pthread_mutex_unlock(&lock);
    return ms;
}
