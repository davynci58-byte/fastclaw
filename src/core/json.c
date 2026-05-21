#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <math.h>

/* Recursive descent JSON parser */
typedef struct {
    const char* p;
    const char* end;
    int line;
    int col;
} json_ctx_t;

static void json_skip_ws(json_ctx_t* c) {
    while (c->p < c->end && isspace((unsigned char)*c->p)) {
        if (*c->p == '\n') { c->line++; c->col = 1; }
        else c->col++;
        c->p++;
    }
}

static int json_peek(json_ctx_t* c) {
    json_skip_ws(c);
    return c->p < c->end ? (unsigned char)*c->p : EOF;
}

static int json_advance(json_ctx_t* c) {
    int ch = json_peek(c);
    if (ch != EOF) {
        if (*c->p == '\n') { c->line++; c->col = 1; }
        else c->col++;
        c->p++;
    }
    return ch;
}

static int json_expect(json_ctx_t* c, int expected) {
    int ch = json_advance(c);
    if (ch != expected) return -1;
    return 0;
}

static ex_json_t* json_parse_value(json_ctx_t* c);

static ex_json_t* json_new(ex_json_type_t type) {
    ex_json_t* j = (ex_json_t*)calloc(1, sizeof(ex_json_t));
    if (!j) return NULL;
    j->type = type;
    return j;
}

static char* json_parse_string_raw(json_ctx_t* c, size_t* out_len) {
    if (json_advance(c) != '"') return NULL; /* consume opening quote */

    /* Count first */
    size_t cap = 64, len = 0;
    char* buf = (char*)malloc(cap);
    if (!buf) return NULL;

    while (c->p < c->end) {
        int ch = *c->p;
        if (ch == '"') {
            c->p++; c->col++;
            buf[len] = '\0';
            if (out_len) *out_len = len;
            return buf;
        }
        if (ch == '\\') {
            c->p++; c->col++;
            if (c->p >= c->end) goto err;
            switch (*c->p) {
                case '"':  ch = '"'; break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/'; break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                case 'u': {
                    /* crude: skip 4 hex digits, output '?' */
                    c->p++; c->col++;
                    for (int i = 0; i < 4 && c->p < c->end; i++) { c->p++; c->col++; }
                    ch = '?';
                    goto add;
                }
                default: goto err;
            }
            c->p++; c->col++;
        } else if ((unsigned char)ch < 0x20) {
            goto err; /* control chars */
        } else {
            c->p++; c->col++;
        }
add:
        if (len + 2 > cap) {
            cap *= 2;
            char* tmp = (char*)realloc(buf, cap);
            if (!tmp) goto err;
            buf = tmp;
        }
        buf[len++] = (char)ch;
    }

err:
    free(buf);
    return NULL;
}

static ex_json_t* json_parse_string(json_ctx_t* c) {
    size_t len;
    char* s = json_parse_string_raw(c, &len);
    if (!s) return NULL;
    ex_json_t* j = json_new(EX_JSON_STRING);
    if (!j) { free(s); return NULL; }
    j->s.data = s;
    j->s.len = len;
    j->s.cap = len + 1;
    return j;
}

static ex_json_t* json_parse_number(json_ctx_t* c) {
    const char* start = c->p;
    int is_float = 0;

    if (*c->p == '-') c->p++;
    while (c->p < c->end && isdigit((unsigned char)*c->p)) c->p++;
    if (c->p < c->end && *c->p == '.') {
        is_float = 1;
        c->p++;
        while (c->p < c->end && isdigit((unsigned char)*c->p)) c->p++;
    }
    if (c->p < c->end && (*c->p == 'e' || *c->p == 'E')) {
        is_float = 1;
        c->p++;
        if (c->p < c->end && (*c->p == '+' || *c->p == '-')) c->p++;
        while (c->p < c->end && isdigit((unsigned char)*c->p)) c->p++;
    }

    size_t len = (size_t)(c->p - start);
    char buf[128];
    if (len >= sizeof(buf)) return NULL;
    memcpy(buf, start, len);
    buf[len] = '\0';

    ex_json_t* j = json_new(is_float ? EX_JSON_FLOAT : EX_JSON_INT);
    if (!j) return NULL;
    if (is_float)
        j->f = atof(buf);
    else
        j->i = (int64_t)atoll(buf);
    return j;
}

static ex_json_t* json_parse_array(json_ctx_t* c) {
    if (json_expect(c, '[') < 0) return NULL;
    ex_json_t* j = json_new(EX_JSON_ARRAY);
    if (!j) return NULL;

    if (json_peek(c) == ']') {
        json_advance(c);
        return j;
    }

    size_t cap = 8;
    j->array.items = (ex_json_t**)calloc(cap, sizeof(ex_json_t*));
    if (!j->array.items) { free(j); return NULL; }

    for (;;) {
        ex_json_t* val = json_parse_value(c);
        if (!val) { ex_json_free(j); return NULL; }
        if (j->array.count >= cap) {
            cap *= 2;
            ex_json_t** tmp = (ex_json_t**)realloc(j->array.items, cap * sizeof(ex_json_t*));
            if (!tmp) { ex_json_free(j); return NULL; }
            j->array.items = tmp;
            j->array.cap = cap;
        }
        j->array.items[j->array.count++] = val;

        int ch = json_peek(c);
        if (ch == ']') { json_advance(c); return j; }
        if (ch != ',') { ex_json_free(j); return NULL; }
        json_advance(c);
    }
}

static ex_json_t* json_parse_object(json_ctx_t* c) {
    if (json_expect(c, '{') < 0) return NULL;
    ex_json_t* j = json_new(EX_JSON_OBJECT);
    if (!j) return NULL;

    if (json_peek(c) == '}') {
        json_advance(c);
        return j;
    }

    size_t cap = 8;
    j->object.keys = (ex_string_t*)calloc(cap, sizeof(ex_string_t));
    j->object.values = (ex_json_t**)calloc(cap, sizeof(ex_json_t*));
    if (!j->object.keys || !j->object.values) { ex_json_free(j); return NULL; }

    for (;;) {
        size_t key_len;
        char* key = json_parse_string_raw(c, &key_len);
        if (!key) { ex_json_free(j); return NULL; }
        if (json_expect(c, ':') < 0) { free(key); ex_json_free(j); return NULL; }

        ex_json_t* val = json_parse_value(c);
        if (!val) { free(key); ex_json_free(j); return NULL; }

        if (j->object.count >= cap) {
            cap *= 2;
            ex_string_t* ktmp = (ex_string_t*)realloc(j->object.keys, cap * sizeof(ex_string_t));
            ex_json_t** vtmp = (ex_json_t**)realloc(j->object.values, cap * sizeof(ex_json_t*));
            if (!ktmp || !vtmp) { ex_json_free(j); return NULL; }
            j->object.keys = ktmp;
            j->object.values = vtmp;
            j->object.cap = cap;
        }

        j->object.keys[j->object.count].data = key;
        j->object.keys[j->object.count].len = key_len;
        j->object.keys[j->object.count].cap = key_len + 1;
        j->object.values[j->object.count] = val;
        j->object.count++;

        int ch = json_peek(c);
        if (ch == '}') { json_advance(c); return j; }
        if (ch != ',') { ex_json_free(j); return NULL; }
        json_advance(c);
    }
}

static ex_json_t* json_parse_value(json_ctx_t* c) {
    int ch = json_peek(c);
    switch (ch) {
        case '"': return json_parse_string(c);
        case '{': return json_parse_object(c);
        case '[': return json_parse_array(c);
        case 't': /* true */
            if (c->end - c->p >= 4 && memcmp(c->p, "true", 4) == 0) {
                c->p += 4; ex_json_t* j = json_new(EX_JSON_BOOL); if (j) j->b = 1; return j;
            }
            return NULL;
        case 'f': /* false */
            if (c->end - c->p >= 5 && memcmp(c->p, "false", 5) == 0) {
                c->p += 5; return json_new(EX_JSON_BOOL);
            }
            return NULL;
        case 'n': /* null */
            if (c->end - c->p >= 4 && memcmp(c->p, "null", 4) == 0) {
                c->p += 4; return json_new(EX_JSON_NULL);
            }
            return NULL;
        default:
            if (ch == '-' || isdigit(ch)) return json_parse_number(c);
            return NULL;
    }
}

ex_json_t* ex_json_parse(const char* str, size_t len) {
    if (!str) return NULL;
    if (len == 0) len = strlen(str);
    json_ctx_t ctx = {str, str + len, 1, 1};
    return json_parse_value(&ctx);
}

void ex_json_free(ex_json_t* j) {
    if (!j) return;
    switch (j->type) {
        case EX_JSON_STRING:
            free(j->s.data);
            break;
        case EX_JSON_ARRAY:
            for (size_t i = 0; i < j->array.count; i++)
                ex_json_free(j->array.items[i]);
            free(j->array.items);
            break;
        case EX_JSON_OBJECT:
            for (size_t i = 0; i < j->object.count; i++) {
                free(j->object.keys[i].data);
                ex_json_free(j->object.values[i]);
            }
            free(j->object.keys);
            free(j->object.values);
            break;
        default: break;
    }
    free(j);
}

/* Stringification */
static int json_stringify_value(const ex_json_t* j, ex_string_t* out);

static int json_stringify_string(const char* s, size_t len, ex_string_t* out) {
    int r = ex_string_append(out, "\"", 1);
    if (r < 0) return r;
    for (size_t i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        switch (ch) {
            case '"':  r = ex_string_append(out, "\\\"", 2); break;
            case '\\': r = ex_string_append(out, "\\\\", 2); break;
            case '\b': r = ex_string_append(out, "\\b", 2); break;
            case '\f': r = ex_string_append(out, "\\f", 2); break;
            case '\n': r = ex_string_append(out, "\\n", 2); break;
            case '\r': r = ex_string_append(out, "\\r", 2); break;
            case '\t': r = ex_string_append(out, "\\t", 2); break;
            default:
                if (ch < 0x20) {
                    char hex[8];
                    snprintf(hex, sizeof(hex), "\\u%04x", ch);
                    r = ex_string_append(out, hex, 6);
                } else {
                    r = ex_string_append(out, (const char*)&ch, 1);
                }
                break;
        }
        if (r < 0) return r;
    }
    return ex_string_append(out, "\"", 1);
}

static int json_stringify_value(const ex_json_t* j, ex_string_t* out) {
    if (!j) return ex_string_append(out, "null", 4);
    char buf[64];
    int r;

    switch (j->type) {
        case EX_JSON_NULL:
            return ex_string_append(out, "null", 4);
        case EX_JSON_BOOL:
            return ex_string_append(out, j->b ? "true" : "false", j->b ? 4 : 5);
        case EX_JSON_INT:
            r = snprintf(buf, sizeof(buf), "%lld", (long long)j->i);
            return ex_string_append(out, buf, (size_t)r);
        case EX_JSON_FLOAT:
            r = snprintf(buf, sizeof(buf), "%g", j->f);
            return ex_string_append(out, buf, (size_t)r);
        case EX_JSON_STRING:
            return json_stringify_string(j->s.data, j->s.len, out);
        case EX_JSON_ARRAY: {
            ex_string_append(out, "[", 1);
            for (size_t i = 0; i < j->array.count; i++) {
                if (i > 0) ex_string_append(out, ",", 1);
                json_stringify_value(j->array.items[i], out);
            }
            return ex_string_append(out, "]", 1);
        }
        case EX_JSON_OBJECT: {
            ex_string_append(out, "{", 1);
            for (size_t i = 0; i < j->object.count; i++) {
                if (i > 0) ex_string_append(out, ",", 1);
                json_stringify_string(j->object.keys[i].data, j->object.keys[i].len, out);
                ex_string_append(out, ":", 1);
                json_stringify_value(j->object.values[i], out);
            }
            return ex_string_append(out, "}", 1);
        }
    }
    return EX_OK;
}

ex_string_t ex_json_stringify(const ex_json_t* j) {
    ex_string_t s = ex_string_create(256);
    if (j) json_stringify_value(j, &s);
    else ex_string_append_cstr(&s, "null");
    return s;
}
