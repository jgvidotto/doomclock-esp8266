#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
int doom_printf(const char *fmt, ...);
#ifdef __cplusplus
}
#endif
#define printf doom_printf
