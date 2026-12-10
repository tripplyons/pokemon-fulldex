/* rpm_arena.c -- OS_AllocFromArenaLo and OS_AllocFromArenaHi that keep the alignment the caller asks for.
 *
 * libntr's port (os_arena.c, SDK_PORT) ignores `align`, so an odd-sized block (Heap_InitSystem's handle table:
 * 680 + 3 * HEAP_ID_MAX bytes) leaves the arena at an odd address and every heap after it starts there.
 * build_rp_mac.py renames the kit's two functions to rpm_raw_OS_AllocFromArena{Lo,Hi} and links these instead: the
 * DS SDK's own rounding (OSi_ROUND up for Lo, down for Hi).
 */
#include <stdint.h>
#include <stddef.h>

typedef int OSArenaId;
extern void *OS_GetArenaLo(OSArenaId id);
extern void *OS_GetArenaHi(OSArenaId id);
extern void OS_SetArenaLo(OSArenaId id, void *p);
extern void OS_SetArenaHi(OSArenaId id, void *p);

static uintptr_t up(uintptr_t p, uintptr_t a) { return a > 1 ? (p + a - 1) & ~(a - 1) : p; }
static uintptr_t down(uintptr_t p, uintptr_t a) { return a > 1 ? p & ~(a - 1) : p; }

void *OS_AllocFromArenaLo(OSArenaId id, uint32_t size, uint32_t align)
{
    uintptr_t lo = (uintptr_t)OS_GetArenaLo(id);
    if (!lo) return NULL;
    uintptr_t p = up(lo, align), end = up(p + size, align);
    if (end > (uintptr_t)OS_GetArenaHi(id)) return NULL;
    OS_SetArenaLo(id, (void *)end);
    return (void *)p;
}

void *OS_AllocFromArenaHi(OSArenaId id, uint32_t size, uint32_t align)
{
    uintptr_t hi = (uintptr_t)OS_GetArenaHi(id);
    if (!hi) return NULL;
    uintptr_t p = down(down(hi, align) - size, align);
    if (p < (uintptr_t)OS_GetArenaLo(id)) return NULL;
    OS_SetArenaHi(id, (void *)p);
    return (void *)p;
}
