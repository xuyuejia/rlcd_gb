/*
 * test_main.c — host 单测入口（无硬件）
 *
 * 极简自写断言框架，避免第三方依赖；后续引入 Unity 亦可替换。
 * 运行：cmake -S tests/host -B tests/host/build && cmake --build tests/host/build
 *       && tests/host/build/test_main
 */
#include <stdio.h>
#include <stdint.h>

#include "dither.h"

static int s_failures = 0;
static int s_checks = 0;

#define CHECK(cond) do { \
    s_checks++; \
    if (!(cond)) { \
        s_failures++; \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_EQ_INT(a, b) do { \
    s_checks++; \
    long _a = (long)(a), _b = (long)(b); \
    if (_a != _b) { \
        s_failures++; \
        printf("FAIL %s:%d  %s == %s (%ld != %ld)\n", __FILE__, __LINE__, #a, #b, _a, _b); \
    } \
} while (0)

/* 统计 8x8 块内黑像素密度 */
static int count_black(uint8_t gray)
{
    int n = 0;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            n += gb_dither_pixel(gray, (uint8_t)x, (uint8_t)y);
        }
    }
    return n;
}

static void test_dither_extremes(void)
{
    /* 极值必须是纯色 */
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            CHECK_EQ_INT(gb_dither_pixel(0, (uint8_t)x, (uint8_t)y), 0);
            CHECK_EQ_INT(gb_dither_pixel(3, (uint8_t)x, (uint8_t)y), 1);
        }
    }
}

static void test_dither_density(void)
{
    /* 中间灰阶密度应近似 1/3 和 2/3（允许 ±8 偏差） */
    int n1 = count_black(1);
    int n2 = count_black(2);
    printf("info: gray=1 -> %d/64 black, gray=2 -> %d/64 black\n", n1, n2);
    CHECK(n1 >= 12 && n1 <= 22);   /* 期望 ~21 */
    CHECK(n2 >= 32 && n2 <= 44);   /* 期望 ~43 */
}

int main(void)
{
    printf("=== host unit tests ===\n");
    test_dither_extremes();
    test_dither_density();

    if (s_failures == 0) {
        printf("ALL PASS (%d checks)\n", s_checks);
        return 0;
    }
    printf("FAILURES: %d / %d checks\n", s_failures, s_checks);
    return 1;
}
