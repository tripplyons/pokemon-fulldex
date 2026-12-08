/* Native DS on iOS, linking test: stands in for FullDex for iPhone. It exports two functions the
 * way FullDex will export the DS host's, loads each test game library from the app's Frameworks
 * and calls it. Prints PASS or FAIL per library; the exit code is the number of failures. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <mach-o/dyld.h>
#include <libgen.h>
#include <stdlib.h>

/* What it prints also goes to Documents/ndslinktest.txt in its data folder, which the workflow reads
 * (a program with no window of its own may have no console to print to). */
static FILE *g_out;
#define SAY(...) do { printf(__VA_ARGS__); if (g_out) fprintf(g_out, __VA_ARGS__); } while (0)

__attribute__((used, visibility("default"))) int fdx_host_add(int a, int b) { return a + b; }
__attribute__((used, visibility("default"))) void fdx_host_log(const char* s) { SAY("  %s\n", s); }

int main(void)
{
    static const char* names[] = { "game_bundle", "game_lookup" };
    char exe[1024]; uint32_t n = sizeof exe;
    _NSGetExecutablePath(exe, &n);
    const char* dir = dirname(exe);
    int failed = 0;
    char outp[1024];
    const char *home = getenv("HOME");
    snprintf(outp, sizeof outp, "%s/Documents/ndslinktest.txt", home ? home : ".");
    g_out = fopen(outp, "w");
    for (int i = 0; i < 2; i++)
    {
        char path[1200];
        snprintf(path, sizeof path, "%s/Frameworks/%s.framework/%s", dir, names[i], names[i]);
        void* h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        if (!h) { SAY("FAIL %s: %s\n", names[i], dlerror()); failed++; continue; }
        int (*entry)(void) = (int (*)(void))dlsym(h, "fdx_game_entry");
        int r = entry ? entry() : -1;
        SAY("%s %s: returned %d\n", r == 42 ? "PASS" : "FAIL", names[i], r);
        failed += r != 42;
    }
    SAY("native-ds-link-test: %d failed\n", failed);
    if (g_out) fclose(g_out);
    fflush(stdout);
    return failed;
}
