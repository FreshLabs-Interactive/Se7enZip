// xbox_posix.h - the POSIX subset UnRAR (built with _UNIX) needs, for the
// Xbox 360. Implemented in xbox_posix.cpp on top of XAPI file functions.
// Only included by UnRAR's os.hpp when SE7EN_XBOX is defined.
//
// Part of the Se7enZip port of UnRAR. UnRAR source code may not be used to
// develop a RAR (WinRAR) compatible archiver.
#ifndef XBOX_POSIX_H
#define XBOX_POSIX_H

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <wchar.h>
#include <wctype.h>
#include <time.h>
#include <errno.h>

#if !defined(LITTLE_ENDIAN) && !defined(BIG_ENDIAN)
#define BIG_ENDIAN                   // Xenon (PowerPC) is big-endian
#endif

#ifndef ENOENT
#define ENOENT 2
#endif
#ifndef EACCES
#define EACCES 13
#endif
#ifndef EEXIST
#define EEXIST 17
#endif

// ---- types ----
typedef long long    xp_off_t;
typedef int          xp_ssize_t;
typedef unsigned int xp_mode_t;
typedef int          xp_pid_t;
#ifndef XP_IMPLEMENTATION
#define off_t   xp_off_t
#define ssize_t xp_ssize_t
#define mode_t  xp_mode_t
#define pid_t   xp_pid_t
#endif

#define S_IFMT   0170000
#define S_IFDIR  0040000
#define S_IFREG  0100000
#define S_IFCHR  0020000
#define S_IFBLK  0060000
#define S_IFIFO  0010000
#define S_ISDIR(m)  (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m)  (((m) & S_IFMT) == S_IFREG)
#define S_ISCHR(m)  0
#define S_ISBLK(m)  0
#define S_ISFIFO(m) 0
#define S_ISSOCK(m) 0
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#define S_IRGRP 0040
#define S_IWGRP 0020
#define S_IXGRP 0010
#define S_IROTH 0004
#define S_IWOTH 0002
#define S_IXOTH 0001
// S_IFLNK deliberately not defined: no symlink support (UnRAR then skips SAVE_LINKS)

#define O_RDONLY 0x0000
#define O_WRONLY 0x0001
#define O_RDWR   0x0002
#define O_CREAT  0x0100
#define O_TRUNC  0x0200
#define O_EXCL   0x0400

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

struct xp_stat
{
    xp_mode_t    st_mode;
    long long    st_size;
    time_t       st_mtime, st_atime, st_ctime;
    unsigned int st_nlink, st_uid, st_gid, st_dev, st_ino;
};

struct xp_statvfs
{
    unsigned long      f_bsize, f_frsize;
    unsigned long long f_blocks, f_bfree, f_bavail;
};

struct xp_utimbuf { time_t actime, modtime; };

#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

// users/groups (RAR Unix owner records are ignored on the Xbox)
struct passwd { const char* pw_name; unsigned int pw_uid, pw_gid; };
struct group  { const char* gr_name; unsigned int gr_gid; };
typedef unsigned int uid_t;
typedef unsigned int gid_t;

struct xp_dirent { char d_name[256]; };
struct xp_DIR;

#ifndef XP_IMPLEMENTATION
#define stat     xp_stat
#define statvfs  xp_statvfs
#define utimbuf  xp_utimbuf
#define dirent   xp_dirent
#define DIR      xp_DIR
#endif

#ifdef __cplusplus
extern "C" {
#endif

int        xp_open(const char* path, int flags, ...);
int        xp_close(int fd);
xp_ssize_t xp_read(int fd, void* buf, size_t n);
xp_ssize_t xp_write(int fd, const void* buf, size_t n);
xp_off_t   xp_lseek(int fd, xp_off_t off, int whence);
int        xp_ftruncate(int fd, xp_off_t len);
int        xp_fsync(int fd);
int        xp_fstat(int fd, struct xp_stat* st);
int        xp_stat_(const char* path, struct xp_stat* st);
int        xp_mkdir(const char* path, xp_mode_t mode);
int        xp_rmdir(const char* path);
int        xp_remove(const char* path);
int        xp_rename(const char* from, const char* to);
int        xp_access(const char* path, int mode);
int        xp_chmod(const char* path, xp_mode_t mode);
xp_mode_t  xp_umask(xp_mode_t mask);
int        xp_utime(const char* path, const struct xp_utimbuf* t);
int        xp_statvfs_(const char* path, struct xp_statvfs* s);
char*      xp_getcwd(char* buf, size_t size);
xp_DIR*    xp_opendir(const char* path);
struct xp_dirent* xp_readdir(xp_DIR* d);
int        xp_closedir(xp_DIR* d);
int        xp_isatty(int fd);
int        xp_fileno(FILE* f);
int        xp_getpid(void);
char*      xp_getenv(const char* name);
char*      xp_getpass(const char* prompt);
char*      xp_setlocale(int cat, const char* loc);
typedef void (*xp_sighandler_t)(int);
xp_sighandler_t xp_signal(int sig, xp_sighandler_t h);
int        xp_dup(int fd);
int        xp_link(const char* from, const char* to);
struct passwd* xp_getpwnam(const char* name);
struct group*  xp_getgrnam(const char* name);
int        xp_chown(const char* path, unsigned int uid, unsigned int gid);

#ifdef __cplusplus
}
#endif

#ifndef XP_IMPLEMENTATION
#define open(...)        xp_open(__VA_ARGS__)
#define close(fd)        xp_close(fd)
#define read(fd, b, n)   xp_read(fd, b, n)
#define write(fd, b, n)  xp_write(fd, b, n)
#define lseek            xp_lseek
#define ftruncate        xp_ftruncate
#define fsync            xp_fsync
#define fstat            xp_fstat
#define lstat            xp_stat_
#define mkdir            xp_mkdir
#define rmdir            xp_rmdir
#define remove           xp_remove
#define rename           xp_rename
#define access           xp_access
#define chmod            xp_chmod
#define umask            xp_umask
#define utime            xp_utime
#define getcwd           xp_getcwd
#define opendir          xp_opendir
#define readdir          xp_readdir
#define closedir         xp_closedir
#define isatty           xp_isatty
#define fileno           xp_fileno
#define getpid           xp_getpid
#define getenv           xp_getenv
#define getpass          xp_getpass
#define setlocale        xp_setlocale
#define signal           xp_signal
#define dup              xp_dup
#define link             xp_link
#define getpwnam         xp_getpwnam
#define getgrnam         xp_getgrnam
#define chown            xp_chown
#define lchown           xp_chown
#endif // XP_IMPLEMENTATION

// `stat` and `statvfs` are both a struct and a function in POSIX: the struct
// names are mapped above; calls are routed through these overloads.
#ifdef __cplusplus
inline int xp_stat(const char* p, struct xp_stat* s)          { return xp_stat_(p, s); }
inline int xp_statvfs(const char* p, struct xp_statvfs* s)    { return xp_statvfs_(p, s); }
#endif

#ifndef LC_ALL
#define LC_ALL 0
#endif
#ifndef SIGINT
#define SIGINT  2
#define SIGTERM 15
#endif
#ifndef SIG_IGN
#define SIG_IGN ((xp_sighandler_t)1)
#endif

#endif // XBOX_POSIX_H
