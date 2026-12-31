// The audio encoder of MiniCPM-o: turns 16 kHz speech into the vectors that its language model reads.
// Compiled together with audition.cpp of llama.cpp-omni by build.sh, against the same ggml.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <vector>
#include "audition.h"
#include "omni-impl.h"

// audition.cpp shares a header with the vision part, which is not linked.
struct omni_logger_state vision_g_logger_state = {GGML_LOG_LEVEL_ERROR, omni_log_callback_default, NULL};

struct hearing {
    audition_ctx *ctx;
    std::vector<float> out;
};

extern "C" void oh_hearing_close(uint64_t h) {
    auto *e = (hearing *)h;
    if (!e) return;
    if (e->ctx) audition_free(e->ctx);
    delete e;
}

extern "C" uint64_t oh_hearing_open(const char *dir, size_t dir_n) {
    char path[1024];
    snprintf(path, sizeof path, "%.*s/omni/audio.gguf", (int)dir_n, dir);
    auto *e = new hearing{nullptr, {}};
    try {
        e->ctx = audition_init(path, audition_context_params{true, GGML_LOG_LEVEL_ERROR});
    } catch (const std::exception &x) {
        fprintf(stderr, "oihar: %s\n", x.what());
    }
    if (e->ctx) return (uint64_t)e;
    fprintf(stderr, "oihar: the audio encoder did not load from %s\n", path);
    oh_hearing_close((uint64_t)e);
    return 0;
}

// Returns how many vectors of *width numbers *out has; they last until the next call. < 0 is an error.
extern "C" int32_t oh_hearing_encode(uint64_t h, const float *x, size_t n, const float **out, int32_t *width) {
    auto *e = (hearing *)h;
    if (n == 0) return 0;
    try {
        // The encoder drops an unfinished second at the end.
        std::vector<float> whole(x, x + n);
        whole.resize((n + 15999) / 16000 * 16000, 0.0f);
        int k = audition_offline_encode_chunked(e->ctx, 8, whole.data(), whole.size(), e->out);
        *out = e->out.data();
        *width = audition_n_mmproj_embd(e->ctx);
        return k;
    } catch (const std::exception &x) {
        fprintf(stderr, "oihar: %s\n", x.what());
        return -1;
    }
}
