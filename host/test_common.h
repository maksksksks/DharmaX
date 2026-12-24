#pragma once
#include <stdio.h>
#include <stdlib.h>
static int g_checks = 0, g_fails = 0;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fails++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define TEST_DONE() do { printf("%s: %d проверок, %d ошибок\n", __FILE__, g_checks, g_fails); return g_fails ? 1 : 0; } while (0)
