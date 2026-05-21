/*
 * fastclaw.h — Core header for the Fastclaw AI Gateway
 *
 * A lightweight, cross-platform AI agent gateway in C.
 * License: MIT
 */

#ifndef FASTCLAW_H
#define FASTCLAW_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef _WIN32
#  ifdef FASTCLAW_BUILD_DLL
#    define FASTCLAW_API __declspec(dllexport)
#  else
#    define FASTCLAW_API __declspec(dllimport)
#  endif
#else
#  define FASTCLAW_API __attribute__((visibility("default")))
#endif

/* ============================================================
 * Version
 * ============================================================ */
#define FASTCLAW_VERSION_MAJOR 0
#define FASTCLAW_VERSION_MINOR 1
#define FASTCLAW_VERSION_PATCH 0

/* ============================================================
 * Error handling
 * ============================================================ */
typedef enum {
    EX_OK                = 0,
    EX_ERR_MEMORY        = -1,
    EX_ERR_IO            = -2,
    EX_ERR_CONFIG        = -3,
    EX_ERR_PROVIDER      = -4,
    EX_ERR_CHANNEL       = -5,
    EX_ERR_SESSION       = -6,
    EX_ERR_TOOL          = -7,
    EX_ERR_TIMEOUT       = -8,
    EX_ERR_NOT_FOUND     = -9,
    EX_ERR_INVALID       = -10,
    EX_ERR_UNSUPPORTED   = -11,
} ex_error_t;

/* Last error string (thread-local) */
FASTCLAW_API const char* ex_last_error(void);

/* ============================================================
 * String / Buffer types
 * ============================================================ */
typedef struct {
    char* data;
    size_t len;
    size_t cap;
} ex_string_t;

FASTCLAW_API ex_string_t ex_string_create(size_t cap);
FASTCLAW_API void       ex_string_free(ex_string_t* s);
FASTCLAW_API int        ex_string_append(ex_string_t* s, const char* data, size_t len);
FASTCLAW_API int        ex_string_append_cstr(ex_string_t* s, const char* cstr);

typedef struct {
    uint8_t* data;
    size_t   len;
    size_t   cap;
} ex_buffer_t;

FASTCLAW_API ex_buffer_t ex_buffer_create(size_t cap);
FASTCLAW_API void        ex_buffer_free(ex_buffer_t* b);

/* ============================================================
 * JSON value (lightweight DOM for config/message passing)
 * ============================================================ */
typedef enum {
    EX_JSON_NULL,
    EX_JSON_BOOL,
    EX_JSON_INT,
    EX_JSON_FLOAT,
    EX_JSON_STRING,
    EX_JSON_ARRAY,
    EX_JSON_OBJECT,
} ex_json_type_t;

typedef struct ex_json_value ex_json_t;

struct ex_json_value {
    ex_json_type_t type;
    union {
        bool     b;
        int64_t  i;
        double   f;
        ex_string_t s;
    };
    struct {
        ex_json_t** items;
        size_t      count;
        size_t      cap;
    } array;
    struct {
        ex_string_t* keys;
        ex_json_t**  values;
        size_t       count;
        size_t       cap;
    } object;
};

FASTCLAW_API ex_json_t* ex_json_parse(const char* str, size_t len);
FASTCLAW_API void       ex_json_free(ex_json_t* j);
FASTCLAW_API ex_string_t ex_json_stringify(const ex_json_t* j);

/* ============================================================
 * Configuration
 * ============================================================ */
typedef struct ex_config ex_config_t;

FASTCLAW_API ex_config_t*  ex_config_load(const char* path);
FASTCLAW_API void          ex_config_free(ex_config_t* cfg);
FASTCLAW_API const char*   ex_config_get(const ex_config_t* cfg, const char* key, const char* def);

/* ============================================================
 * AI Provider abstraction
 * ============================================================ */
typedef struct ex_provider ex_provider_t;

/* Provider interface */
typedef struct {
    const char* name;
    /* Create/destroy provider instance */
    void* (*create)(const ex_config_t* cfg);
    void  (*destroy)(void* p);
    /* Chat completion (streaming via callback) — legacy, no tools support */
    int (*chat)(void* p,
                const char*    system_prompt,
                const char*    messages_json,
                char*          out_buf,
                size_t         out_buf_size,
                int            (*on_token)(const char* token, void* userdata),
                void*          userdata);
    /* Extended chat with tools support. tools_json may be NULL. */
    int (*chat_ext)(void* p,
                    const char*    system_prompt,
                    const char*    messages_json,
                    const char*    tools_json,
                    char*          out_buf,
                    size_t         out_buf_size,
                    int            (*on_token)(const char* token, void* userdata),
                    void*          userdata);
    /* List available models */
    int (*list_models)(void* p, char* out, size_t out_size);
} ex_provider_iface_t;

/* Provider registry */
typedef struct ex_provider_registry ex_provider_registry_t;

FASTCLAW_API ex_provider_registry_t* ex_provider_registry_create(void);
FASTCLAW_API void                    ex_provider_registry_destroy(ex_provider_registry_t* reg);
FASTCLAW_API int                     ex_provider_registry_register(ex_provider_registry_t* reg,
                                                                     const ex_provider_iface_t* iface);
FASTCLAW_API int                     ex_provider_registry_unregister(ex_provider_registry_t* reg,
                                                                       const char* name);

/* Built-in providers */
/* Provider implementations */
FASTCLAW_API int ex_provider_openai_register(ex_provider_registry_t* reg);
FASTCLAW_API int ex_provider_anthropic_register(ex_provider_registry_t* reg);
FASTCLAW_API int ex_provider_nvidia_register(ex_provider_registry_t* reg);
FASTCLAW_API int ex_provider_ollama_register(ex_provider_registry_t* reg);

/* Create provider instance from registry */
FASTCLAW_API ex_provider_t* ex_provider_create(ex_provider_registry_t* reg, const char* name, const ex_config_t* cfg);
FASTCLAW_API void           ex_provider_destroy(ex_provider_t* p);
FASTCLAW_API int            ex_provider_chat(ex_provider_t* p,
                                               const char* system_prompt,
                                               const char* messages_json,
                                               char* out, size_t out_size,
                                               int (*on_token)(const char* token, void* userdata),
                                               void* userdata);
FASTCLAW_API int            ex_provider_chat_ext(ex_provider_t* p,
                                                   const char* system_prompt,
                                                   const char* messages_json,
                                                   const char* tools_json,
                                                   char* out, size_t out_size,
                                                   int (*on_token)(const char* token, void* userdata),
                                                   void* userdata);

/* ============================================================
 * Channel abstraction (messaging backends)
 * ============================================================ */
typedef struct ex_channel  ex_channel_t;
typedef struct ex_message  ex_message_t;

typedef enum {
    EX_MSG_TEXT,
    EX_MSG_IMAGE,
    EX_MSG_AUDIO,
    EX_MSG_FILE,
    EX_MSG_STICKER,
} ex_msg_type_t;

struct ex_message {
    ex_msg_type_t type;
    const char*   text;         /* For text messages */
    const char*   sender_id;    /* Platform-specific sender ID */
    const char*   chat_id;      /* Platform-specific chat/conversation ID */
    const char*   media_url;    /* For media messages */
    const char*   media_mime;   /* MIME type for media */
    const char*   provider;     /* Provider name the message came from */
    void*         platform_ctx; /* Platform-specific context */
};

typedef struct {
    const char* name;
    /* Lifecycle */
    ex_channel_t* (*create)(const ex_config_t* cfg);
    void          (*destroy)(ex_channel_t* ch);
    /* Connect/disconnect from messaging service */
    int (*connect)(ex_channel_t* ch);
    int (*disconnect)(ex_channel_t* ch);
    /* Send a message to a chat */
    int (*send)(ex_channel_t* ch, const char* chat_id, const char* text);
    /* Send formatted message with attachments */
    int (*send_ex)(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg);
    /* Poll for incoming messages (blocking, timeout_ms) */
    int (*poll)(ex_channel_t* ch, ex_message_t* msg, int timeout_ms);
    /* Set message handler callback */
    void (*set_handler)(ex_channel_t* ch,
                        void (*handler)(const ex_message_t* msg, void* userdata),
                        void* userdata);
} ex_channel_iface_t;

/* Channel registry */
typedef struct ex_channel_registry ex_channel_registry_t;

FASTCLAW_API ex_channel_registry_t* ex_channel_registry_create(void);
FASTCLAW_API void                   ex_channel_registry_destroy(ex_channel_registry_t* reg);
FASTCLAW_API int                    ex_channel_registry_register(ex_channel_registry_t* reg,
                                                                    const ex_channel_iface_t* iface);

/* Create a channel instance from registry */
FASTCLAW_API ex_channel_t*       ex_channel_create(ex_channel_registry_t* reg, const char* name, const ex_config_t* cfg);
FASTCLAW_API void                ex_channel_destroy(ex_channel_t* ch);
FASTCLAW_API int                 ex_channel_connect(ex_channel_t* ch);
FASTCLAW_API int                 ex_channel_disconnect(ex_channel_t* ch);
FASTCLAW_API int                 ex_channel_send(ex_channel_t* ch, const char* chat_id, const char* text);
FASTCLAW_API int                 ex_channel_send_ex(ex_channel_t* ch, const char* chat_id, const ex_message_t* msg);
FASTCLAW_API int                 ex_channel_poll(ex_channel_t* ch, ex_message_t* msg, int timeout_ms);
FASTCLAW_API void                ex_channel_set_handler(ex_channel_t* ch,
                                                          void (*handler)(const ex_message_t* msg, void* userdata),
                                                          void* userdata);

/* Channel registration helpers */
FASTCLAW_API int ex_channel_telegram_register(ex_channel_registry_t* reg);

/* ============================================================
 * Session management
 * ============================================================ */
typedef struct ex_session ex_session_t;
typedef struct ex_session_store ex_session_store_t;

FASTCLAW_API ex_session_store_t* ex_session_store_create(const char* db_path);
FASTCLAW_API void                ex_session_store_destroy(ex_session_store_t* store);
FASTCLAW_API ex_session_t*       ex_session_store_get(ex_session_store_t* store, const char* id);
FASTCLAW_API int                 ex_session_store_put(ex_session_store_t* store, ex_session_t* session);
FASTCLAW_API int                 ex_session_store_delete(ex_session_store_t* store, const char* id);

/* Session helper functions */
FASTCLAW_API ex_session_t* ex_session_create(const char* id);
FASTCLAW_API void          ex_session_free(ex_session_t* s);
FASTCLAW_API void          ex_session_set_context(ex_session_t* s, const char* ctx, size_t len);
FASTCLAW_API const char*   ex_session_get_context(ex_session_t* s);

/* Session helpers */
FASTCLAW_API ex_session_t*  ex_session_create(const char* id);
FASTCLAW_API void           ex_session_free(ex_session_t* s);
FASTCLAW_API void           ex_session_set_context(ex_session_t* s, const char* ctx, size_t len);
FASTCLAW_API const char*    ex_session_get_context(ex_session_t* s);

/* ============================================================
 * Tool / Plugin system (shared library loader)
 * ============================================================ */
typedef struct ex_tool ex_tool_t;

typedef struct {
    const char* name;
    const char* description;
    /* JSON schema for parameters */
    const char* parameters_json;
} ex_tool_spec_t;

typedef struct {
    /* Callback: execute tool with JSON arguments, write result to out buffer */
    int (*execute)(const ex_tool_spec_t* spec,
                   const char* args_json,
                   char* out, size_t out_size,
                   void* userdata);
    void* userdata;
} ex_tool_callback_t;

FASTCLAW_API ex_tool_t*      ex_tool_create(const ex_tool_spec_t* spec, ex_tool_callback_t cb);
FASTCLAW_API void            ex_tool_destroy(ex_tool_t* tool);
FASTCLAW_API const ex_tool_spec_t* ex_tool_spec(ex_tool_t* tool);
FASTCLAW_API int             ex_tool_execute(ex_tool_t* tool, const char* args_json,
                                               char* out, size_t out_size);

/* Plugin loader — loads shared libraries exposing tools */
FASTCLAW_API void* ex_plugin_load(const char* path);
FASTCLAW_API void  ex_plugin_unload(void* handle);
FASTCLAW_API int (*ex_plugin_symbol(void* handle, const char* name))(void);

/* ============================================================
 * Tool Registry — registry for function-calling tools
 * ============================================================ */
typedef struct ex_tool_registry ex_tool_registry_t;

FASTCLAW_API ex_tool_registry_t* ex_tool_registry_create(void);
FASTCLAW_API void                ex_tool_registry_destroy(ex_tool_registry_t* reg);
FASTCLAW_API int                 ex_tool_registry_register(ex_tool_registry_t* reg,
                                                              ex_tool_t* tool);
FASTCLAW_API ex_tool_t*          ex_tool_registry_find(ex_tool_registry_t* reg,
                                                          const char* name);
FASTCLAW_API int                 ex_tool_registry_count(ex_tool_registry_t* reg);
FASTCLAW_API ex_tool_t*          ex_tool_registry_get(ex_tool_registry_t* reg, int index);
FASTCLAW_API int                 ex_tools_register_builtins(ex_tool_registry_t* reg);

/* Build the OpenAI-compatible tools JSON array from all registered tools.
 * Caller must free the returned string. */
FASTCLAW_API char* ex_tool_registry_build_tools_json(ex_tool_registry_t* reg);

/* ============================================================
 * Logger
 * ============================================================ */
typedef enum {
    EX_LOG_DEBUG,
    EX_LOG_INFO,
    EX_LOG_WARN,
    EX_LOG_ERROR,
} ex_log_level_t;

typedef void (*ex_log_fn)(ex_log_level_t level, const char* msg, void* userdata);

FASTCLAW_API void ex_log_set_level(ex_log_level_t level);
FASTCLAW_API void ex_log_set_callback(ex_log_fn cb, void* userdata);
FASTCLAW_API void ex_log(ex_log_level_t level, const char* fmt, ...);

/* ============================================================
 * Gateway — the main event loop
 * ============================================================ */
typedef struct {
    ex_config_t*            config;
    ex_provider_registry_t* providers;
    ex_channel_registry_t*  channels;
    ex_session_store_t*     sessions;
    bool                    running;
} ex_gateway_t;

FASTCLAW_API ex_gateway_t* ex_gateway_create(const char* config_path);
FASTCLAW_API void          ex_gateway_destroy(ex_gateway_t* gw);
FASTCLAW_API int           ex_gateway_register_provider(ex_gateway_t* gw, const char* name);
FASTCLAW_API int           ex_gateway_register_channel(ex_gateway_t* gw, const char* name);
FASTCLAW_API int           ex_gateway_start(ex_gateway_t* gw);
FASTCLAW_API void          ex_gateway_stop(ex_gateway_t* gw);
FASTCLAW_API int           ex_gateway_run(ex_gateway_t* gw); /* Blocks until stop */

#endif /* FASTCLAW_H */
