/* Native DS on iOS, linking test: stands in for a DS game library built on the player's PC
 * (freestanding, no Apple SDK). It calls FullDex (fdx_host_*) and one libc function. */
#include <stddef.h>
extern int fdx_host_add(int, int);
extern void fdx_host_log(const char*);
extern int snprintf(char*, size_t, const char*, ...);

__attribute__((visibility("default"))) int fdx_game_entry(void)
{
    char b[64];
    snprintf(b, sizeof b, "game: 2+3=%d", fdx_host_add(2, 3));
    fdx_host_log(b);
    return fdx_host_add(40, 2);
}
