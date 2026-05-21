/*
 * nvidia.c — NVIDIA NIM AI provider
 *
 * Uses libcurl directly (not popen/curl CLI) for robustness.
 * Supports the extended chat interface with tool calling.
 * License: MIT
 */

#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <curl/curl.h>

/* Curl write callback */
struct nv_buf {
    char* data;
    size_t len;
    size_t cap;
};

static size_t nv_write_cb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    struct nv_buf* buf = (struct nv_buf*)userdata;
    size_t total = size * nmemb;
    size_t needed = buf->len + total + 1;
    if (needed > buf->cap) {
        size_t new_cap = buf->cap ? buf->cap * 2 : 32768;
        while (new_cap < needed) new_cap *= 2;
        char* new_data = (char*)realloc(buf->data, new_cap);
        if (!new_data) return 0;
        buf->data = new_data;
        buf->cap = new_cap;
    }
    memcpy(buf->data + buf->len, ptr, total);
    buf->len += total;
    buf->data[buf->len] = '\0';
    return total;
}

/* Provider context */
typedef struct {
    char api_key[1024];
    char model[256];
    char base_url[512];
} nvidia_ctx_t;

static void* nvidia_create(const ex_config_t* cfg) {
    nvidia_ctx_t* ctx = (nvidia_ctx_t*)calloc(1, sizeof(nvidia_ctx_t));
    if (!ctx) return NULL;

    const char* key = ex_config_get(cfg, "nvidia.api_key", NULL);
    if (!key) key = getenv("NVIDIA_API_KEY");
    if (key) strncpy(ctx->api_key, key, sizeof(ctx->api_key) - 1);

    const char* model = ex_config_get(cfg, "nvidia.model", "meta/llama-3.1-8b-instruct");
    strncpy(ctx->model, model, sizeof(ctx->model) - 1);

    const char* base = ex_config_get(cfg, "nvidia.base_url",
                                     "https://integrate.api.nvidia.com/v1");
    strncpy(ctx->base_url, base, sizeof(ctx->base_url) - 1);

    return ctx;
}

static void nvidia_destroy(void* p) {
    free(p);
}

/* JSON-escape a string into an ex_string_t */
static void json_esc(ex_string_t* out, const char* str) {
    for (const char* p = str; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            ex_string_append(out, "\\", 1);
            ex_string_append(out, (const char*)&c, 1);
        } else if (c == '\n') {
            ex_string_append(out, "\\n", 2);
        } else if (c == '\r') {
            ex_string_append(out, "\\r", 2);
        } else if (c == '\t') {
            ex_string_append(out, "\\t", 2);
        } else if (c < 0x20) {
            char hex[8];
            snprintf(hex, sizeof(hex), "\\u%04x", c);
            ex_string_append(out, hex, strlen(hex));
        } else {
            ex_string_append(out, (const char*)&c, 1);
        }
    }
}

/*
 * Check if a parsed JSON response contains tool_calls in choices[0].message.
 * Returns 1 if tool_calls present, 0 otherwise.
 */
static int response_has_tool_calls(const ex_json_t* jr) {
    if (!jr || jr->type != EX_JSON_OBJECT) return 0;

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
                            if (strcmp(msg->object.keys[k].data, "tool_calls") == 0) {
                                return 1;
                            }
                        }
                    }
                }
            }
        }
    }
    return 0;
}

/*
 * Extract content from choices[0].message.content.
 * Returns pointer to content string (borrowed from jr), or NULL.
 */
static const char* response_extract_content(const ex_json_t* jr) {
    if (!jr || jr->type != EX_JSON_OBJECT) return NULL;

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
                                return msg->object.values[k]->s.data;
                            }
                        }
                    }
                }
            }
        }
    }
    return NULL;
}

/* Shared implementation for both nvidia_chat and nvidia_chat_ext */
static int nvidia_chat_internal(void* p, const char* system_prompt,
                                 const char* messages_json,
                                 const char* tools_json,
                                 char* out, size_t out_size,
                                 int (*on_token)(const char* token, void* userdata),
                                 void* userdata) {
    nvidia_ctx_t* ctx = (nvidia_ctx_t*)p;
    (void)on_token;
    (void)userdata;

    if (!ctx || !ctx->api_key[0]) {
        ex_log(EX_LOG_ERROR, "NVIDIA: no API key");
        return EX_ERR_CONFIG;
    }

    /* Build JSON request body */
    ex_string_t body = ex_string_create(4096);
    ex_string_append_cstr(&body, "{\"model\":\"");
    json_esc(&body, ctx->model);
    ex_string_append_cstr(&body, "\",\"messages\":[");

    int has_messages = 0;
    if (system_prompt) {
        ex_string_append_cstr(&body, "{\"role\":\"system\",\"content\":\"");
        json_esc(&body, system_prompt);
        ex_string_append_cstr(&body, "\"}");
        has_messages = 1;
    }

    if (messages_json) {
        /* Strip outer brackets if present */
        const char* s = messages_json;
        const char* e = s + strlen(s);
        while (*s == '[' || *s == ' ' || *s == '\n' || *s == '\r') s++;
        while (e > s && (*(e-1) == ']' || *(e-1) == ' ' || *(e-1) == '\n' || *(e-1) == '\r')) e--;
        if (s < e) {
            if (has_messages) ex_string_append_cstr(&body, ",");
            ex_string_append(&body, s, (size_t)(e - s));
            has_messages = 1;
        }
    }

    ex_string_append_cstr(&body, "],\"stream\":false,\"temperature\":0.7");

    /* Add tools if provided */
    if (tools_json && tools_json[0]) {
        ex_string_append_cstr(&body, ",\"tools\":");
        /* tools_json is already proper JSON — embed it directly */
        ex_string_append_cstr(&body, tools_json);
    }

    ex_string_append_cstr(&body, "}");

    ex_log(EX_LOG_INFO, "NVIDIA: model=%s, body=%zu bytes, tools=%s",
           ctx->model, body.len, tools_json ? "yes" : "no");

    /* Debug: log the body around the error position for troubleshooting */
    if (body.len > 660) {
        char snippet[200];
        size_t start = (body.len > 700) ? 660 : 0;
        size_t snplen = body.len - start;
        if (snplen > sizeof(snippet) - 1) snplen = sizeof(snippet) - 1;
        memcpy(snippet, body.data + start, snplen);
        snippet[snplen] = '\0';
        ex_log(EX_LOG_DEBUG, "NVIDIA: body[%zu..%zu]: %s", start, start + snplen, snippet);
    }

    /* Make HTTP request via libcurl */
    char url[1024];
    snprintf(url, sizeof(url), "%s/chat/completions", ctx->base_url);

    CURL* curl = curl_easy_init();
    if (!curl) {
        ex_string_free(&body);
        return EX_ERR_MEMORY;
    }

    struct curl_slist* headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    char auth[1152];
    snprintf(auth, sizeof(auth), "Authorization: Bearer %s", ctx->api_key);
    headers = curl_slist_append(headers, auth);

    struct nv_buf resp = {0};

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.len);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, nv_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    ex_string_free(&body);

    if (res != CURLE_OK || !resp.data) {
        ex_log(EX_LOG_ERROR, "NVIDIA: curl error: %s", curl_easy_strerror(res));
        free(resp.data);
        return EX_ERR_PROVIDER;
    }

    /* Parse the response */
    ex_json_t* jr = ex_json_parse(resp.data, resp.len);

    /* Check for API error */
    bool has_error = false;
    if (jr && jr->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < jr->object.count; i++) {
            if (strcmp(jr->object.keys[i].data, "error") == 0) {
                ex_string_t err = ex_json_stringify(jr->object.values[i]);
                ex_log(EX_LOG_ERROR, "NVIDIA API error: %s", err.data);
                strncpy(out, err.data, out_size - 1);
                out[out_size - 1] = '\0';
                ex_string_free(&err);
                has_error = true;
                break;
            }
        }
    }

    if (has_error) {
        ex_json_free(jr);
        free(resp.data);
        return EX_ERR_PROVIDER;
    }

    if (!jr) {
        /* Couldn't parse JSON — return raw response */
        strncpy(out, resp.data, out_size - 1);
        out[out_size - 1] = '\0';
        free(resp.data);
        return EX_OK;
    }

    /* Decision: does the response contain tool_calls? */
    if (response_has_tool_calls(jr)) {
        /* Return the full raw response so the caller can parse tool_calls */
        strncpy(out, resp.data, out_size - 1);
        out[out_size - 1] = '\0';
        ex_log(EX_LOG_INFO, "NVIDIA: response contains tool_calls (%zu bytes)",
               strlen(out));
    } else {
        /* Extract text content */
        const char* content = response_extract_content(jr);
        if (content) {
            strncpy(out, content, out_size - 1);
            out[out_size - 1] = '\0';
        } else {
            /* No content found — return raw */
            strncpy(out, resp.data, out_size - 1);
            out[out_size - 1] = '\0';
        }
    }

    ex_json_free(jr);
    free(resp.data);
    return EX_OK;
}

/* Legacy chat — calls internal with NULL tools_json */
static int nvidia_chat(void* p, const char* system_prompt, const char* messages_json,
                       char* out, size_t out_size,
                       int (*on_token)(const char* token, void* userdata),
                       void* userdata) {
    return nvidia_chat_internal(p, system_prompt, messages_json, NULL,
                                out, out_size, on_token, userdata);
}

/* Extended chat with tools support */
static int nvidia_chat_ext(void* p,
                           const char* system_prompt,
                           const char* messages_json,
                           const char* tools_json,
                           char* out, size_t out_size,
                           int (*on_token)(const char* token, void* userdata),
                           void* userdata) {
    return nvidia_chat_internal(p, system_prompt, messages_json, tools_json,
                                out, out_size, on_token, userdata);
}

static int nvidia_list_models(void* p, char* out, size_t out_size) {
    (void)p;
    strncpy(out, "stepfun-ai/step-3.5-flash,meta/llama-3.1-8b-instruct,"
                  "nvidia/llama-3.1-nemotron-nano-8b-v1",
            out_size - 1);
    return EX_OK;
}

static const ex_provider_iface_t nvidia_iface = {
    .name = "nvidia",
    .create = nvidia_create,
    .destroy = nvidia_destroy,
    .chat = nvidia_chat,
    .chat_ext = nvidia_chat_ext,
    .list_models = nvidia_list_models,
};

int ex_provider_nvidia_register(ex_provider_registry_t* reg) {
    return ex_provider_registry_register(reg, &nvidia_iface);
}
