#pragma once
#include <cstdio>
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #expr); return 1; } } while (0)
