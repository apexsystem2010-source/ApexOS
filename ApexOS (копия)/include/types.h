#ifndef APEX_TYPES_H
#define APEX_TYPES_H

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef signed char        i8;
typedef signed short       i16;
typedef signed int         i32;
typedef signed long long   i64;
typedef unsigned long      usize;
typedef int                bool;

#define true  1
#define false 0
#define NULL  ((void *)0)
#define PACKED __attribute__((packed))
#define ALIGNED(n) __attribute__((aligned(n)))

#endif
