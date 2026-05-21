#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct {
    char api_key[512];
    char model[128];
} anthropic_ctx_t;

static void* anthropic_create(const ex_config_t* cfg) {
    anthropic_ctx_t* ctx = calloc(1, sizeof(anthropic_ctx_t));
    if (!ctx) return NULL;
    const char* key = ex_config_get(cfg, "anthropic.api_key", NULL);
    if (key) strncpy(ctx->api_key, key, sizeof(ctx->api_key) - 1);
    const char* m = ex_config_get(cfg, "anthropic.model", "claude-3-5-sonnet-20241022");
    strncpy(ctx->model, m, sizeof(ctx->model) - 1);
    return ctx;
}

static void anthropic_destroy(void* p) { free(p); }

static int anthropic_chat(void* p, const char* system, const char* msgs,
                          char* out, size_t out_size,
                          int (*on_token)(const char*, void*), void* ud) {
    (void)on_token; (void)ud;
    anthropic_ctx_t* ctx = p;
    if (!ctx || !ctx->api_key[0]) return EX_ERR_CONFIG;

    char cmd[8192];
    snprintf(cmd, sizeof(cmd),
        "curl -s -X POST \"https://api.anthropic.com/v1/messages\" "
        "-H \"Content-Type: application/json\" "
        "-H \"x-api-key: %s\" "
        "-H \"anthropic-version: 2023-06-01\" "
        "-d '{\"model\":\"%s\",\"messages\":[{\"role\":\"user\",\"content\":\"%s\"}],"
        "\"max_tokens\":1024}' 2>/dev/null",
        ctx->api_key, ctx->model, msgs ? msgs : "hello");

    FILE* fp = popen(cmd, "r");
    if (!fp) return EX_ERR_IO;
    size_t n = fread(out, 1, out_size - 1, fp);
    out[n] = '\0';
    pclose(fp);
    return EX_OK;
}

static int anthropic_list_models(void* p, char* out, size_t sz) {
    (void)p;
    strncpy(out, "claude-3-5-sonnet-20241022,claude-3-opus,claude-3-haiku", sz - 1);
    return EX_OK;
}

static const ex_provider_iface_t anthropic_iface = {
    .name = "anthropic",
    .create = anthropic_create,
    .destroy = anthropic_destroy,
    .chat = anthropic_chat,
    .list_models = anthropic_list_models,
};

int ex_provider_anthropic_register(ex_provider_registry_t* reg) {
    return ex_provider_registry_register(reg, &anthropic_iface);
}
