/*
 * websocket.c — WebSocket server for Fastclaw
 *
 * Uses libwebsockets to provide a WebSocket interface for external
 * clients to interact with the gateway.
 * License: MIT
 */

#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <libwebsockets.h>

/* ------------------------------------------------------------------ */
/* Internal structures                                                 */
/* ------------------------------------------------------------------ */

typedef struct ws_client {
    struct lws* wsi;
    struct ws_client* next;
} ws_client_t;

typedef struct {
    int          port;
    int          running;
    pthread_t    thread;
    pthread_mutex_t lock;

    struct lws_context* lws_ctx;

    /* Connected clients list */
    ws_client_t* clients;
    int          client_count;

    /* Incoming message queue */
    struct ws_msg {
        char* text;
        char* sender_id;
        struct ws_msg* next;
    } *msg_head, *msg_tail;

    /* Message handler for gateway integration */
    void (*handler)(const ex_message_t* msg, void* userdata);
    void* handler_userdata;

    /* lws_protocols array: [our protocol, NULL terminator] */
    struct lws_protocols protocols[2];
} ws_server_t;

/* ------------------------------------------------------------------ */
/* Per-session data                                                    */
/* ------------------------------------------------------------------ */

struct per_session_data {
    char buf[4096];
    size_t len;
};

/* Forward declaration */
static int ws_protocol_callback(struct lws* wsi, enum lws_callback_reasons reason,
                                void* user, void* in, size_t len);

/* ------------------------------------------------------------------ */
/* Create WebSocket server                                             */
/* ------------------------------------------------------------------ */

ws_server_t* ex_websocket_create(int port) {
    ws_server_t* srv = (ws_server_t*)calloc(1, sizeof(ws_server_t));
    if (!srv) return NULL;

    srv->port = port;
    srv->running = 0;
    pthread_mutex_init(&srv->lock, NULL);

    /* Set up protocol array */
    memset(srv->protocols, 0, sizeof(srv->protocols));
    srv->protocols[0].name = "fastclaw-ws";
    srv->protocols[0].callback = ws_protocol_callback;
    srv->protocols[0].per_session_data_size = sizeof(struct per_session_data);
    srv->protocols[0].rx_buffer_size = 4096;
    srv->protocols[0].id = 0;
    /* protocols[1] is NULL/invalid (zero-initialized terminator) */

    return srv;
}

/* ------------------------------------------------------------------ */
/* Broadcast text to all WebSocket clients                            */
/* ------------------------------------------------------------------ */

int ex_websocket_broadcast(ws_server_t* srv, const char* text) {
    if (!srv || !srv->running) return EX_ERR_INVALID;

    size_t len = strlen(text);
    unsigned char* buf = (unsigned char*)malloc(LWS_PRE + len);
    if (!buf) return EX_ERR_MEMORY;

    memcpy(buf + LWS_PRE, text, len);

    pthread_mutex_lock(&srv->lock);
    ws_client_t* c = srv->clients;
    while (c) {
        if (c->wsi) {
            lws_write(c->wsi, buf + LWS_PRE, len, LWS_WRITE_TEXT);
        }
        c = c->next;
    }
    pthread_mutex_unlock(&srv->lock);

    free(buf);
    return EX_OK;
}

/* ------------------------------------------------------------------ */
/* Send to a specific client                                           */
/* ------------------------------------------------------------------ */

int ex_websocket_send(ws_server_t* srv, struct lws* wsi, const char* text) {
    if (!srv || !wsi || !text) return EX_ERR_INVALID;

    size_t len = strlen(text);
    unsigned char* buf = (unsigned char*)malloc(LWS_PRE + len);
    if (!buf) return EX_ERR_MEMORY;

    memcpy(buf + LWS_PRE, text, len);
    lws_write(wsi, buf + LWS_PRE, len, LWS_WRITE_TEXT);
    free(buf);
    return EX_OK;
}

/* ------------------------------------------------------------------ */
/* Enqueue incoming message from WebSocket                            */
/* ------------------------------------------------------------------ */

static void ws_enqueue(ws_server_t* srv, const char* text, const char* sender) {
    struct ws_msg* m = (struct ws_msg*)malloc(sizeof(struct ws_msg));
    if (!m) return;
    m->text = strdup(text);
    m->sender_id = strdup(sender ? sender : "ws:unknown");
    m->next = NULL;

    if (srv->msg_tail) {
        srv->msg_tail->next = m;
        srv->msg_tail = m;
    } else {
        srv->msg_head = srv->msg_tail = m;
    }

    /* If handler is set, dispatch directly */
    if (srv->handler) {
        ex_message_t msg;
        memset(&msg, 0, sizeof(msg));
        msg.type = EX_MSG_TEXT;
        msg.text = m->text;
        msg.chat_id = m->sender_id;
        msg.sender_id = m->sender_id;
        msg.provider = "websocket";
        srv->handler(&msg, srv->handler_userdata);
    }
}

/* ------------------------------------------------------------------ */
/* Protocol callback                                                    */
/* ------------------------------------------------------------------ */

static int ws_protocol_callback(struct lws* wsi, enum lws_callback_reasons reason,
                                void* user, void* in, size_t len) {
    struct per_session_data* pss = (struct per_session_data*)user;
    ws_server_t* srv = (ws_server_t*)lws_context_user(lws_get_context(wsi));

    switch (reason) {
    case LWS_CALLBACK_ESTABLISHED:
        ex_log(EX_LOG_INFO, "websocket: client connected");
        {
            ws_client_t* c = (ws_client_t*)malloc(sizeof(ws_client_t));
            if (c) {
                c->wsi = wsi;
                pthread_mutex_lock(&srv->lock);
                c->next = srv->clients;
                srv->clients = c;
                srv->client_count++;
                pthread_mutex_unlock(&srv->lock);
            }
        }
        break;

    case LWS_CALLBACK_CLOSED:
        ex_log(EX_LOG_INFO, "websocket: client disconnected");
        pthread_mutex_lock(&srv->lock);
        ws_client_t** cp = &srv->clients;
        while (*cp) {
            if ((*cp)->wsi == wsi) {
                ws_client_t* dead = *cp;
                *cp = dead->next;
                free(dead);
                srv->client_count--;
                break;
            }
            cp = &(*cp)->next;
        }
        pthread_mutex_unlock(&srv->lock);
        break;

    case LWS_CALLBACK_RECEIVE:
        if (len > 0 && in) {
            char* text = (char*)malloc(len + 1);
            if (text) {
                memcpy(text, in, len);
                text[len] = '\0';

                /* Get client identifier */
                char client_id[64];
                snprintf(client_id, sizeof(client_id), "ws:%p", (void*)wsi);

                ws_enqueue(srv, text, client_id);
                free(text);
            }
        }
        break;

    case LWS_CALLBACK_SERVER_WRITEABLE:
        break;

    default:
        break;
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Server thread                                                       */
/* ------------------------------------------------------------------ */

static void* ws_thread_func(void* arg) {
    ws_server_t* srv = (ws_server_t*)arg;

    struct lws_context_creation_info info;
    memset(&info, 0, sizeof(info));
    info.port = srv->port;
    info.protocols = srv->protocols;
    info.user = srv;
    info.gid = -1;
    info.uid = -1;
    info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;

    srv->lws_ctx = lws_create_context(&info);
    if (!srv->lws_ctx) {
        ex_log(EX_LOG_ERROR, "websocket: failed to create context on port %d", srv->port);
        return NULL;
    }

    ex_log(EX_LOG_INFO, "websocket: server listening on ws://0.0.0.0:%d", srv->port);

    srv->running = 1;
    while (srv->running) {
        lws_service(srv->lws_ctx, 50);
    }

    lws_context_destroy(srv->lws_ctx);
    srv->lws_ctx = NULL;
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Start/stop                                                          */
/* ------------------------------------------------------------------ */

int ex_websocket_start(ws_server_t* srv) {
    if (!srv) return EX_ERR_INVALID;
    if (pthread_create(&srv->thread, NULL, ws_thread_func, srv) != 0) {
        return EX_ERR_IO;
    }
    return EX_OK;
}

int ex_websocket_stop(ws_server_t* srv) {
    if (!srv) return EX_ERR_INVALID;
    srv->running = 0;
    if (srv->lws_ctx) {
        lws_cancel_service(srv->lws_ctx);
    }
    pthread_join(srv->thread, NULL);
    return EX_OK;
}

void ex_websocket_destroy(ws_server_t* srv) {
    if (!srv) return;

    /* Cleanup clients */
    ws_client_t* c = srv->clients;
    while (c) {
        ws_client_t* next = c->next;
        free(c);
        c = next;
    }

    /* Cleanup message queue */
    struct ws_msg* m = srv->msg_head;
    while (m) {
        struct ws_msg* next = m->next;
        free(m->text);
        free(m->sender_id);
        free(m);
        m = next;
    }

    pthread_mutex_destroy(&srv->lock);
    free(srv);
}

/* ------------------------------------------------------------------ */
/* Poll for incoming WebSocket messages                                */
/* ------------------------------------------------------------------ */

int ex_websocket_poll(ws_server_t* srv, ex_message_t* msg, int timeout_ms) {
    if (!srv || !msg) return 0;

    /* Non-blocking: check queue */
    if (srv->msg_head) {
        struct ws_msg* m = srv->msg_head;
        srv->msg_head = m->next;
        if (!srv->msg_head) srv->msg_tail = NULL;

        msg->type = EX_MSG_TEXT;
        msg->text = m->text;  /* Caller owns this now */
        msg->sender_id = m->sender_id;
        msg->chat_id = m->sender_id;
        msg->provider = "websocket";
        free(m);
        return 1;
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Set handler                                                         */
/* ------------------------------------------------------------------ */

void ex_websocket_set_handler(ws_server_t* srv,
                              void (*handler)(const ex_message_t* msg, void* userdata),
                              void* userdata) {
    if (!srv) return;
    srv->handler = handler;
    srv->handler_userdata = userdata;
}
