/* FullDex, Put On My iPhone (native DS): assert.h (no Apple SDK). The check calls iOS's own report. */
#pragma once
void __assert_rtn(const char *, const char *, int, const char *) __attribute__((noreturn));
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#define assert(e) (__builtin_expect(!(e), 0) ? __assert_rtn(__func__, __FILE__, __LINE__, #e) : (void)0)
#endif
#define static_assert _Static_assert
