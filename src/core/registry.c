#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define MAX_PROVIDERS 32
#define MAX_CHANNELS 16

/* Provider registry */
struct ex_provider_registry {
    const ex_provider_iface_t* interfaces[MAX_PROVIDERS];
    int count;
};

ex_provider_registry_t* ex_provider_registry_create(void) {
    return (ex_provider_registry_t*)calloc(1, sizeof(ex_provider_registry_t));
}

void ex_provider_registry_destroy(ex_provider_registry_t* reg) {
    /* Interfaces themselves are not owned by the registry */
    free(reg);
}

int ex_provider_registry_register(ex_provider_registry_t* reg, const ex_provider_iface_t* iface) {
    if (!reg || !iface || !iface->name) return EX_ERR_INVALID;
    if (reg->count >= MAX_PROVIDERS) return EX_ERR_MEMORY;

    /* Check for duplicate */
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, iface->name) == 0)
            return EX_ERR_INVALID; /* already registered */
    }

    reg->interfaces[reg->count++] = iface;
    return EX_OK;
}

int ex_provider_registry_unregister(ex_provider_registry_t* reg, const char* name) {
    if (!reg || !name) return EX_ERR_INVALID;
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, name) == 0) {
            reg->interfaces[i] = reg->interfaces[reg->count - 1];
            reg->count--;
            return EX_OK;
        }
    }
    return EX_ERR_NOT_FOUND;
}

/* Create provider from registered interface */
struct ex_provider {
    const ex_provider_iface_t* iface;
    void* impl; /* provider-specific instance */
};

ex_provider_t* ex_provider_create(ex_provider_registry_t* reg, const char* name, const ex_config_t* cfg) {
    if (!reg || !name) return NULL;
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, name) == 0) {
            ex_provider_t* p = (ex_provider_t*)malloc(sizeof(ex_provider_t));
            if (!p) return NULL;
            p->iface = reg->interfaces[i];
            p->impl = p->iface->create(cfg);
            if (!p->impl) { free(p); return NULL; }
            return p;
        }
    }
    return NULL;
}

void ex_provider_destroy(ex_provider_t* p) {
    if (!p) return;
    if (p->iface && p->impl) p->iface->destroy(p->impl);
    free(p);
}

int ex_provider_chat(ex_provider_t* p,
                     const char* system_prompt,
                     const char* messages_json,
                     char* out, size_t out_size,
                     int (*on_token)(const char* token, void* userdata),
                     void* userdata) {
    /* Prefer chat_ext with NULL tools_json for backwards compatibility */
    if (p->iface->chat_ext) {
        return p->iface->chat_ext(p->impl, system_prompt, messages_json, NULL,
                                  out, out_size, on_token, userdata);
    }
    if (!p->iface->chat) return EX_ERR_UNSUPPORTED;
    return p->iface->chat(p->impl, system_prompt, messages_json,
                          out, out_size, on_token, userdata);
}

int ex_provider_chat_ext(ex_provider_t* p,
                         const char* system_prompt,
                         const char* messages_json,
                         const char* tools_json,
                         char* out, size_t out_size,
                         int (*on_token)(const char* token, void* userdata),
                         void* userdata) {
    if (!p || !p->iface) return EX_ERR_UNSUPPORTED;
    if (p->iface->chat_ext) {
        return p->iface->chat_ext(p->impl, system_prompt, messages_json, tools_json,
                                  out, out_size, on_token, userdata);
    }
    /* Fall back to chat without tools support */
    if (!p->iface->chat) return EX_ERR_UNSUPPORTED;
    if (tools_json) {
        ex_log(EX_LOG_WARN, "provider '%s' does not support tools; ignoring",
               p->iface->name ? p->iface->name : "?");
    }
    return p->iface->chat(p->impl, system_prompt, messages_json,
                          out, out_size, on_token, userdata);
}

/* Channel registry */
struct ex_channel_registry {
    const ex_channel_iface_t* interfaces[MAX_CHANNELS];
    int count;
};

ex_channel_registry_t* ex_channel_registry_create(void) {
    return (ex_channel_registry_t*)calloc(1, sizeof(ex_channel_registry_t));
}

void ex_channel_registry_destroy(ex_channel_registry_t* reg) {
    free(reg);
}

int ex_channel_registry_register(ex_channel_registry_t* reg, const ex_channel_iface_t* iface) {
    if (!reg || !iface || !iface->name) return EX_ERR_INVALID;
    if (reg->count >= MAX_CHANNELS) return EX_ERR_MEMORY;
    reg->interfaces[reg->count++] = iface;
    return EX_OK;
}

/* Channel instance */
struct ex_channel {
    const ex_channel_iface_t* iface;
    void* impl; /* channel-specific instance (ctx) */
};

ex_channel_t* ex_channel_create(ex_channel_registry_t* reg, const char* name, const ex_config_t* cfg) {
    if (!reg || !name) return NULL;
    for (int i = 0; i < reg->count; i++) {
        if (strcmp(reg->interfaces[i]->name, name) == 0) {
            ex_channel_t* ch = (ex_channel_t*)malloc(sizeof(ex_channel_t));
            if (!ch) return NULL;
            ch->iface = reg->interfaces[i];
            ch->impl = ch->iface->create(cfg);
            if (!ch->impl) { free(ch); return NULL; }
            return ch;
        }
    }
    return NULL;
}

void ex_channel_destroy(ex_channel_t* ch) {
    if (!ch) return;
    if (ch->iface && ch->impl) ch->iface->destroy(ch->impl);
    free(ch);
}

int ex_channel_connect(ex_channel_t* ch) {
    if (!ch || !ch->iface || !ch->iface->connect) return EX_ERR_INVALID;
    return ch->iface->connect(ch->impl);
}

int ex_channel_disconnect(ex_channel_t* ch) {
    if (!ch || !ch->iface || !ch->iface->disconnect) return EX_ERR_INVALID;
    return ch->iface->disconnect(ch->impl);
}

int ex_channel_send(ex_channel_t* ch, const char* chat_id, const char* text) {
    if (!ch || !ch->iface || !ch->iface->send) return EX_ERR_INVALID;
    return ch->iface->send(ch->impl, chat_id, text);
}

int ex_channel_send_ex(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg) {
    if (!ch || !ch->iface || !ch->iface->send_ex) return EX_ERR_INVALID;
    return ch->iface->send_ex(ch->impl, chat_id, msg);
}

int ex_channel_poll(ex_channel_t* ch, ex_message_t* msg, int timeout_ms) {
    if (!ch || !ch->iface || !ch->iface->poll) return EX_ERR_INVALID;
    return ch->iface->poll(ch->impl, msg, timeout_ms);
}

void ex_channel_set_handler(ex_channel_t* ch,
                            void (*handler)(const ex_message_t* msg, void* userdata),
                            void* userdata) {
    if (!ch || !ch->iface || !ch->iface->set_handler) return;
    ch->iface->set_handler(ch->impl, handler, userdata);
}
