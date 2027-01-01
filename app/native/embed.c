// Turns a sentence into a list of numbers that says what it is about, through llama.cpp.
// Processor only: it takes a few milliseconds, and the graphics memory is for the language model.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "ggml-backend.h"
#include "llama.h"

#define LONGEST 512

struct embed {
    struct llama_model *model;
    struct llama_context *ctx;
};

void oh_embed_close(uint64_t h) {
    struct embed *e = (struct embed *)h;
    if (!e) return;
    if (e->ctx) llama_free(e->ctx);
    if (e->model) llama_model_free(e->model);
    free(e);
}

// 0 when `memory.gguf` is missing or cannot be read.
uint64_t oh_embed_open(const char *dir, size_t dir_n) {
    static ggml_backend_dev_t none[1] = {NULL};
    char path[1024];
    snprintf(path, sizeof path, "%.*s/memory.gguf", (int)dir_n, dir);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    llama_backend_init();
    struct embed *e = calloc(1, sizeof *e);
    if (!e) return 0;
    struct llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    mp.devices = none;
    e->model = llama_model_load_from_file(path, mp);
    if (e->model) {
        struct llama_context_params cp = llama_context_default_params();
        cp.n_ctx = cp.n_batch = cp.n_ubatch = LONGEST;
        cp.embeddings = true;
        cp.offload_kqv = false;
        cp.op_offload = false;
        cp.n_threads = cp.n_threads_batch = 4;
        e->ctx = llama_init_from_model(e->model, cp);
    }
    if (!e->ctx) {
        oh_embed_close((uint64_t)e);
        return 0;
    }
    return (uint64_t)e;
}

// Writes a vector of length 1. Returns how many numbers it has; <= 0 is an error.
int32_t oh_embed(uint64_t h, const char *text, size_t n, float *out, size_t cap) {
    struct embed *e = (struct embed *)h;
    int32_t width = e ? llama_model_n_embd(e->model) : 0;
    if (width <= 0 || (size_t)width > cap || n == 0) return 0;
    llama_token tok[LONGEST];
    if (n > LONGEST * 3) n = LONGEST * 3;
    int32_t k = llama_tokenize(llama_model_get_vocab(e->model), text, (int32_t)n, tok, LONGEST, true, false);
    if (k <= 0) return -1;
    llama_memory_t m = llama_get_memory(e->ctx);
    if (m) llama_memory_clear(m, true);
    if (llama_encode(e->ctx, llama_batch_get_one(tok, k)) != 0) return -1;
    const float *v = llama_get_embeddings_seq(e->ctx, 0);
    if (!v) return -1;
    float sum = 0;
    for (int32_t i = 0; i < width; i++) sum += v[i] * v[i];
    if (!(sum > 0)) return -1;
    sum = 1.0f / sqrtf(sum);
    for (int32_t i = 0; i < width; i++) out[i] = v[i] * sum;
    return width;
}
