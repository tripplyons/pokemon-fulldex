/* FullDex, Put On My iPhone (native DS): unistd.h (no Apple SDK): declarations only, iOS's numbers. */
#pragma once
#include <sys/types.h>
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
#define _SC_NPROCESSORS_ONLN 58
#define _SC_PAGESIZE 29
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
int usleep(useconds_t);
unsigned sleep(unsigned);
int access(const char *, int);
char *getcwd(char *, size_t);
int chdir(const char *);
int close(int);
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
off_t lseek(int, off_t, int);
int unlink(const char *);
int rmdir(const char *);
pid_t getpid(void);
long sysconf(int);
int fsync(int);
int isatty(int);
