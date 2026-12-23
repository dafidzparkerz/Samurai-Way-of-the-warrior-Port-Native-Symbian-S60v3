/* String functions for the Symbian build (symbian/src/slibc.cpp); memcpy, memmove and memset come from euser. */
#ifndef SAM_STRING_H
#define SAM_STRING_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
size_t strlen(const char *s); int strcmp(const char *a, const char *b); int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s); char *strncpy(char *d, const char *s, size_t n); char *strchr(const char *s, int c);
int memcmp(const void *a, const void *b, size_t n);
#ifndef __E32CMN_H__
void *memcpy(void *d, const void *s, size_t n); void *memmove(void *d, const void *s, size_t n); void *memset(void *d, int c, size_t n);
#endif
#ifdef __cplusplus
}
#endif
#endif
