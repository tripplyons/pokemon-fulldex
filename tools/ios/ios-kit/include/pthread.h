/* FullDex, Put On My iPhone (native DS): pthread.h (no Apple SDK): only the types wasm2c's header
 * names, at iOS's own sizes, so the game's library and FullDex agree on every struct. */
#pragma once
typedef struct { long __sig; char __opaque[56]; } pthread_mutex_t;   /* __PTHREAD_MUTEX_SIZE__ 56 */
typedef struct { long __sig; char __opaque[40]; } pthread_cond_t;    /* __PTHREAD_COND_SIZE__ 40 */
typedef struct _opaque_pthread_t *pthread_t;
