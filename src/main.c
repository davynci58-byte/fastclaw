/*
 * main.c — Fastclaw Telegram Bot Entry Point
 *
 * Wires together: config, providers (NVIDIA), channels (Telegram + WebSocket),
 * session management, tool registry, and the agent loop.
 *
 * License: MIT
 */

#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <ctype.h>
#include <curl/curl.h>

/* ------------------------------------------------------------------ */
/* Curl write callback for typing indicator                            */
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
/* WebSocket server (declared in src/core/websocket.c)                 */
/* ------------------------------------------------------------------ */

typedef struct ws_server ws_server_t;

extern ws_server_t* ex_websocket_create(int port);
extern int ex_websocket_start(ws_server_t* srv);
extern int ex_websocket_stop(ws_server_t* srv);
extern int ex_websocket_broadcast(ws_server_t* srv, const char* text);
extern void ex_websocket_destroy(ws_server_t* srv);
extern void ex_websocket_set_handler(ws_server_t* srv,
                                     void (*handler)(const ex_message_t* msg, void* userdata),
                                     void* userdata);

/* ------------------------------------------------------------------ */
/* Signal handling                                                     */
/* ------------------------------------------------------------------ */

static volatile sig_atomic_t g_running = 1;

static void handle_signal(int sig) {
    (void)sig;
    g_running = 0;
}

/* ------------------------------------------------------------------ */
/* Globals shared with message handler                                 */
/* ------------------------------------------------------------------ */

static ex_provider_t*      g_provider = NULL;
static ex_session_store_t* g_sessions = NULL;
static ex_channel_t*       g_tg_channel = NULL;
static ws_server_t*        g_ws_srv = NULL;
static const char*         g_model = NULL;
static ex_tool_registry_t* g_tool_registry = NULL;

#define MAX_AGENT_ITERATIONS 10
#define AGENT_RESPONSE_SIZE 65536

/* ------------------------------------------------------------------ */
/* Escape JSON string (in-place safe, writes to ex_string_t)           */
/* ------------------------------------------------------------------ */

static void json_escape(ex_string_t* out, const char* str) {
    if (!str) {
        ex_string_append(out, "null", 4);
        return;
    }
    ex_string_append(out, "\"", 1);
    for (const char* p = str; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            ex_string_append(out, "\\", 1);
            ex_string_append(out, (const char*)&c, 1);
        } else if (c == '\n') {
            ex_string_append(out, "\\n", 2);
        } else if (c == '\t') {
            ex_string_append(out, "\\t", 2);
        } else if ((unsigned char)c < 0x20) {
            char hex[8];
            snprintf(hex, sizeof(hex), "\\u%04x", (unsigned char)c);
            ex_string_append(out, hex, strlen(hex));
        } else {
            ex_string_append(out, (const char*)&c, 1);
        }
    }
    ex_string_append(out, "\"", 1);
}

/* ------------------------------------------------------------------ */
/* Helper: find a key-value pair in a parsed JSON object (linear scan) */
/* Returns the value, or NULL if not found/type mismatch.              */
/* ------------------------------------------------------------------ */

static ex_json_t* json_obj_get(const ex_json_t* obj, const char* key) {
    if (!obj || obj->type != EX_JSON_OBJECT) return NULL;
    for (size_t i = 0; i < obj->object.count; i++) {
        if (strcmp(obj->object.keys[i].data, key) == 0) {
            return obj->object.values[i];
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Check if a parsed JSON response contains tool_calls                 */
/* Uses direct iteration (same as nvidia.c) for maximum robustness.    */
/* ------------------------------------------------------------------ */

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

/* ------------------------------------------------------------------ */
/* Append an assistant message with tool_calls to the messages array.  */
/* The tool_calls come from the raw response JSON.                     */
/* ------------------------------------------------------------------ */

static int append_assistant_tool_calls(ex_string_t* messages, const ex_json_t* jr) {
    /* Navigate to choices[0].message */
    ex_json_t* choices = json_obj_get(jr, "choices");
    if (!choices || choices->type != EX_JSON_ARRAY || choices->array.count == 0)
        return EX_ERR_INVALID;

    ex_json_t* choice = choices->array.items[0];
    if (!choice || choice->type != EX_JSON_OBJECT) return EX_ERR_INVALID;

    ex_json_t* msg = json_obj_get(choice, "message");
    if (!msg || msg->type != EX_JSON_OBJECT) return EX_ERR_INVALID;

    ex_string_append_cstr(messages, ",");
    ex_string_append_cstr(messages, "{\"role\":\"assistant\"");

    ex_json_t* content = json_obj_get(msg, "content");
    if (content && content->type == EX_JSON_STRING) {
        ex_string_append_cstr(messages, ",\"content\":");
        json_escape(messages, content->s.data);
    } else {
        ex_string_append_cstr(messages, ",\"content\":null");
    }

    ex_json_t* tcs = json_obj_get(msg, "tool_calls");
    if (tcs) {
        ex_string_t tc_json = ex_json_stringify(tcs);
        ex_string_append_cstr(messages, ",\"tool_calls\":");
        if (tc_json.data) ex_string_append_cstr(messages, tc_json.data);
        ex_string_free(&tc_json);
    }

    ex_string_append_cstr(messages, "}");
    return EX_OK;
}

/* ------------------------------------------------------------------ */
/* Execute all tool_calls and append results to the messages array.    */
/* ------------------------------------------------------------------ */

static int execute_and_append_tool_results(ex_string_t* messages, const ex_json_t* jr) {
    /* Navigate to choices[0].message.tool_calls */
    ex_json_t* choices = json_obj_get(jr, "choices");
    if (!choices || choices->type != EX_JSON_ARRAY || choices->array.count == 0)
        return EX_ERR_INVALID;

    ex_json_t* choice = choices->array.items[0];
    if (!choice || choice->type != EX_JSON_OBJECT) return EX_ERR_INVALID;

    ex_json_t* msg = json_obj_get(choice, "message");
    if (!msg || msg->type != EX_JSON_OBJECT) return EX_ERR_INVALID;

    ex_json_t* tcs = json_obj_get(msg, "tool_calls");
    if (!tcs || tcs->type != EX_JSON_ARRAY || tcs->array.count == 0)
        return EX_ERR_INVALID;

    for (size_t ti = 0; ti < tcs->array.count; ti++) {
        ex_json_t* tc = tcs->array.items[ti];
        if (!tc || tc->type != EX_JSON_OBJECT) continue;

        ex_json_t* id_val = json_obj_get(tc, "id");
        ex_json_t* func = json_obj_get(tc, "function");
        if (!id_val || id_val->type != EX_JSON_STRING ||
            !func || func->type != EX_JSON_OBJECT) continue;

        ex_json_t* func_name = json_obj_get(func, "name");
        ex_json_t* func_args = json_obj_get(func, "arguments");
        if (!func_name || func_name->type != EX_JSON_STRING) continue;

        const char* tool_call_id = id_val->s.data;
        const char* tool_name = func_name->s.data;
        const char* tool_args = (func_args && func_args->type == EX_JSON_STRING)
                                ? func_args->s.data : "{}";

        ex_log(EX_LOG_INFO, "agent: executing tool '%s' (id=%s)", tool_name, tool_call_id);

        /* Find and execute the tool */
        char tool_result[AGENT_RESPONSE_SIZE];
        memset(tool_result, 0, sizeof(tool_result));

        ex_tool_t* tool = ex_tool_registry_find(g_tool_registry, tool_name);
        if (tool) {
            int tr = ex_tool_execute(tool, tool_args, tool_result, sizeof(tool_result) - 1);
            if (tr != EX_OK) {
                snprintf(tool_result, sizeof(tool_result),
                         "{\"error\":\"Tool execution failed with code %d\"}", tr);
            }
        } else {
            snprintf(tool_result, sizeof(tool_result),
                     "{\"error\":\"Unknown tool: %s\"}", tool_name);
        }

        /* Append tool result message */
        ex_string_append_cstr(messages, ",{\"role\":\"tool\",\"tool_call_id\":");
        json_escape(messages, tool_call_id);
        ex_string_append_cstr(messages, ",\"content\":");
        json_escape(messages, tool_result);
        ex_string_append_cstr(messages, "}");
    }

    return EX_OK;
}

/* ------------------------------------------------------------------ */
/* Build the session messages JSON from existing context and new text  */
/* ------------------------------------------------------------------ */

static void build_messages(ex_string_t* messages, const char* ctx, const char* user_text) {
    ex_string_append_cstr(messages, "[");

    if (ctx && strlen(ctx) > 4) {
        /* ctx is stored as [...] — reuse content */
        size_t ctx_len = strlen(ctx);
        const char* inner = ctx + 1; /* skip leading [ */
        size_t inner_len = ctx_len - 1;
        /* Strip trailing ] */
        while (inner_len > 0 && inner[inner_len - 1] == ']') inner_len--;

        if (inner_len > 0) {
            ex_string_append(messages, inner, inner_len);
            ex_string_append_cstr(messages, ",");
        }
    }

    /* Add current user message — array left open for agent loop to append */
    ex_string_append_cstr(messages, "{\"role\":\"user\",\"content\":");
    json_escape(messages, user_text);
    ex_string_append_cstr(messages, "}");
}

/* ------------------------------------------------------------------ */
/* Send Telegram "typing" indicator so the user sees progress           */
/* ------------------------------------------------------------------ */

static char g_bot_token[512] = "";

static void send_typing(const char* chat_id) {
    if (!g_bot_token[0] || !chat_id) return;

    char url[1024];
    snprintf(url, sizeof(url),
        "https://api.telegram.org/bot%s/sendChatAction", g_bot_token);

    ex_string_t body = ex_string_create(128);
    ex_string_append_cstr(&body, "{\"chat_id\":");
    ex_string_append_cstr(&body, chat_id);
    ex_string_append_cstr(&body, ",\"action\":\"typing\"}");

    CURL* curl = curl_easy_init();
    if (!curl) { ex_string_free(&body); return; }

    struct curl_slist* headers = NULL;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    struct curl_buf out = {0};
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.len);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_perform(curl);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    free(out.data);
    ex_string_free(&body);
}

/* ------------------------------------------------------------------ */
/* Message handler — called by channel on incoming message             */
/* ------------------------------------------------------------------ */

static void on_telegram_message(const ex_message_t* msg, void* userdata) {
    (void)userdata;

    /* Send typing indicator immediately */
    if (msg && msg->chat_id) {
        send_typing(msg->chat_id);
    }

    ex_log(EX_LOG_INFO, "main: msg from %s in chat %s: %s",
           msg->sender_id, msg->chat_id,
           msg->text ? msg->text : "(empty)");

    if (!msg->text || strlen(msg->text) == 0) return;

    /* Handle commands */
    if (msg->text[0] == '/') {
        char reply[1024];
        if (strcmp(msg->text, "/start") == 0) {
            ex_channel_send(g_tg_channel, msg->chat_id,
                "👋 *Fastclaw AI Bot*\n\n"
                "Powered by *NVIDIA Nemotron* on the Fastclaw C gateway.\n"
                "I have access to tools: exec_command, read_file, write_file, "
                "web_fetch, web_search, and current_date.\n"
                "Send me any message and I'll reply!");
            return;
        }
        if (strcmp(msg->text, "/model") == 0) {
            snprintf(reply, sizeof(reply),
                "🧠 Model: `%s`\n⚡ Engine: Fastclaw v%d.%d.%d (C)\n"
                "🔧 Tools: %d registered",
                g_model ? g_model : "unknown",
                FASTCLAW_VERSION_MAJOR, FASTCLAW_VERSION_MINOR, FASTCLAW_VERSION_PATCH,
                ex_tool_registry_count(g_tool_registry));
            ex_channel_send(g_tg_channel, msg->chat_id, reply);
            return;
        }
        if (strcmp(msg->text, "/tools") == 0) {
            if (!g_tool_registry || ex_tool_registry_count(g_tool_registry) == 0) {
                ex_channel_send(g_tg_channel, msg->chat_id, "No tools registered.");
                return;
            }
            ex_string_t tool_list = ex_string_create(1024);
            ex_string_append_cstr(&tool_list, "🔧 *Available Tools:*\n");
            for (int i = 0; i < ex_tool_registry_count(g_tool_registry); i++) {
                const ex_tool_spec_t* spec = ex_tool_spec(ex_tool_registry_get(g_tool_registry, i));
                if (spec && spec->name) {
                    char line[512];
                    snprintf(line, sizeof(line), "• `%s` — %s\n",
                             spec->name,
                             spec->description ? spec->description : "");
                    ex_string_append_cstr(&tool_list, line);
                }
            }
            ex_channel_send(g_tg_channel, msg->chat_id, tool_list.data);
            ex_string_free(&tool_list);
            return;
        }
        return;
    }

    /* Get or create session */
    ex_session_t* session = ex_session_store_get(g_sessions, msg->chat_id);
    if (!session) {
        session = ex_session_create(msg->chat_id);
        if (session) ex_session_store_put(g_sessions, session);
    }

    /* Build initial messages array with session context + user message */
    ex_string_t messages = ex_string_create(AGENT_RESPONSE_SIZE);
    const char* ctx = session ? ex_session_get_context(session) : NULL;
    build_messages(&messages, ctx, msg->text);

    /* Build tools JSON from registry */
    char* tools_json = g_tool_registry
                       ? ex_tool_registry_build_tools_json(g_tool_registry)
                       : NULL;

    /* System prompt with tool awareness */
    const char* system_prompt =
        "You are a helpful AI assistant named Fastclaw. You have access to "
        "the following tools: exec_command (run shell commands), read_file "
        "(read file contents), write_file (write content to files), web_fetch "
        "(fetch URLs), web_search (search the web), and current_date (get the "
        "current date/time). When you need information or want to perform an "
        "action, use the appropriate tool. If the user asks a question you "
        "can answer from your knowledge, answer directly. Always prefer using "
        "tools when the information might be dynamic or requires file system "
        "access. Be concise and friendly.";

    /* Agent loop */
    char response[AGENT_RESPONSE_SIZE];
    int final_iter = 0;
    int ret = EX_OK;

    for (int iter = 0; iter < MAX_AGENT_ITERATIONS; iter++) {
        final_iter = iter;
        memset(response, 0, sizeof(response));

        /* Keep the typing indicator alive while processing */
        if (iter > 0 && msg && msg->chat_id) {
            send_typing(msg->chat_id);
        }

        ex_log(EX_LOG_INFO, "main: agent iteration %d, calling provider...", iter);

        /* Close messages JSON array before provider call */
        if (messages.len > 0 && messages.data[messages.len - 1] != ']') {
            ex_string_append_cstr(&messages, "]");
        }

        ret = ex_provider_chat_ext(g_provider, system_prompt, messages.data,
                                    tools_json,
                                    response, sizeof(response) - 1,
                                    NULL, NULL);

        if (ret != EX_OK) {
            ex_log(EX_LOG_ERROR, "main: provider returned %d at iteration %d", ret, iter);
            /* Remove closing ] before breaking (msgs_was_closed flag tracked) */
            break;
        }

        /* Strip trailing ] so we can append more messages */
        if (messages.len > 0 && messages.data[messages.len - 1] == ']') {
            messages.data[--messages.len] = '\0';
        }

        ex_log(EX_LOG_DEBUG, "main: response starts: %.120s", response);
        ex_json_t* jr = ex_json_parse(response, strlen(response));
        if (!jr) {
            ex_log(EX_LOG_ERROR, "main: failed to parse response as JSON (len=%zu)",
                   strlen(response));
        }
        if (jr && response_has_tool_calls(jr)) {
            ex_log(EX_LOG_INFO, "main: tool_calls detected at iteration %d", iter);

            /* Append assistant message with tool_calls to messages */
            int ar = append_assistant_tool_calls(&messages, jr);
            if (ar != EX_OK) {
                ex_log(EX_LOG_ERROR, "main: failed to append assistant tool_calls msg");
                ex_json_free(jr);
                break;
            }

            /* Execute tools and append results */
            int er = execute_and_append_tool_results(&messages, jr);
            if (er != EX_OK) {
                ex_log(EX_LOG_ERROR, "main: failed to execute tools");
                ex_json_free(jr);
                break;
            }

            ex_json_free(jr);
            continue; /* Let provider see the results */
        }

        /* No tool_calls — extract text content from the response. */
        if (jr) {
            /* Try to extract choices[0].message.content */
            ex_json_t* choices = NULL;
            for (size_t i = 0; i < jr->object.count; i++) {
                if (strcmp(jr->object.keys[i].data, "choices") == 0 &&
                    jr->object.values[i]->type == EX_JSON_ARRAY &&
                    jr->object.values[i]->array.count > 0) {
                    choices = jr->object.values[i];
                    break;
                }
            }
            if (choices && choices->array.count > 0) {
                ex_json_t* choice = choices->array.items[0];
                if (choice->type == EX_JSON_OBJECT) {
                    const char* content_text = NULL;
                    for (size_t j = 0; j < choice->object.count; j++) {
                        if (strcmp(choice->object.keys[j].data, "message") == 0 &&
                            choice->object.values[j]->type == EX_JSON_OBJECT) {
                            ex_json_t* msg_obj = choice->object.values[j];
                            for (size_t k = 0; k < msg_obj->object.count; k++) {
                                if (strcmp(msg_obj->object.keys[k].data, "content") == 0) {
                                    if (msg_obj->object.values[k]->type == EX_JSON_STRING) {
                                        content_text = msg_obj->object.values[k]->s.data;
                                    } else if (msg_obj->object.values[k]->type == EX_JSON_NULL) {
                                        /* content is null (e.g. tool_calls response that slipped through) */
                                        content_text = NULL;
                                    }
                                    break;
                                }
                            }
                            break;
                        }
                    }
                    if (content_text) {
                        size_t clen = strlen(content_text);
                        if (clen < sizeof(response)) {
                            memmove(response, content_text, clen);
                            response[clen] = '\0';
                        }
                    }
                }
            }
        }

        /* Text response — we're done.
         * Safety: if response still looks like raw JSON (starts with '{'),
         * it means content was null/no tool_calls were detected.
         * Provide a fallback message to avoid sending raw JSON as text. */
        if (strlen(response) > 0 && response[0] == '{') {
            /* Check if it's still raw JSON (contains "choices") */
            if (strstr(response, "\"choices\"") != NULL) {
                const char* fallback = "I'm sorry, I couldn't process that request properly. Please try again.";
                memmove(response, fallback, strlen(fallback) + 1);
                ex_log(EX_LOG_WARN, "main: replacing raw JSON response with fallback text");
            }
        }
        ex_json_free(jr);
        break;
    }

    ex_string_free(&messages);
    free(tools_json);

    /* Send final response */
    if (ret == EX_OK && strlen(response) > 0) {
        ex_channel_send(g_tg_channel, msg->chat_id, response);
        ex_log(EX_LOG_INFO, "main: response sent (%zu bytes, %d iterations)",
               strlen(response), final_iter);

        /* Broadcast to WebSocket clients */
        if (g_ws_srv) {
            ex_string_t ws_msg = ex_string_create(2048);
            ex_string_append_cstr(&ws_msg, "{\"type\":\"chat\",\"chat_id\":");
            json_escape(&ws_msg, msg->chat_id);
            ex_string_append_cstr(&ws_msg, ",\"from\":");
            json_escape(&ws_msg, msg->sender_id);
            ex_string_append_cstr(&ws_msg, ",\"text\":");
            json_escape(&ws_msg, msg->text);
            ex_string_append_cstr(&ws_msg, ",\"response\":");
            json_escape(&ws_msg, response);
            ex_string_append_cstr(&ws_msg, "\",\"iterations\":");
            char iter_str[16];
            snprintf(iter_str, sizeof(iter_str), "%d", final_iter);
            ex_string_append_cstr(&ws_msg, iter_str);
            ex_string_append_cstr(&ws_msg, "}");
            ex_websocket_broadcast(g_ws_srv, ws_msg.data);
            ex_string_free(&ws_msg);
        }

        /* Update session context with the full message history */
        if (session) {
            /* Save the current messages array BEFORE it was freed.
             * messages already contains the full history: user msg + 
             * assistant tool_calls + tool results + final assistant text.
             * We strip the leading [ and trailing ] and store the rest. */
            
            /* Start fresh (messages was freed above, so we rebuild).
             * json_escape() adds its own quotes — do NOT add extra ". */
            ex_string_t session_ctx = ex_string_create(AGENT_RESPONSE_SIZE);

            /* Build: [{"role":"user","content":"..."} */
            ex_string_append_cstr(&session_ctx, "[{\"role\":\"user\",\"content\":");
            json_escape(&session_ctx, msg->text);
            ex_string_append_cstr(&session_ctx, "}");

            /* Append: ,{"role":"assistant","content":"..."} */
            ex_string_append_cstr(&session_ctx, ",{\"role\":\"assistant\",\"content\":");
            json_escape(&session_ctx, response);
            ex_string_append_cstr(&session_ctx, "}]");

            ex_session_set_context(session, session_ctx.data, session_ctx.len);
            ex_string_free(&session_ctx);

            ex_log(EX_LOG_INFO, "main: session context updated (%zu bytes, %d iterations)",
                   strlen(ex_session_get_context(session)), final_iter);
        }
    } else {
        ex_channel_send(g_tg_channel, msg->chat_id,
            "⚠️ Sorry, I couldn't process that. Provider error.");
        ex_log(EX_LOG_ERROR, "main: provider returned %d", ret);
    }
}

/* ------------------------------------------------------------------ */
/* WebSocket message handler                                           */
/* ------------------------------------------------------------------ */

static void on_ws_message(const ex_message_t* msg, void* userdata) {
    (void)userdata;
    ex_log(EX_LOG_INFO, "main: WS msg from %s: %s",
           msg->sender_id, msg->text ? msg->text : "(empty)");
    if (g_ws_srv && msg->text) {
        ex_string_t reply = ex_string_create(1024);
        ex_string_append_cstr(&reply, "{\"type\":\"echo\",\"text\":");
        json_escape(&reply, msg->text);
        ex_string_append_cstr(&reply, "}");
        ex_websocket_broadcast(g_ws_srv, reply.data);
        ex_string_free(&reply);
    }
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char** argv) {
    const char* config_path = "fastclaw.conf";
    if (argc > 1) config_path = argv[1];

    printf("╔═══════════════════════════════════════╗\n");
    printf("║     Fastclaw v%d.%d.%d Telegram Bot    ║\n",
           FASTCLAW_VERSION_MAJOR, FASTCLAW_VERSION_MINOR, FASTCLAW_VERSION_PATCH);
    printf("║     AI Agent Gateway in C              ║\n");
    printf("╚═══════════════════════════════════════╝\n\n");

    /* Set up logging */
    ex_log_set_level(EX_LOG_DEBUG);

    /* Load config */
    ex_config_t* config = ex_config_load(config_path);
    if (!config) {
        fprintf(stderr, "❌ Failed to load config: %s\n", config_path);
        fprintf(stderr, "Create fastclaw.conf with:\n");
        fprintf(stderr, "  [telegram]\n");
        fprintf(stderr, "  token = YOUR_BOT_TOKEN\n");
        fprintf(stderr, "  [nvidia]\n");
        fprintf(stderr, "  api_key = YOUR_NVIDIA_API_KEY\n");
        return 1;
    }

    /* Create gateway */
    ex_gateway_t* gw = ex_gateway_create(config_path);
    if (!gw) {
        fprintf(stderr, "❌ Failed to create gateway\n");
        ex_config_free(config);
        return 1;
    }

    /* Register NVIDIA provider */
    ex_gateway_register_provider(gw, "nvidia");

    /* Create NVIDIA provider instance */
    g_model = ex_config_get(config, "nvidia.model", "nvidia/llama-3.1-nemotron-nano-8b-v1");
    g_provider = ex_provider_create(gw->providers, "nvidia", config);
    if (!g_provider) {
        fprintf(stderr, "❌ Failed to create NVIDIA provider. Check your API key.\n");
        ex_gateway_destroy(gw);
        ex_config_free(config);
        return 1;
    }

    /* Store sessions reference */
    g_sessions = gw->sessions;

    /* Create tool registry and register built-in tools */
    g_tool_registry = ex_tool_registry_create();
    if (!g_tool_registry) {
        fprintf(stderr, "❌ Failed to create tool registry\n");
        ex_provider_destroy(g_provider);
        ex_gateway_destroy(gw);
        ex_config_free(config);
        return 1;
    }

    int tr = ex_tools_register_builtins(g_tool_registry);
    if (tr != EX_OK) {
        fprintf(stderr, "⚠️  Failed to register some built-in tools (code %d)\n", tr);
    } else {
        printf("🔧 %d tools registered\n", ex_tool_registry_count(g_tool_registry));
    }

    /* Register Telegram channel */
    int ret = ex_channel_telegram_register(gw->channels);
    if (ret != EX_OK) {
        fprintf(stderr, "❌ Failed to register Telegram channel\n");
        ex_tool_registry_destroy(g_tool_registry);
        ex_provider_destroy(g_provider);
        ex_gateway_destroy(gw);
        ex_config_free(config);
        return 1;
    }

    /* Store bot token for typing indicator */
    const char* t = ex_config_get(config, "telegram.token", "");
    if (t) strncpy(g_bot_token, t, sizeof(g_bot_token) - 1);

    /* Create and connect Telegram channel */
    g_tg_channel = ex_channel_create(gw->channels, "telegram", config);
    if (!g_tg_channel) {
        fprintf(stderr, "❌ Failed to create Telegram channel. Check telegram.token in config.\n");
        ex_tool_registry_destroy(g_tool_registry);
        ex_provider_destroy(g_provider);
        ex_gateway_destroy(gw);
        ex_config_free(config);
        return 1;
    }

    ret = ex_channel_connect(g_tg_channel);
    if (ret != EX_OK) {
        fprintf(stderr, "❌ Failed to connect Telegram channel. Invalid token?\n");
        ex_channel_destroy(g_tg_channel);
        ex_tool_registry_destroy(g_tool_registry);
        ex_provider_destroy(g_provider);
        ex_gateway_destroy(gw);
        ex_config_free(config);
        return 1;
    }

    /* Set message handler (for push-based dispatch) */
    ex_channel_set_handler(g_tg_channel, on_telegram_message, NULL);

    /* Start WebSocket server */
    int ws_port = (int)strtol(
        ex_config_get(config, "websocket.port", "9090"), NULL, 10);

    g_ws_srv = ex_websocket_create(ws_port);
    if (g_ws_srv) {
        ex_websocket_set_handler(g_ws_srv, on_ws_message, NULL);
        ret = ex_websocket_start(g_ws_srv);
        if (ret == EX_OK) {
            printf("🌐 WebSocket server on ws://0.0.0.0:%d\n", ws_port);
        } else {
            printf("⚠️  WebSocket server failed to start on port %d\n", ws_port);
            ex_websocket_destroy(g_ws_srv);
            g_ws_srv = NULL;
        }
    }

    /* Set up signal handlers */
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    printf("✅ Fastclaw Telegram Bot is running!\n");
    printf("📡 Model: %s\n", g_model);
    printf("📡 Provider: NVIDIA NIM\n");
    printf("📡 Tools: %d registered\n", ex_tool_registry_count(g_tool_registry));
    printf("📡 Polling Telegram...\n");
    printf("🛑 Press Ctrl+C to stop\n\n");

    /* Main event loop: poll Telegram for messages */
    ex_message_t msg;
    while (g_running) {
        memset(&msg, 0, sizeof(msg));

        ret = ex_channel_poll(g_tg_channel, &msg, 1000);
        if (ret > 0) {
            on_telegram_message(&msg, NULL);
        } else if (ret < 0) {
            /* Error — brief pause */
            struct timespec ts = {0, 500000000};
            nanosleep(&ts, NULL);
        }
    }

    /* Cleanup */
    printf("\n🛑 Shutting down...\n");

    if (g_ws_srv) {
        ex_websocket_stop(g_ws_srv);
        ex_websocket_destroy(g_ws_srv);
    }

    ex_tool_registry_destroy(g_tool_registry);
    ex_channel_disconnect(g_tg_channel);
    ex_channel_destroy(g_tg_channel);
    ex_provider_destroy(g_provider);
    ex_gateway_destroy(gw);
    ex_config_free(config);

    printf("✅ Fastclaw shutdown complete.\n");
    return 0;
}
