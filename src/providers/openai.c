#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* OpenAI provider implementation */

typedef struct {
    const ex_config_t* cfg;
    char api_key[512];
    char model[128];
    char base_url[256];
} openai_ctx_t;

static void* openai_create(const ex_config_t* cfg) {
    openai_ctx_t* ctx = (openai_ctx_t*)calloc(1, sizeof(openai_ctx_t));
    if (!ctx) return NULL;
    ctx->cfg = cfg;

    const char* key = ex_config_get(cfg, "openai.api_key", NULL);
    if (key) strncpy(ctx->api_key, key, sizeof(ctx->api_key) - 1);

    const char* model = ex_config_get(cfg, "openai.model", "gpt-4o");
    strncpy(ctx->model, model, sizeof(ctx->model) - 1);

    const char* base = ex_config_get(cfg, "openai.base_url", "https://api.openai.com/v1");
    strncpy(ctx->base_url, base, sizeof(ctx->base_url) - 1);

    return ctx;
}

static void openai_destroy(void* p) {
    free(p);
}

static int openai_chat(void* p, const char* system_prompt, const char* messages_json,
                       char* out, size_t out_size,
                       int (*on_token)(const char* token, void* userdata),
                       void* userdata) {
    openai_ctx_t* ctx = (openai_ctx_t*)p;
    if (!ctx || !ctx->api_key[0]) {
        ex_log(EX_LOG_ERROR, "OpenAI: no API key configured");
        return EX_ERR_CONFIG;
    }

    /* Build request body */
    ex_string_t body = ex_string_create(4096);
    ex_string_append_cstr(&body, "{\n  \"model\": \"");
    ex_string_append_cstr(&body, ctx->model);
    ex_string_append_cstr(&body, "\",\n  \"messages\": [");

    if (system_prompt) {
        ex_string_append_cstr(&body,
            "\n    {\"role\": \"system\", \"content\": \"");
        /* Escape JSON */
        for (const char* c = system_prompt; *c; c++) {
            if (*c == '"' || *c == '\\') ex_string_append(&body, "\\", 1);
            ex_string_append(&body, c, 1);
        }
        ex_string_append_cstr(&body, "\"},");
    }

    if (messages_json) {
        ex_string_append_cstr(&body, "\n    ");
        ex_string_append_cstr(&body, messages_json);
    }

    ex_string_append_cstr(&body, "\n  ],\n  \"stream\": false\n}\n");

    /* Build curl command or use raw sockets - for now use a simple HTTP request via pipe */
    /* We'll write a minimal HTTP client later; for now log what we'd send */
    ex_log(EX_LOG_INFO, "OpenAI request: model=%s, body=%zu bytes", ctx->model, body.len);

    /* Simple pipe-based HTTP client using curl (if available) */
    char cmd[8192];
    int n = snprintf(cmd, sizeof(cmd),
        "curl -s -X POST \"%s/chat/completions\" "
        "-H \"Content-Type: application/json\" "
        "-H \"Authorization: Bearer %s\" "
        "-d '%s' 2>/dev/null",
        ctx->base_url, ctx->api_key, body.data);

    ex_string_free(&body);
    if (n >= (int)sizeof(cmd)) return EX_ERR_MEMORY;

    FILE* fp = popen(cmd, "r");
    if (!fp) return EX_ERR_IO;

    /* Read response */
    char resp[65536];
    size_t resp_len = fread(resp, 1, sizeof(resp) - 1, fp);
    int status = pclose(fp);
    if (status != 0) {
        ex_log(EX_LOG_ERROR, "OpenAI: curl failed with status %d", status);
        return EX_ERR_PROVIDER;
    }
    resp[resp_len] = '\0';

    /* Parse JSON response to extract content */
    ex_log(EX_LOG_DEBUG, "OpenAI response: %s", resp);

    ex_json_t* jr = ex_json_parse(resp, resp_len);
    if (!jr) {
        ex_log(EX_LOG_ERROR, "OpenAI: failed to parse response JSON");
        return EX_ERR_PROVIDER;
    }

    /* Navigate: choices[0].message.content */
    const char* content = NULL;
    if (jr->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < jr->object.count; i++) {
            if (strcmp(jr->object.keys[i].data, "choices") == 0 &&
                jr->object.values[i]->type == EX_JSON_ARRAY &&
                jr->object.values[i]->array.count > 0) {
                ex_json_t* choice = jr->object.values[i]->array.items[0];
                if (choice->type == EX_JSON_OBJECT) {
                    for (size_t j = 0; j < choice->object.count; j++) {
                        if (strcmp(choice->object.keys[j].data, "message") == 0 &&
                            choice->object.values[j]->type == EX_JSON_OBJECT) {
                            ex_json_t* msg = choice->object.values[j];
                            for (size_t k = 0; k < msg->object.count; k++) {
                                if (strcmp(msg->object.keys[k].data, "content") == 0 &&
                                    msg->object.values[k]->type == EX_JSON_STRING) {
                                    content = msg->object.values[k]->s.data;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (content) {
        strncpy(out, content, out_size - 1);
        out[out_size - 1] = '\0';
    } else {
        strncpy(out, resp, out_size - 1);
        out[out_size - 1] = '\0';
    }

    ex_json_free(jr);
    return EX_OK;
}

static int openai_list_models(void* p, char* out, size_t out_size) {
    (void)p;
    strncpy(out, "gpt-4o,gpt-4o-mini,gpt-4-turbo,gpt-3.5-turbo", out_size - 1);
    return EX_OK;
}

static const ex_provider_iface_t openai_iface = {
    .name = "openai",
    .create = openai_create,
    .destroy = openai_destroy,
    .chat = openai_chat,
    .list_models = openai_list_models,
};

int ex_provider_openai_register(ex_provider_registry_t* reg) {
    return ex_provider_registry_register(reg, &openai_iface);
}
