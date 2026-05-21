#include "fastclaw/fastclaw.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

static int tests_passed = 0;
static int tests_failed = 0;

static void test_run(const char* name, int result) {
    printf("  %s: %s\n", name, result ? "PASS" : "FAIL");
    if (result) tests_passed++; else tests_failed++;
}

void test_string(void) {
    printf("\n=== String Tests ===\n");

    {
        ex_string_t s = ex_string_create(0);
        test_run("create and free", s.data != NULL && s.cap > 0 && s.len == 0);
        ex_string_free(&s);
    }
    {
        ex_string_t s = ex_string_create(4);
        int r = ex_string_append_cstr(&s, "hello");
        test_run("append cstr", r == EX_OK && s.len == 5 && strcmp(s.data, "hello") == 0);
        ex_string_free(&s);
    }
    {
        ex_string_t s = ex_string_create(4);
        ex_string_append_cstr(&s, "a");
        ex_string_append_cstr(&s, "b");
        ex_string_append_cstr(&s, "c");
        test_run("append multiple", s.len == 3 && strcmp(s.data, "abc") == 0);
        ex_string_free(&s);
    }
    {
        ex_string_t s = {0};
        ex_string_free(&s);
        test_run("free null", 1);
    }
}

void test_json(void) {
    printf("\n=== JSON Tests ===\n");

    ex_json_t* j;

    j = ex_json_parse("null", 4);
    test_run("parse null", j != NULL && j->type == EX_JSON_NULL);
    ex_json_free(j);

    j = ex_json_parse("true", 4);
    test_run("parse true", j != NULL && j->type == EX_JSON_BOOL && j->b == 1);
    ex_json_free(j);

    j = ex_json_parse("false", 5);
    test_run("parse false", j && j->type == EX_JSON_BOOL && j->b == 0);
    ex_json_free(j);

    j = ex_json_parse("42", 2);
    test_run("parse integer", j && j->type == EX_JSON_INT && j->i == 42);
    ex_json_free(j);

    j = ex_json_parse("-17", 3);
    test_run("parse negative", j && j->type == EX_JSON_INT && j->i == -17);
    ex_json_free(j);

    j = ex_json_parse("3.14", 4);
    test_run("parse float", j && j->type == EX_JSON_FLOAT && j->f > 3.13 && j->f < 3.15);
    ex_json_free(j);

    j = ex_json_parse("\"hello\"", 7);
    test_run("parse string", j && j->type == EX_JSON_STRING && j->s.len == 5 && strcmp(j->s.data, "hello") == 0);
    ex_json_free(j);

    j = ex_json_parse("\"he\\\"llo\"", 10);
    test_run("parse escape", j && j->type == EX_JSON_STRING && strcmp(j->s.data, "he\"llo") == 0);
    ex_json_free(j);

    j = ex_json_parse("[]", 2);
    test_run("parse empty array", j && j->type == EX_JSON_ARRAY && j->array.count == 0);
    ex_json_free(j);

    j = ex_json_parse("[1,2,3]", 7);
    test_run("parse array", j && j->type == EX_JSON_ARRAY && j->array.count == 3 &&
             j->array.items[0]->i == 1 && j->array.items[1]->i == 2);
    ex_json_free(j);

    j = ex_json_parse("{}", 2);
    test_run("parse empty object", j && j->type == EX_JSON_OBJECT && j->object.count == 0);
    ex_json_free(j);

    j = ex_json_parse("{\"a\":1,\"b\":\"hello\"}", 19);
    test_run("parse object", j && j->type == EX_JSON_OBJECT && j->object.count == 2);
    ex_json_free(j);

    j = ex_json_parse("{\"outer\":{\"inner\":[1,2,3]}}", 29);
    test_run("parse nested", j && j->type == EX_JSON_OBJECT && j->object.count == 1);
    ex_json_free(j);

    j = ex_json_parse("{\"name\":\"test\",\"value\":42}", 26);
    ex_string_t s = ex_json_stringify(j);
    test_run("stringify", j != NULL && s.data != NULL);
    ex_string_free(&s);
    ex_json_free(j);
}

void test_config(void) {
    printf("\n=== Config Tests ===\n");

    FILE* f = fopen("/tmp/fastclaw_test.conf", "w");
    if (f) {
        fprintf(f, "# test config\n");
        fprintf(f, "port = 8080\n");
        fprintf(f, "name = \"fastclaw\"\n");
        fprintf(f, "[provider]\n");
        fprintf(f, "model = gpt-4o\n");
        fprintf(f, "key = sk-123\n");
        fclose(f);
    }

    ex_config_t* cfg = ex_config_load("/tmp/fastclaw_test.conf");
    test_run("load config", cfg != NULL);

    if (cfg) {
        const char* port = ex_config_get(cfg, "port", "default");
        const char* model = ex_config_get(cfg, "provider.model", "default");
        const char* missing = ex_config_get(cfg, "nope", "fallback");
        test_run("get values", port && strcmp(port, "8080") == 0 &&
                 model && strcmp(model, "gpt-4o") == 0 &&
                 missing && strcmp(missing, "fallback") == 0);
        ex_config_free(cfg);
    }

    unlink("/tmp/fastclaw_test.conf");
}

void test_registry(void) {
    printf("\n=== Registry Tests ===\n");

    ex_provider_registry_t* reg = ex_provider_registry_create();
    test_run("create/destroy", reg != NULL);

    ex_provider_openai_register(reg);
    test_run("register provider", 1);

    ex_config_t* cfg = ex_config_load("/nonexistent");
    ex_provider_t* p = ex_provider_create(reg, "openai", cfg);
    test_run("create provider instance", p != NULL);

    ex_provider_destroy(p);
    ex_config_free(cfg);
    ex_provider_registry_destroy(reg);
}

int main(void) {
    printf("Fastclaw v%d.%d.%d Core Tests\n",
           FASTCLAW_VERSION_MAJOR,
           FASTCLAW_VERSION_MINOR,
           FASTCLAW_VERSION_PATCH);

    test_string();
    test_json();
    test_config();
    test_registry();

    printf("\n=== Results: %d passed, %d failed ===\n", tests_passed, tests_failed);
    return tests_failed > 0 ? 1 : 0;
}
