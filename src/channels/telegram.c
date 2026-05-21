/*
 * telegram.c — Telegram Bot API channel backend
 *
 * Implements ex_channel_iface_t using libcurl for long-polling.
 * License: MIT
 */

#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>

/* ------------------------------------------------------------------ */
/* Internal structures                                                 */
/* ------------------------------------------------------------------ */

typedef struct {
    char* token;           /* Bot token */
    int   last_update_id;  /* Last processed update ID (for getUpdates offset) */
    int   polling_timeout; /* Long-poll timeout in seconds */
    char* base_url;        /* API base URL (default: https://api.telegram.org) */

    /* Incoming message queue (simple linked list) */
    struct msg_node {
        ex_message_t  msg;
        struct msg_node* next;
    } *queue_head, *queue_tail;

    /* Message handler */
    void (*handler)(const ex_message_t* msg, void* userdata);
    void* handler_userdata;

    int connected;
} telegram_ctx_t;

/* ------------------------------------------------------------------ */
/* Curl write callback                                                 */
/* ------------------------------------------------------------------ */

struct curl_buf {
    char* data;
    size_t len;
    size_t cap;
};

static size_t write_cb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    struct curl_buf* buf = (struct curl_buf*)userdata;
    size_t total = size * nmemb;
    size_t needed = buf->len + total + 1;
    if (needed > buf->cap) {
        size_t new_cap = buf->cap ? buf->cap * 2 : 4096;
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

/* ------------------------------------------------------------------ */
/* Helper: make HTTP request to Telegram API                          */
/* ------------------------------------------------------------------ */

static int tg_request(telegram_ctx_t* ctx, const char* method,
                      const char* post_data, struct curl_buf* out) {
    CURL* curl = curl_easy_init();
    if (!curl) return EX_ERR_MEMORY;

    char url[1024];
    snprintf(url, sizeof(url), "%s/bot%s/%s", ctx->base_url, ctx->token, method);

    struct curl_slist* headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, ctx->polling_timeout + 5L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);

    if (post_data) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, post_data);
    }

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return (res == CURLE_OK) ? EX_OK : EX_ERR_IO;
}

/* ------------------------------------------------------------------ */
/* Helper: enqueue incoming message                                   */
/* ------------------------------------------------------------------ */

static void enqueue_message(telegram_ctx_t* ctx, const ex_message_t* msg) {
    struct msg_node* node = (struct msg_node*)malloc(sizeof(struct msg_node));
    if (!node) return;
    node->msg = *msg;
    node->msg.text = msg->text ? strdup(msg->text) : NULL;
    node->msg.sender_id = msg->sender_id ? strdup(msg->sender_id) : NULL;
    node->msg.chat_id = msg->chat_id ? strdup(msg->chat_id) : NULL;
    node->next = NULL;

    if (ctx->queue_tail) {
        ctx->queue_tail->next = node;
        ctx->queue_tail = node;
    } else {
        ctx->queue_head = ctx->queue_tail = node;
    }
}

/* ------------------------------------------------------------------ */
/* Helper: process a single Telegram update                           */
/* ------------------------------------------------------------------ */

static void process_update(telegram_ctx_t* ctx, const ex_json_t* update) {
    /* Get update_id */
    const ex_json_t* upd_id = NULL;
    for (size_t i = 0; update && update->type == EX_JSON_OBJECT && i < update->object.count; i++) {
        if (strcmp(update->object.keys[i].data, "update_id") == 0) {
            upd_id = update->object.values[i];
            break;
        }
    }
    if (!upd_id || upd_id->type != EX_JSON_INT) return;

    int update_id = (int)upd_id->i;

    /* Track highest update_id */
    if (update_id > ctx->last_update_id) {
        ctx->last_update_id = update_id;
    }

    /* Find message object */
    const ex_json_t* msg = NULL;
    for (size_t i = 0; update->type == EX_JSON_OBJECT && i < update->object.count; i++) {
        if (strcmp(update->object.keys[i].data, "message") == 0) {
            msg = update->object.values[i];
            break;
        }
    }
    if (!msg || msg->type != EX_JSON_OBJECT) return;

    /* Extract chat ID */
    const ex_json_t* chat = NULL;
    const ex_json_t* chat_id = NULL;
    const ex_json_t* text = NULL;
    const ex_json_t* from = NULL;
    const ex_json_t* from_id = NULL;

    for (size_t i = 0; i < msg->object.count; i++) {
        if (strcmp(msg->object.keys[i].data, "chat") == 0) chat = msg->object.values[i];
        else if (strcmp(msg->object.keys[i].data, "text") == 0) text = msg->object.values[i];
        else if (strcmp(msg->object.keys[i].data, "from") == 0) from = msg->object.values[i];
    }

    if (chat && chat->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < chat->object.count; i++) {
            if (strcmp(chat->object.keys[i].data, "id") == 0) {
                chat_id = chat->object.values[i];
                break;
            }
        }
    }

    if (from && from->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < from->object.count; i++) {
            if (strcmp(from->object.keys[i].data, "id") == 0) {
                from_id = from->object.values[i];
                break;
            }
        }
    }

    if (!chat_id || chat_id->type != EX_JSON_INT) return;
    if (!text || text->type != EX_JSON_STRING) return;

    /* Build chat_id string */
    char chat_id_str[64];
    snprintf(chat_id_str, sizeof(chat_id_str), "%ld", (long)chat_id->i);

    char from_id_str[64] = "0";
    if (from_id && from_id->type == EX_JSON_INT) {
        snprintf(from_id_str, sizeof(from_id_str), "%ld", (long)from_id->i);
    }

    ex_message_t m;
    memset(&m, 0, sizeof(m));
    m.type = EX_MSG_TEXT;
    m.text = strdup(text->s.data);  /* strdup - survives json_free */
    m.chat_id = strdup(chat_id_str);
    m.sender_id = strdup(from_id_str);
    m.provider = "telegram";

    /* Dispatch to handler or enqueue */
    if (ctx->handler) {
        ctx->handler(&m, ctx->handler_userdata);
    } else {
        enqueue_message(ctx, &m);
    }
}

/* ------------------------------------------------------------------ */
/* Channel interface implementation                                   */
/* ------------------------------------------------------------------ */

static ex_channel_t* tg_create(const ex_config_t* cfg) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)calloc(1, sizeof(telegram_ctx_t));
    if (!ctx) return NULL;

    const char* token = ex_config_get(cfg, "telegram.token", NULL);
    if (!token) {
        ex_log(EX_LOG_ERROR, "telegram: missing 'telegram.token' in config");
        free(ctx);
        return NULL;
    }

    ctx->token = strdup(token);
    ctx->polling_timeout = (int)strtol(ex_config_get(cfg, "telegram.polling_timeout", "30"), NULL, 10);
    ctx->base_url = strdup(ex_config_get(cfg, "telegram.api_url", "https://api.telegram.org"));
    ctx->last_update_id = 0;
    ctx->connected = 0;

    ex_log(EX_LOG_INFO, "telegram: channel created (token: ...%s)",
           ctx->token + strlen(ctx->token) - 6);

    return (ex_channel_t*)ctx;
}

static void tg_destroy(ex_channel_t* ch) {
    if (!ch) return;
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (ctx) {
        free(ctx->token);
        free(ctx->base_url);
        /* Free queue */
        struct msg_node* n = ctx->queue_head;
        while (n) {
            struct msg_node* next = n->next;
            free((void*)n->msg.text);
            free((void*)n->msg.sender_id);
            free((void*)n->msg.chat_id);
            free(n);
            n = next;
        }
        free(ctx);
    }
}

static int tg_connect(ex_channel_t* ch) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (!ctx) return EX_ERR_INVALID;

    /* Verify token by calling getMe */
    struct curl_buf out = {0};
    int ret = tg_request(ctx, "getMe", NULL, &out);
    if (ret != EX_OK) {
        ex_log(EX_LOG_ERROR, "telegram: getMe failed — invalid token?");
        free(out.data);
        return EX_ERR_IO;
    }

    /* Check if result indicates success */
    int ok = 0;
    ex_json_t* j = ex_json_parse(out.data, strlen(out.data));
    if (j && j->type == EX_JSON_OBJECT) {
        for (size_t i = 0; i < j->object.count; i++) {
            if (strcmp(j->object.keys[i].data, "ok") == 0 && j->object.values[i]->type == EX_JSON_BOOL) {
                ok = j->object.values[i]->b ? 1 : 0;
                break;
            }
        }
    }
    ex_json_free(j);

    if (!ok) {
        ex_log(EX_LOG_ERROR, "telegram: getMe returned ok=false");
        free(out.data);
        return EX_ERR_IO;
    }

    ctx->connected = 1;
    free(out.data);
    ex_log(EX_LOG_INFO, "telegram: connected successfully");
    return EX_OK;
}

static int tg_disconnect(ex_channel_t* ch) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (ctx) ctx->connected = 0;
    return EX_OK;
}

static int tg_send(ex_channel_t* ch, const char* chat_id, const char* text) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (!ctx || !ctx->connected) return EX_ERR_CHANNEL;

    /* JSON-escape the text */
    ex_string_t escaped = ex_string_create(strlen(text) + 256);
    ex_string_append_cstr(&escaped, "{\"chat_id\":");
    /* Append chat_id as number if possible, else string */
    char cid[64];
    snprintf(cid, sizeof(cid), "%s", chat_id);
    ex_string_append(&escaped, cid, strlen(cid));
    ex_string_append_cstr(&escaped, ",\"text\":\"");
    /* Escape text */
    for (const char* p = text; *p; p++) {
        if (*p == '"' || *p == '\\') {
            ex_string_append(&escaped, "\\", 1);
            ex_string_append(&escaped, p, 1);
        } else if (*p == '\n') {
            ex_string_append(&escaped, "\\n", 2);
        } else if (*p == '\t') {
            ex_string_append(&escaped, "\\t", 2);
        } else {
            ex_string_append(&escaped, p, 1);
        }
    }
    ex_string_append_cstr(&escaped, "\",\"parse_mode\":\"Markdown\"}");

    struct curl_buf out = {0};
    int ret = tg_request(ctx, "sendMessage", escaped.data, &out);
    free(out.data);
    ex_string_free(&escaped);
    return ret;
}

static int tg_send_ex(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg) {
    if (msg && msg->type == EX_MSG_TEXT && msg->text) {
        return tg_send(ch, chat_id, msg->text);
    }
    return EX_ERR_UNSUPPORTED;
}

static int tg_poll(ex_channel_t* ch, ex_message_t* msg, int timeout_ms) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (!ctx || !ctx->connected) return EX_ERR_CHANNEL;

    /* First, check if we have queued messages */
    if (ctx->queue_head) {
        struct msg_node* node = ctx->queue_head;
        *msg = node->msg;
        ctx->queue_head = node->next;
        if (!ctx->queue_head) ctx->queue_tail = NULL;
        /* Don't free text/sender/chat — they're now owned by caller */
        free(node);
        return 1;
    }

    /* Build getUpdates request with long polling */
    char method[256];
    ex_string_t post = ex_string_create(256);
    snprintf(method, sizeof(method), "getUpdates");
    int poll_sec = (timeout_ms > 0) ? (timeout_ms / 1000) : ctx->polling_timeout;
    if (poll_sec < 1) poll_sec = 1;
    if (poll_sec > 60) poll_sec = 60;

    ex_string_append_cstr(&post, "{\"offset\":");
    char off[32];
    snprintf(off, sizeof(off), "%d", ctx->last_update_id + 1);
    ex_string_append(&post, off, strlen(off));
    ex_string_append_cstr(&post, ",\"timeout\":");
    char to[32];
    snprintf(to, sizeof(to), "%d", poll_sec);
    ex_string_append(&post, to, strlen(to));
    ex_string_append_cstr(&post, ",\"allowed_updates\":[\"message\"]}");

    struct curl_buf out = {0};
    int ret = tg_request(ctx, method, post.data, &out);
    ex_string_free(&post);

    if (ret != EX_OK) {
        free(out.data);
        return 0;
    }

    /* Parse response */
    ex_json_t* root = ex_json_parse(out.data, strlen(out.data));
    if (!root) { free(out.data); return 0; }

    /* Check ok field and get result array */
    const ex_json_t* result = NULL;
    for (size_t i = 0; root->type == EX_JSON_OBJECT && i < root->object.count; i++) {
        if (strcmp(root->object.keys[i].data, "result") == 0) {
            result = root->object.values[i];
            break;
        }
    }

    int count = 0;
    if (result && result->type == EX_JSON_ARRAY && result->array.count > 0) {
        /* Process all updates, enqueue all but the first */
        for (size_t i = 0; i < result->array.count; i++) {
            ex_message_t m;
            memset(&m, 0, sizeof(m));

            /* We need to process the update to find chat_id/text */
            /* Since process_update stores in handler/queue, temporarily set a capture flag */
            const ex_json_t* update = result->array.items[i];

            /* Get update_id for tracking */
            for (size_t j = 0; update->type == EX_JSON_OBJECT && j < update->object.count; j++) {
                if (strcmp(update->object.keys[j].data, "update_id") == 0 &&
                    update->object.values[j]->type == EX_JSON_INT) {
                    if ((int)update->object.values[j]->i > ctx->last_update_id)
                        ctx->last_update_id = (int)update->object.values[j]->i;
                    break;
                }
            }

            /* Extract message fields directly */
            const ex_json_t* msg_obj = NULL;
            for (size_t j = 0; update->type == EX_JSON_OBJECT && j < update->object.count; j++) {
                if (strcmp(update->object.keys[j].data, "message") == 0) {
                    msg_obj = update->object.values[j];
                    break;
                }
            }
            if (!msg_obj || msg_obj->type != EX_JSON_OBJECT) continue;

            const ex_json_t* chat = NULL;
            const ex_json_t* text = NULL;
            const ex_json_t* from = NULL;
            for (size_t j = 0; j < msg_obj->object.count; j++) {
                if (strcmp(msg_obj->object.keys[j].data, "chat") == 0) chat = msg_obj->object.values[j];
                else if (strcmp(msg_obj->object.keys[j].data, "text") == 0) text = msg_obj->object.values[j];
                else if (strcmp(msg_obj->object.keys[j].data, "from") == 0) from = msg_obj->object.values[j];
            }

            if (!chat || chat->type != EX_JSON_OBJECT || !text || text->type != EX_JSON_STRING)
                continue;

            /* Extract chat id */
            const ex_json_t* chat_id_val = NULL;
            const ex_json_t* from_id_val = NULL;
            for (size_t j = 0; j < chat->object.count; j++) {
                if (strcmp(chat->object.keys[j].data, "id") == 0) chat_id_val = chat->object.values[j];
            }
            if (from && from->type == EX_JSON_OBJECT) {
                for (size_t j = 0; j < from->object.count; j++) {
                    if (strcmp(from->object.keys[j].data, "id") == 0) from_id_val = from->object.values[j];
                }
            }
            if (!chat_id_val || chat_id_val->type != EX_JSON_INT) continue;

            char chat_id_str[64], from_id_str[64];
            snprintf(chat_id_str, sizeof(chat_id_str), "%ld", (long)chat_id_val->i);
            if (from_id_val && from_id_val->type == EX_JSON_INT)
                snprintf(from_id_str, sizeof(from_id_str), "%ld", (long)from_id_val->i);
            else
                from_id_str[0] = '\0';

            m.type = EX_MSG_TEXT;
            m.text = strdup(text->s.data);  /* strdup - survives json_free */
            m.chat_id = strdup(chat_id_str);
            m.sender_id = strdup(from_id_str);
            m.provider = "telegram";

            if (i == 0) {
                /* Return the first one directly */
                *msg = m;
                count = 1;
            } else {
                /* Store additional ones for later */
                enqueue_message(ctx, &m);
            }
        }
    }

    ex_json_free(root);
    free(out.data);
    return count;
}

static void tg_set_handler(ex_channel_t* ch,
                           void (*handler)(const ex_message_t* msg, void* userdata),
                           void* userdata) {
    telegram_ctx_t* ctx = (telegram_ctx_t*)ch;
    if (!ctx) return;
    ctx->handler = handler;
    ctx->handler_userdata = userdata;
}

/* ------------------------------------------------------------------ */
/* Registration                                                       */
/* ------------------------------------------------------------------ */

static const ex_channel_iface_t telegram_iface = {
    .name       = "telegram",
    .create     = tg_create,
    .destroy    = tg_destroy,
    .connect    = tg_connect,
    .disconnect = tg_disconnect,
    .send       = tg_send,
    .send_ex    = tg_send_ex,
    .poll       = tg_poll,
    .set_handler = tg_set_handler,
};

int ex_channel_telegram_register(ex_channel_registry_t* reg) {
    if (!reg) return EX_ERR_INVALID;
    return ex_channel_registry_register(reg, &telegram_iface);
}
