#ifndef APEX_LIB_H
#define APEX_LIB_H
#include "types.h"

void *memset(void *dst, int value, usize count);
void *memcpy(void *dst, const void *src, usize count);
void *memmove(void *dst, const void *src, usize count);
int memcmp(const void *a, const void *b, usize n);
usize strlen(const char *s);
bool streq(const char *a, const char *b);
bool str_starts_with(const char *s, const char *prefix);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, usize n);
char *strcat(char *dst, const char *src);
i32 strcmp(const char *a, const char *b);
const char *strchr(const char *s, char c);
usize strlcpy(char *dst, const char *src, usize size);
bool strstr_ci(const char *haystack, const char *needle);

void itoa_u64(u64 value, char *out);
void itoa_i64(i64 value, char *out);
void itoa_hex(u64 value, int digits, char *out);
u64 atoi_u64(const char *s);
i32 kprintf(char *out, usize size, const char *fmt, ...);

#endif
