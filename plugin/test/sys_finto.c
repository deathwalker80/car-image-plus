/* Car Image Plus - what the head unit's libc does differently from the PC, for test/plugin_host.cpp (PC only):
   spawn() of QNX (fork + execve here, the child reaped by the harness) and opendir/readdir with the dirent of QNX 6.5
   (name at offset 20, its length at 18), as the plugin reads it. */
#define _GNU_SOURCE
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>

int g_spawn_count = 0;
int spawn(const char* path, int fd_count, const int fd_map[], const void* inherit, char* const argv[], char* const envp[]) {
    (void)inherit;
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        for (int i = 0; i < fd_count && i < 3; ++i) if (fd_map[i] >= 0) dup2(fd_map[i], i);
        execve(path, argv, envp);
        _exit(127);
    }
    ++g_spawn_count;
    return pid;
}
void finto_raccogli(void) { while (waitpid(-1, 0, WNOHANG) > 0) {} }

struct dir_finto { struct dirent** v; int n, i; unsigned char ent[300]; };
void* finto_opendir(const char* p) __asm__("opendir");
void* finto_opendir(const char* p) {
    struct dir_finto* d = calloc(1, sizeof *d);
    d->n = scandir(p, &d->v, 0, alphasort);
    if (d->n < 0) { free(d); return 0; }
    return d;
}
void* finto_readdir(void* h) __asm__("readdir");
void* finto_readdir(void* h) {
    struct dir_finto* d = h;
    if (d->i >= d->n) return 0;
    const char* n = d->v[d->i++]->d_name;
    memset(d->ent, 0, sizeof d->ent);
    short l = (short)strlen(n);
    memcpy(d->ent + 18, &l, 2);
    memcpy(d->ent + 20, n, (size_t)l);
    return d->ent;
}
int finto_closedir(void* h) __asm__("closedir");
int finto_closedir(void* h) {
    struct dir_finto* d = h;
    for (int i = 0; i < d->n; ++i) free(d->v[i]);
    free(d->v);
    free(d);
    return 0;
}

/* open() with the flags of QNX (fcntl.h of QNX 6.5: O_APPEND 0x08, O_CREAT 0x100, O_TRUNC 0x200, O_EXCL 0x400), as the
   plugin passes them, turned into the Linux ones */
#include <stdarg.h>
int finto_open(const char* p, int qf, ...) __asm__("open");
int finto_open(const char* p, int qf, ...) {
    int f = qf & 3;
    if (qf & 0x08) f |= O_APPEND;
    if (qf & 0x100) f |= O_CREAT;
    if (qf & 0x200) f |= O_TRUNC;
    if (qf & 0x400) f |= O_EXCL;
    int modo = 0;
    if (qf & 0x100) { va_list a; va_start(a, qf); modo = va_arg(a, int); va_end(a); }
    return openat(AT_FDCWD, p, f, modo);
}
