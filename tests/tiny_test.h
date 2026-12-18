#ifndef TINY_TEST_H
#define TINY_TEST_H
#include <stdio.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define TEST_SUMMARY() do { \
    printf("%d checks, %d failures\n", g_checks, g_failures); \
    return g_failures ? 1 : 0; \
} while (0)

#endif
