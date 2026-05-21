#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct {
    char base_url[256];
    char model[128];
} ollama_ctx_t;

static void* ollama_create(const ex_config_t* cfg) {
    ollama_ctx_t* ctx = calloc(1, sizeof(ollama_ctx_t));
    if (!ctx) return NULL;
    const char* u = ex_config_get(cfg, "ollama.base_url", "http://localhost:11434");
    strncpy(ctx->base_url, u, sizeof(ctx->base_url) - 1);
    const char* m = ex_config_get(cfg, "ollama.model", "llama3.2");
    strncpy(ctx->model, m, sizeof(ctx->model) - 1);
    return ctx;
}

static void ollama_destroy(void* p) { free(p); }

static int ollama_chat(void* p, const char* system, const char* msgs,
                       char* out, size_t out_size,
                       int (*on_token)(const char*, void*), void* ud) {
    (void)on_token; (void)ud;
    ollama_ctx_t* ctx = p;
    if (!ctx) return EX_ERR_INVALID;

    char cmd[8192];
    snprintf(cmd, sizeof(cmd),
        "curl -s -X POST \"%s/api/chat\" "
        "-H \"Content-Type: application/json\" "
        "-d '{\"model\":\"%s\",\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}],"
        "\"stream\":false}' 2>/dev/null",
        ctx->base_url, ctx->model, msgs ? msgs : "hello");

    FILE* fp = popen(cmd, "r");
    if (!fp) return EX_ERR_IO;
    size_t n = fread(out, 1, out_size - 1, fp);
    out[n] = '\0';
    pclose(fp);

    /* Try to parse message.content from Ollama response */
    ex_json_t* j = ex_json_parse(out, n);
    if (j && j->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < j->object.count; i++) {
            if (strcmp(j->object.keys[i].data, "message") == 0 &&
                j->object.values[i]->type == EX_JSON_OBJECT) {
                ex_json_t* msg = j->object.values[i];
                for (size_t k = 0; k < msg->object.count; k++) {
                    if (strcmp(msg->object.keys[k].data, "content") == 0 &&
                        msg->object.values[k]->type == EX_JSON_STRING) {
                        strncpy(out, msg->object.values[k]->s.data, out_size - 1);
                        out[out_size - 1] = '\0';
                    }
                }
            }
        }
    }
    ex_json_free(j);
    return EX_OK;
}

static int ollama_list_models(void* p, char* out, size_t sz) {
    (void)p;
    strncpy(out, "See: curl http://localhost:11434/api/tags", sz - 1);
    return EX_OK;
}

static const ex_provider_iface_t ollama_iface = {
    .name = "ollama",
    .create = ollama_create,
    .destroy = ollama_destroy,
    .chat = ollama_chat,
    .list_models = ollama_list_models,
};

int ex_provider_ollama_register(ex_provider_registry_t* reg) {
    return ex_provider_registry_register(reg, &ollama_iface);
}
