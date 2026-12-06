#ifndef TUTIL_H
#define TUTIL_H

#include <stddef.h>
#include <stdint.h>

#if defined(__GNUC__) || defined(__clang__)
#define BSWAP16(i) __builtin_bswap16((i))
#define BSWAP32(i) __builtin_bswap32((i))
#define BSWAP64(i) __builtin_bswap64((i))
#define UNUSED __attribute__((unused))
#define SQISIGN_NOINLINE __attribute__((noinline))
#define SQISIGN_CLZ64(i) __builtin_clzll((i))
#define SQISIGN_CLRSB64(i) __builtin_clrsbll((i))
#elif defined(_MSC_VER)
#include <intrin.h>
#define BSWAP16(i) _byteswap_ushort((i))
#define BSWAP32(i) _byteswap_ulong((i))
#define BSWAP64(i) _byteswap_uint64((i))
#define UNUSED
#define SQISIGN_NOINLINE __declspec(noinline)

// Match the nonzero-input contract of __builtin_clzll.
static inline int
SQISIGN_CLZ64(uint64_t value)
{
    unsigned long highest_bit;
    _BitScanReverse64(&highest_bit, value);
    return 63 - (int)highest_bit;
}

static inline int
SQISIGN_CLRSB64(int64_t value)
{
    uint64_t sign_mask = 0 - ((uint64_t)value >> 63);
    uint64_t magnitude_bits = (uint64_t)value ^ sign_mask;
    int nonzero = (int)((magnitude_bits | (0 - magnitude_bits)) >> 63);
    return SQISIGN_CLZ64(magnitude_bits | 1) - nonzero;
}
#else
#define BSWAP16(i) ((((i) >> 8) & 0xff) | (((i) & 0xff00) << 8))
#define BSWAP32(i) ((((i) >> 24) & 0xff) | (((i) >> 8) & 0xff00) | (((i) & 0xff00) << 8) | ((i) << 24))
#define BSWAP64(i) ((BSWAP32((i) >> 32) & 0xffffffff) | (BSWAP32(i) << 32))
#define UNUSED
#endif

// MSVC implements C11 without variable-length arrays. The temporary
// workspaces have the same sizes on both compiler paths.
#if defined(_MSC_VER)
#include <malloc.h>
#define SQISIGN_STACK_ARRAY(T, name, count) T *name = _alloca(sizeof(T) * (size_t)(count))
#elif defined(__STDC_NO_VLA__) && __STDC_NO_VLA__
#include <alloca.h>
#define SQISIGN_STACK_ARRAY(T, name, count) T *name = alloca(sizeof(T) * (size_t)(count))
#else
#define SQISIGN_STACK_ARRAY(T, name, count) T name[count]
#endif

// Thread-storage-duration qualifier for state that must not be shared between concurrent operations.
//
// Define SQISIGN_SINGLE_THREADED to compile it away: the C11 thread-local machinery is too expensive on embedded
// targets, which are usually single-threaded anyway. Opt-out: if not defined, it is multithreaded-safe.
#if defined(SQISIGN_SINGLE_THREADED)
#define SQISIGN_THREAD_LOCAL
#elif defined(_MSC_VER)
#define SQISIGN_THREAD_LOCAL __declspec(thread)
#else
#define SQISIGN_THREAD_LOCAL _Thread_local
#endif

// fallback when the build system sets no radix: 64-bit limbs need a 128-bit type
#if !defined(RADIX_32) && !defined(RADIX_64)
#if defined(__SIZEOF_INT128__)
#define RADIX_64
#else
#define RADIX_32
#endif
#endif

#if defined(RADIX_64)
typedef uint64_t digit_t;
typedef int64_t sdigit_t;
__extension__ typedef __uint128_t ddigit_t;
__extension__ typedef __int128_t sddigit_t;
#define RADIX 64
#define LOG2RADIX 6
#define BSWAP_DIGIT(i) BSWAP64(i)
#elif defined(RADIX_32)
typedef uint32_t digit_t;
typedef int32_t sdigit_t;
typedef uint64_t ddigit_t;
typedef int64_t sddigit_t;
#define RADIX 32
#define LOG2RADIX 5
#define BSWAP_DIGIT(i) BSWAP32(i)
#else
#error "Radix must be 32bit or 64 bit"
#endif

#endif
