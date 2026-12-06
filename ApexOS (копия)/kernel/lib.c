#include "lib.h"

void *memset(void *dst, int value, usize count) {
    u8 *p = (u8 *)dst;
    for (usize i = 0; i < count; ++i) p[i] = (u8)value;
    return dst;
}

void *memcpy(void *dst, const void *src, usize count) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    for (usize i = 0; i < count; ++i) d[i] = s[i];
    return dst;
}

void *memmove(void *dst, const void *src, usize count) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    if (d == s || !count) return dst;
    if (d < s) { for (usize i = 0; i < count; ++i) d[i] = s[i]; }
    else { for (usize i = count; i > 0; --i) d[i - 1] = s[i - 1]; }
    return dst;
}

int memcmp(const void *a, const void *b, usize n) {
    const u8 *x = (const u8 *)a, *y = (const u8 *)b;
    for (usize i = 0; i < n; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

usize strlen(const char *s) {
    usize n = 0;
    while (s[n]) ++n;
    return n;
}

bool streq(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

bool str_starts_with(const char *s, const char *prefix) {
    while (*prefix) if (*s++ != *prefix++) return false;
    return true;
}

char *strcpy(char *dst, const char *src) {
    char *d = dst;
    while ((*d++ = *src++)) { }
    return dst;
}

char *strncpy(char *dst, const char *src, usize n) {
    usize i = 0;
    for (; i < n && src[i]; ++i) dst[i] = src[i];
    for (; i < n; ++i) dst[i] = '\0';
    return dst;
}

char *strcat(char *dst, const char *src) {
    strcpy(dst + strlen(dst), src);
    return dst;
}

i32 strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (u8)*a - (u8)*b;
}

const char *strchr(const char *s, char c) {
    for (; *s; ++s) if (*s == c) return s;
    return NULL;
}

usize strlcpy(char *dst, const char *src, usize size) {
    usize i = 0;
    if (size) { for (; i + 1 < size && src[i]; ++i) dst[i] = src[i]; dst[i] = '\0'; }
    return strlen(src);
}

void itoa_u64(u64 value, char *out) {
    char b[24]; int n = 0;
    if (!value) { out[0] = '0'; out[1] = 0; return; }
    while (value) { b[n++] = (char)('0' + value % 10); value /= 10; }
    int i = 0;
    while (n) out[i++] = b[--n];
    out[i] = 0;
}

void itoa_i64(i64 value, char *out) {
    if (value < 0) { out[0] = '-'; itoa_u64((u64)(-value), out + 1); }
    else itoa_u64((u64)value, out);
}

void itoa_hex(u64 value, int digits, char *out) {
    const char *h = "0123456789ABCDEF";
    if (digits <= 0 || digits > 16) digits = 16;
    for (int i = digits - 1; i >= 0; --i) { out[i] = h[value & 0xF]; value >>= 4; }
    out[digits] = 0;
}

u64 atoi_u64(const char *s) {
    u64 v = 0;
    while (*s == ' ') ++s;
    while (*s >= '0' && *s <= '9') v = v * 10 + (u64)(*s++ - '0');
    return v;
}

/* Minimal printf: %s %c %d %u %x %016x (zero padded), %% */
static void emit_str(char *out, usize size, usize *pos, const char *s) {
    while (*s && *pos + 1 < size) out[(*pos)++] = *s++;
}

i32 kprintf(char *out, usize size, const char *fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    usize pos = 0;
    char num[32];
    while (*fmt && pos + 1 < size) {
        if (*fmt != '%') { out[pos++] = *fmt++; continue; }
        ++fmt;
        int zeros = 0;
        while (*fmt == '0') { zeros = 1; ++fmt; }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); ++fmt; }
        switch (*fmt) {
        case 's': emit_str(out, size, &pos, __builtin_va_arg(ap, const char *)); break;
        case 'c': out[pos++] = (char)__builtin_va_arg(ap, int); break;
        case 'd': itoa_i64(__builtin_va_arg(ap, i64), num); emit_str(out, size, &pos, num); break;
        case 'u': itoa_u64(__builtin_va_arg(ap, u64), num); emit_str(out, size, &pos, num); break;
        case 'x': {
            u32 v = __builtin_va_arg(ap, u32);
            itoa_hex(v, width ? width : 1, num);
            emit_str(out, size, &pos, num);
            break;
        }
        case 'p': {
            u64 v = (u64)(usize)__builtin_va_arg(ap, void *);
            itoa_hex(v, 16, num);
            emit_str(out, size, &pos, "0x");
            emit_str(out, size, &pos, num);
            break;
        }
        case '%': out[pos++] = '%'; break;
        default: out[pos++] = '%'; if (*fmt) out[pos++] = *fmt; break;
        }
        if (*fmt) ++fmt;
        (void)zeros;
    }
    out[pos] = 0;
    __builtin_va_end(ap);
    return (i32)pos;
}

/* Case-insensitive substring search, used by apm search and grep -i. */
bool strstr_ci(const char *haystack, const char *needle) {
    if (!needle || !*needle) return true;
    for (const char *h = haystack; *h; ++h) {
        const char *a = h, *b = needle;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
            if (ca != cb) break;
            ++a; ++b;
        }
        if (!*b) return true;
    }
    return false;
}
