#ifndef _PC_SYS_TYPES_H
#define _PC_SYS_TYPES_H

#include_next <sys/types.h>

#ifndef _UCHAR_T
#define _UCHAR_T
typedef unsigned char u_char;
#endif
#ifndef _USHORT_T
#define _USHORT_T
typedef unsigned short u_short;
#endif
#ifndef _UINT_T
#define _UINT_T
typedef unsigned int u_int;
#endif
#ifndef _ULONG_T
#define _ULONG_T
typedef unsigned long u_long;
#endif

typedef char *caddr_t;

#endif /* _PC_SYS_TYPES_H */
