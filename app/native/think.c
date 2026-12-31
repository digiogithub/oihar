// The language model of MiniCPM-o through llama.cpp: reads text, writes text, one token at a time.
//
// Sequence 0 keeps the instructions, already read. A conversation is a copy of it in sequence 1, so
// starting again costs nothing. The model has recurrent layers: a conversation can only grow.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include "ggml-backend.h"
#include "llama.h"

#define LAYERS 64
#define BATCH 2048

struct think {
    struct llama_model *model;
    struct llama_context *ctx;
    const struct llama_vocab *vocab;
    struct llama_sampler *pick;
    struct llama_batch batch;
    int32_t base, used;
};

static void only_errors(enum ggml_log_level level, const char *text, void *unused) {
    (void)unused;
    if (level == GGML_LOG_LEVEL_ERROR) fputs(text, stderr);
}

void oh_think_close(uint64_t h) {
    struct think *t = (struct think *)h;
    if (!t) return;
    if (t->pick) llama_sampler_free(t->pick);
    if (t->ctx) {
        llama_batch_free(t->batch);
        llama_free(t->ctx);
    }
    if (t->model) llama_model_free(t->model);
    free(t);
}

// `ram_layers`: how many layers keep their experts in RAM. More layers, less graphics memory.
uint64_t oh_think_open(const char *dir, size_t dir_n, int32_t ram_layers, int32_t n_ctx) {
    static char name[LAYERS][64];
    static struct llama_model_tensor_buft_override place[LAYERS + 1];
    char path[1024];
    snprintf(path, sizeof path, "%.*s/omni/llm.gguf", (int)dir_n, dir);
    llama_log_set(only_errors, NULL);
    llama_backend_init();
    int n = ram_layers < 0 ? 0 : ram_layers > LAYERS ? LAYERS : ram_layers;
    for (int i = 0; i < n; i++) {
        snprintf(name[i], sizeof name[i], "blk\\.%d\\.ffn_(up|down|gate)_(ch|)exps", i);
        place[i] = (struct llama_model_tensor_buft_override){name[i], ggml_backend_cpu_buffer_type()};
    }
    place[n] = (struct llama_model_tensor_buft_override){NULL, NULL};
    struct think *t = calloc(1, sizeof *t);
    if (!t) return 0;
    struct llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 99;
    mp.tensor_buft_overrides = place;
    t->model = llama_model_load_from_file(path, mp);
    if (t->model) {
        struct llama_context_params cp = llama_context_default_params();
        cp.n_ctx = (uint32_t)n_ctx;
        cp.n_batch = BATCH;
        cp.n_seq_max = 2;
        cp.kv_unified = true;
        cp.n_threads = cp.n_threads_batch = 12;
        t->ctx = llama_init_from_model(t->model, cp);
    }
    if (!t->ctx) {
        fprintf(stderr, "oihar: the language model did not load from %s\n", path);
        oh_think_close((uint64_t)t);
        return 0;
    }
    t->vocab = llama_model_get_vocab(t->model);
    t->batch = llama_batch_init(BATCH, 0, 1);
    t->pick = llama_sampler_init_greedy();
    return (uint64_t)t;
}

static int32_t feed(struct think *t, const llama_token *tok, int32_t n, int32_t *pos, int32_t seq) {
    if (*pos + n > (int32_t)llama_n_ctx(t->ctx)) return -2;
    for (int32_t i = 0; i < n;) {
        int32_t k = n - i < BATCH ? n - i : BATCH;
        t->batch.n_tokens = k;
        for (int32_t j = 0; j < k; j++) {
            t->batch.token[j] = tok[i + j];
            t->batch.pos[j] = *pos + j;
            t->batch.n_seq_id[j] = 1;
            t->batch.seq_id[j][0] = seq;
            t->batch.logits[j] = i + j + 1 == n;
        }
        if (llama_decode(t->ctx, t->batch) != 0) return -1;
        *pos += k;
        i += k;
    }
    return *pos;
}

// Only text written by Oihar may contain markup. In anything else "<|im_end|>" is just letters.
static int32_t read_text(struct think *t, const char *text, size_t n, bool markup, int32_t *pos, int32_t seq) {
    if (n == 0) return *pos;
    int32_t cap = (int32_t)n + 8;
    llama_token *tok = malloc(sizeof *tok * (size_t)cap);
    if (!tok) return -1;
    int32_t k = llama_tokenize(t->vocab, text, (int32_t)n, tok, cap, false, markup);
    int32_t r = k < 0 ? -1 : k == 0 ? *pos : feed(t, tok, k, pos, seq);
    free(tok);
    return r;
}

// Reads the instructions. Returns how many tokens they take; < 0 is an error.
int32_t oh_think_learn(uint64_t h, const char *text, size_t n) {
    struct think *t = (struct think *)h;
    llama_memory_clear(llama_get_memory(t->ctx), true);
    t->base = 0;
    int32_t r = read_text(t, text, n, true, &t->base, 0);
    t->used = t->base;
    return r;
}

// Starts a conversation that only knows the instructions.
void oh_think_begin(uint64_t h) {
    struct think *t = (struct think *)h;
    llama_memory_t m = llama_get_memory(t->ctx);
    llama_memory_seq_rm(m, 1, -1, -1);
    llama_memory_seq_cp(m, 0, 1, -1, -1);
    t->used = t->base;
}

// Adds text to the conversation. Returns its length in tokens; < 0 is an error, and it must begin again.
int32_t oh_think_read(uint64_t h, const char *text, size_t n, bool markup) {
    struct think *t = (struct think *)h;
    return read_text(t, text, n, markup, &t->used, 1);
}

int32_t oh_hearing_encode(uint64_t h, const float *x, size_t n, const float **out, int32_t *width);

// Adds 16 kHz speech to the conversation, as the model hears it. Returns the length of the conversation,
// 0 when the sound could not be read (nothing was added), or < 0: it must begin again.
int32_t oh_think_hear(uint64_t h, uint64_t hearing, const float *x, size_t x_n) {
    struct think *t = (struct think *)h;
    const float *v = NULL;
    int32_t width = 0;
    int32_t n = oh_hearing_encode(hearing, x, x_n, &v, &width);
    if (n <= 0 || width != llama_model_n_embd_inp(t->model)) return 0;
    if (t->used + n > (int32_t)llama_n_ctx(t->ctx)) return -2;
    // Text needs one position for each token; vectors need one for each axis of the model.
    int32_t axes = (int32_t)llama_n_pos_per_embd(t->model);
    llama_pos *pos = malloc(sizeof *pos * BATCH * (size_t)axes);
    int32_t *count = malloc(sizeof *count * BATCH);
    llama_seq_id one = 1, **seq = malloc(sizeof *seq * BATCH);
    int32_t r = pos && count && seq ? 0 : -1;
    for (int32_t i = 0; r == 0 && i < n;) {
        int32_t k = n - i < BATCH ? n - i : BATCH;
        for (int32_t j = 0; j < k; j++) {
            for (int32_t a = 0; a < axes; a++) pos[a * k + j] = t->used + j;
            count[j] = 1;
            seq[j] = &one;
        }
        struct llama_batch b = {0};
        b.n_tokens = k;
        b.embd = (float *)v + (size_t)i * (size_t)width;
        b.pos = pos;
        b.n_seq_id = count;
        b.seq_id = seq;
        if (llama_decode(t->ctx, b) != 0) r = -1;
        t->used += k;
        i += k;
    }
    free(pos);
    free(count);
    free(seq);
    return r < 0 ? r : t->used;
}

// Writes the next piece. Returns its length in bytes, 0 at the end, < 0 on error. Pieces can cut a letter.
int32_t oh_think_write(uint64_t h, uint8_t *out, size_t cap) {
    struct think *t = (struct think *)h;
    llama_token k = llama_sampler_sample(t->pick, t->ctx, -1);
    if (llama_vocab_is_eog(t->vocab, k)) return 0;
    int32_t n = llama_token_to_piece(t->vocab, k, (char *)out, (int32_t)cap, 0, true);
    if (n < 0) return -1;
    int32_t r = feed(t, &k, 1, &t->used, 1);
    // A piece without text would look like the end.
    if (n == 0 && cap > 0) out[n++] = ' ';
    return r < 0 ? r : n;
}

int32_t oh_think_free(uint64_t h) {
    struct think *t = (struct think *)h;
    return (int32_t)llama_n_ctx(t->ctx) - t->used;
}

// A number that nobody can guess, below `below`.
uint32_t oh_dice(uint32_t below) {
    uint32_t v = 0;
    if (below == 0 || getrandom(&v, sizeof v, 0) != sizeof v) return UINT32_MAX;
    return v % below;
}
