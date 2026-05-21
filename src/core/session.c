#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SESSION_BUCKETS 256

typedef struct ex_session_entry {
    char id[128];
    ex_session_t* session;
    struct ex_session_entry* next;
} ex_session_entry_t;

struct ex_session {
    char id[128];
    char* context;        /* JSON-encoded message history */
    size_t context_len;
    char* system_prompt;
    char* provider;       /* Provider name */
    char* model;
    void* user_data;
};

struct ex_session_store {
    ex_session_entry_t* buckets[SESSION_BUCKETS];
    char* file_path;      /* Optional: file for persistence */
};

static unsigned long session_hash(const char* id) {
    unsigned long h = 5381;
    int c;
    while ((c = *id++)) h = ((h << 5) + h) + (unsigned char)c;
    return h % SESSION_BUCKETS;
}

/* Create */
ex_session_store_t* ex_session_store_create(const char* db_path) {
    ex_session_store_t* store = (ex_session_store_t*)calloc(1, sizeof(ex_session_store_t));
    if (!store) return NULL;
    if (db_path) {
        store->file_path = strdup(db_path);
        /* Could load from file here */
    }
    return store;
}

void ex_session_store_destroy(ex_session_store_t* store) {
    if (!store) return;
    for (int i = 0; i < SESSION_BUCKETS; i++) {
        ex_session_entry_t* e = store->buckets[i];
        while (e) {
            ex_session_entry_t* next = e->next;
            ex_session_free(e->session);
            free(e);
            e = next;
        }
    }
    free(store->file_path);
    free(store);
}

ex_session_t* ex_session_store_get(ex_session_store_t* store, const char* id) {
    if (!store || !id) return NULL;
    unsigned long h = session_hash(id);
    ex_session_entry_t* e = store->buckets[h];
    while (e) {
        if (strcmp(e->id, id) == 0)
            return e->session;
        e = e->next;
    }
    return NULL;
}

static ex_session_t* ex_session_alloc(const char* id) {
    ex_session_t* s = (ex_session_t*)calloc(1, sizeof(ex_session_t));
    if (!s) return NULL;
    strncpy(s->id, id, sizeof(s->id) - 1);
    return s;
}

void ex_session_free(ex_session_t* s) {
    if (!s) return;
    free(s->context);
    free(s->system_prompt);
    free(s->provider);
    free(s->model);
    free(s);
}

int ex_session_store_put(ex_session_store_t* store, ex_session_t* session) {
    if (!store || !session) return EX_ERR_INVALID;
    unsigned long h = session_hash(session->id);

    /* Check if exists, update in place */
    ex_session_entry_t* e = store->buckets[h];
    while (e) {
        if (strcmp(e->id, session->id) == 0) {
            /* Replace session */
            ex_session_free(e->session);
            e->session = session;
            return EX_OK;
        }
        e = e->next;
    }

    /* New entry */
    e = (ex_session_entry_t*)malloc(sizeof(ex_session_entry_t));
    if (!e) return EX_ERR_MEMORY;
    strncpy(e->id, session->id, sizeof(e->id) - 1);
    e->session = session;
    e->next = store->buckets[h];
    store->buckets[h] = e;
    return EX_OK;
}

int ex_session_store_delete(ex_session_store_t* store, const char* id) {
    if (!store || !id) return EX_ERR_INVALID;
    unsigned long h = session_hash(id);
    ex_session_entry_t** pp = &store->buckets[h];
    while (*pp) {
        if (strcmp((*pp)->id, id) == 0) {
            ex_session_entry_t* tmp = *pp;
            *pp = tmp->next;
            ex_session_free(tmp->session);
            free(tmp);
            return EX_OK;
        }
        pp = &(*pp)->next;
    }
    return EX_ERR_NOT_FOUND;
}

/* ex_session_t helper functions (for use by gateway) */
ex_session_t* ex_session_create(const char* id) {
    return ex_session_alloc(id);
}

void ex_session_set_context(ex_session_t* s, const char* ctx, size_t len) {
    if (!s) return;
    free(s->context);
    s->context = NULL;
    s->context_len = 0;
    if (ctx && len > 0) {
        s->context = (char*)malloc(len + 1);
        if (s->context) {
            memcpy(s->context, ctx, len);
            s->context[len] = '\0';
            s->context_len = len;
        }
    }
}

const char* ex_session_get_context(ex_session_t* s) {
    return s ? s->context : NULL;
}
