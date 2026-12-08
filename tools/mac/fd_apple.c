/* FullDex: glibc's fopencookie on Apple's systems (a Mac's and an iPhone's) and older Androids, with their funopen. libntr's fs reads the
 * ROM's files through it (fs_file.c's FdCookieIo, glibc's layout). Part of the Mac and iPhone libntr kits. */
#include <stdio.h>
#include <stdlib.h>
#if defined(__ANDROID__)   /* (in Android's C library from the start; its header declares it only for BSD source) */
FILE *funopen(const void *, int (*)(void *, char *, int), int (*)(void *, const char *, int), fpos_t (*)(void *, fpos_t, int), int (*)(void *));
#endif

typedef struct {
  long (*read)(void *, char *, size_t);
  long (*write)(void *, const char *, size_t);
  int (*seek)(void *, long long *, int);
  int (*close)(void *);
} FdCookieIo;
typedef struct { void *c; FdCookieIo io; } FdCookie;

static int fd_read(void *p, char *b, int n) { FdCookie *k = (FdCookie *)p; return (int)k->io.read(k->c, b, (size_t)n); }
static int fd_write(void *p, const char *b, int n) { FdCookie *k = (FdCookie *)p; return (int)k->io.write(k->c, b, (size_t)n); }
static fpos_t fd_seek(void *p, fpos_t o, int whence)
{
  FdCookie *k = (FdCookie *)p;
  long long x = (long long)o;
  return k->io.seek(k->c, &x, whence) != 0 ? (fpos_t)-1 : (fpos_t)x;
}
static int fd_close(void *p)
{
  FdCookie *k = (FdCookie *)p;
  const int r = k->io.close ? k->io.close(k->c) : 0;
  free(k);
  return r;
}

FILE *fopencookie(void *cookie, const char *mode, FdCookieIo io)
{
  (void)mode;
  FdCookie *k = (FdCookie *)malloc(sizeof *k);
  if (!k) return NULL;
  k->c = cookie; k->io = io;
  FILE *f = funopen(k, io.read ? fd_read : NULL, io.write ? fd_write : NULL, io.seek ? fd_seek : NULL, fd_close);
  if (!f) free(k);
  return f;
}
