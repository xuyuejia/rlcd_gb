/*
 * selftest.c — 设备自检协议实现
 */
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "selftest.h"

#define MAX_TESTS 24

typedef struct {
    char        name[24];
    selftest_fn_t fn;
} selftest_entry_t;

static selftest_entry_t s_tests[MAX_TESTS];
static int s_count = 0;

void selftest_register(const char *name, selftest_fn_t fn)
{
    if (s_count >= MAX_TESTS || name == NULL || fn == NULL) {
        ESP_LOGW("selftest", "register skipped (slot full or bad arg): %s", name ? name : "?");
        return;
    }
    snprintf(s_tests[s_count].name, sizeof(s_tests[s_count].name), "%s", name);
    s_tests[s_count].fn = fn;
    s_count++;
}

void selftest_run_all(void)
{
    printf("\n==== SELFTEST START (%d items) ====\n", s_count);
    int passed = 0;
    for (int i = 0; i < s_count; i++) {
        int rc = s_tests[i].fn();
        if (rc == 0) {
            printf("[SELFTEST] %s: PASS\n", s_tests[i].name);
            passed++;
        } else {
            printf("[SELFTEST] %s: FAIL (rc=%d)\n", s_tests[i].name, rc);
        }
    }
    printf("==== SELFTEST DONE: %d/%d PASSED ====\n", passed, s_count);
}

int selftest_cmd_handler(void)
{
    selftest_run_all();
    return 0;
}
