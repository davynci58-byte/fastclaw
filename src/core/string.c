#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static __thread char ex_last_err[256];

const char* ex_last_error(void) {
    return ex_last_err;
}

static void set_error(const char* msg) {
    strncpy(ex_last_err, msg, sizeof(ex_last_err) - 1);
    ex_last_err[sizeof(ex_last_err) - 1] = '\0';
}

/* String */
ex_string_t ex_string_create(size_t cap) {
    ex_string_t s = {0};
    if (cap == 0) cap = 64;
    s.data = (char*)malloc(cap);
    if (s.data) {
        s.data[0] = '\0';
        s.len = 0;
        s.cap = cap;
    }
    return s;
}

void ex_string_free(ex_string_t* s) {
    if (s && s->data) {
        free(s->data);
        s->data = NULL;
        s->len = 0;
        s->cap = 0;
    }
}

int ex_string_append(ex_string_t* s, const char* data, size_t len) {
    if (!s || !data) { set_error("string_append: null args"); return EX_ERR_INVALID; }
    if (s->len + len + 1 > s->cap) {
        size_t new_cap = s->cap * 2;
        if (new_cap < s->len + len + 1) new_cap = s->len + len + 64;
        char* tmp = (char*)realloc(s->data, new_cap);
        if (!tmp) { set_error("string_append: realloc failed"); return EX_ERR_MEMORY; }
        s->data = tmp;
        s->cap = new_cap;
    }
    memcpy(s->data + s->len, data, len);
    s->len += len;
    s->data[s->len] = '\0';
    return EX_OK;
}

int ex_string_append_cstr(ex_string_t* s, const char* cstr) {
    if (!cstr) return EX_OK;
    return ex_string_append(s, cstr, strlen(cstr));
}

/* Buffer */
ex_buffer_t ex_buffer_create(size_t cap) {
    ex_buffer_t b = {0};
    if (cap == 0) cap = 64;
    b.data = (uint8_t*)malloc(cap);
    if (b.data) {
        b.cap = cap;
        b.len = 0;
    }
    return b;
}

void ex_buffer_free(ex_buffer_t* b) {
    if (b && b->data) {
        free(b->data);
        b->data = NULL;
        b->len = 0;
        b->cap = 0;
    }
}
