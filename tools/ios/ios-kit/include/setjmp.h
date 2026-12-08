/* FullDex, Put On My iPhone (native DS): setjmp.h (no Apple SDK): iOS's jmp_buf (_JBLEN ints). */
#pragma once
#if defined(__aarch64__)
typedef int jmp_buf[48];
#else
typedef int jmp_buf[37];   /* x86_64 (the simulator on an Intel Mac) */
#endif
int setjmp(jmp_buf);
void longjmp(jmp_buf, int) __attribute__((noreturn));
