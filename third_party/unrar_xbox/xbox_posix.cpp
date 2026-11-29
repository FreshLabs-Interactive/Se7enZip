// xbox_posix.cpp - POSIX subset for UnRAR on Xbox 360, built on XAPI.
// Compiled into the unrar_xbox library only. With SE7EN_FAKE_WIN32 it builds
// against tests/fake_win32.h so the shim itself can be tested on a PC.
//
// Part of the Se7enZip port of UnRAR. UnRAR source code may not be used to
// develop a RAR (WinRAR) compatible archiver.

#ifdef SE7EN_FAKE_WIN32
#include "fake_win32.h"
#else
#include <xtl.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>

#ifndef INVALID_FILE_ATTRIBUTES          // missing from some XDK headers
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif

// Declarations only - the renaming macros are skipped for the implementation.
#define XP_IMPLEMENTATION
#include "xbox_posix.h"

// "Usb0:/dir/a.rar" or "/Usb0:/dir" -> "Usb0:\dir\a.rar"
static void NativePath(const char* in, char* out, size_t size)
{
    while (in[0] == '/' || in[0] == '\\')
    {
        const char* colon = strchr(in, ':');
        const char* slash = strpbrk(in + 1, "/\\");
        if (colon && (!slash || colon < slash)) ++in;        // strip leading '/' before "Dev:"
        else break;
    }
    size_t i = 0;
    for (; in[i] && i + 1 < size; ++i)
        out[i] = (in[i] == '/') ? '\\' : in[i];
    out[i] = 0;
    // "Hdd:" alone -> "Hdd:\"
    if (i > 0 && out[i - 1] == ':' && i + 1 < size) { out[i] = '\\'; out[i + 1] = 0; }
}

static time_t FileTimeToUnix(const FILETIME& ft)
{
    unsigned long long t = ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    if (t < 116444736000000000ULL) return 0;
    return (time_t)((t - 116444736000000000ULL) / 10000000ULL);
}

// ---------------------------------------------------------------- fd table

static const int kMaxFd = 64;
static HANDLE s_fd[kMaxFd];
static bool   s_used[kMaxFd];

static HANDLE FdHandle(int fd)
{
    if (fd < 3 || fd >= kMaxFd || !s_used[fd]) { errno = EBADF; return INVALID_HANDLE_VALUE; }
    return s_fd[fd];
}

extern "C" {

int xp_open(const char* path, int flags, ...)
{
    char p[1024];
    NativePath(path, p, sizeof(p));
    DWORD access = GENERIC_READ;
    if ((flags & 3) == O_WRONLY) access = GENERIC_WRITE;
    if ((flags & 3) == O_RDWR)   access = GENERIC_READ | GENERIC_WRITE;
    DWORD disp = OPEN_EXISTING;
    if ((flags & O_CREAT) && (flags & O_EXCL)) disp = CREATE_NEW;
    else if ((flags & O_CREAT) && (flags & O_TRUNC)) disp = CREATE_ALWAYS;
    else if (flags & O_CREAT) disp = OPEN_ALWAYS;
    else if (flags & O_TRUNC) disp = TRUNCATE_EXISTING;

    HANDLE h = CreateFileA(p, access, FILE_SHARE_READ, NULL, disp, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        DWORD e = GetLastError();
        errno = (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? ENOENT :
                (e == ERROR_FILE_EXISTS || e == ERROR_ALREADY_EXISTS) ? EEXIST : EACCES;
        return -1;
    }
    for (int fd = 3; fd < kMaxFd; ++fd)
        if (!s_used[fd]) { s_used[fd] = true; s_fd[fd] = h; return fd; }
    CloseHandle(h);
    errno = EMFILE;
    return -1;
}

int xp_close(int fd)
{
    HANDLE h = FdHandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    CloseHandle(h);
    s_used[fd] = false;
    return 0;
}

xp_ssize_t xp_read(int fd, void* buf, size_t n)
{
    HANDLE h = FdHandle(fd);
    DWORD got = 0;
    if (h == INVALID_HANDLE_VALUE || !ReadFile(h, buf, (DWORD)n, &got, NULL)) { errno = EIO; return -1; }
    return (xp_ssize_t)got;
}

xp_ssize_t xp_write(int fd, const void* buf, size_t n)
{
    HANDLE h = FdHandle(fd);
    DWORD put = 0;
    if (h == INVALID_HANDLE_VALUE || !WriteFile(h, buf, (DWORD)n, &put, NULL)) { errno = EIO; return -1; }
    return (xp_ssize_t)put;
}

xp_off_t xp_lseek(int fd, xp_off_t off, int whence)
{
    HANDLE h = FdHandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    LONG hi = (LONG)(off >> 32);
    DWORD lo = SetFilePointer(h, (LONG)(off & 0xFFFFFFFF), &hi,
                              whence == 1 ? FILE_CURRENT : whence == 2 ? FILE_END : FILE_BEGIN);
    if (lo == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) { errno = EINVAL; return -1; }
    return ((xp_off_t)hi << 32) | lo;
}

int xp_ftruncate(int fd, xp_off_t len)
{
    HANDLE h = FdHandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    LONG hi = (LONG)(len >> 32);
    SetFilePointer(h, (LONG)(len & 0xFFFFFFFF), &hi, FILE_BEGIN);
    return SetEndOfFile(h) ? 0 : -1;
}

int xp_fsync(int fd)
{
    HANDLE h = FdHandle(fd);
    return (h != INVALID_HANDLE_VALUE && FlushFileBuffers(h)) ? 0 : -1;
}

int xp_fstat(int fd, struct xp_stat* st)
{
    HANDLE h = FdHandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    memset(st, 0, sizeof(*st));
    DWORD hi = 0, lo = GetFileSize(h, &hi);
    st->st_size = ((long long)hi << 32) | lo;
    st->st_mode = S_IFREG | 0666;
    FILETIME c, a, w;
    if (GetFileTime(h, &c, &a, &w))
    {
        st->st_ctime = FileTimeToUnix(c);
        st->st_atime = FileTimeToUnix(a);
        st->st_mtime = FileTimeToUnix(w);
    }
    st->st_nlink = 1;
    return 0;
}

int xp_stat_(const char* path, struct xp_stat* st)
{
    char p[1024];
    NativePath(path, p, sizeof(p));
    memset(st, 0, sizeof(*st));
    WIN32_FIND_DATA fd;
    HANDLE h = FindFirstFileA(p, &fd);
    if (h != INVALID_HANDLE_VALUE)
    {
        FindClose(h);
        st->st_mode = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? (S_IFDIR | 0777) : (S_IFREG | 0666);
        st->st_size = ((long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        st->st_mtime = FileTimeToUnix(fd.ftLastWriteTime);
        st->st_atime = FileTimeToUnix(fd.ftLastAccessTime);
        st->st_ctime = FileTimeToUnix(fd.ftCreationTime);
        st->st_nlink = 1;
        return 0;
    }
    DWORD attr = GetFileAttributesA(p);                    // drive roots
    if (attr == INVALID_FILE_ATTRIBUTES) { errno = ENOENT; return -1; }
    st->st_mode = (attr & FILE_ATTRIBUTE_DIRECTORY) ? (S_IFDIR | 0777) : (S_IFREG | 0666);
    st->st_nlink = 1;
    return 0;
}

int xp_mkdir(const char* path, xp_mode_t)
{
    char p[1024];
    NativePath(path, p, sizeof(p));
    if (CreateDirectoryA(p, NULL)) return 0;
    errno = (GetLastError() == ERROR_ALREADY_EXISTS) ? EEXIST : ENOENT;
    return -1;
}

int xp_rmdir(const char* path)  { char p[1024]; NativePath(path, p, sizeof(p)); return RemoveDirectoryA(p) ? 0 : -1; }
int xp_remove(const char* path) { char p[1024]; NativePath(path, p, sizeof(p)); return DeleteFileA(p) ? 0 : -1; }

int xp_rename(const char* from, const char* to)
{
    char a[1024], b[1024];
    NativePath(from, a, sizeof(a));
    NativePath(to, b, sizeof(b));
    return MoveFileA(a, b) ? 0 : -1;
}

int xp_access(const char* path, int)
{
    char p[1024];
    NativePath(path, p, sizeof(p));
    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) return 0;
    errno = ENOENT;
    return -1;
}

int       xp_chmod(const char*, xp_mode_t) { return 0; }
xp_mode_t xp_umask(xp_mode_t) { return 022; }
int       xp_utime(const char*, const struct xp_utimbuf*) { return 0; }   // keep extraction time

int xp_statvfs_(const char* path, struct xp_statvfs* s)
{
    char p[1024];
    NativePath(path, p, sizeof(p));
    char* colon = strchr(p, ':');
    if (colon) colon[1] = '\\', colon[2] = 0;             // root of the device
    ULARGE_INTEGER avail, total, freeB;
    memset(s, 0, sizeof(*s));
    if (!GetDiskFreeSpaceExA(p, &avail, &total, &freeB)) return -1;
    s->f_bsize = s->f_frsize = 1;
    s->f_bavail = avail.QuadPart;
    s->f_bfree = freeB.QuadPart;
    s->f_blocks = total.QuadPart;
    return 0;
}

char* xp_getcwd(char* buf, size_t size)
{
    if (!buf || size < 2) return NULL;
    strcpy(buf, "/");                                     // paths we pass are absolute
    return buf;
}

struct xp_DIR
{
    HANDLE           h;
    WIN32_FIND_DATA  fd;
    bool             first;
    struct xp_dirent ent;
};

xp_DIR* xp_opendir(const char* path)
{
    char p[1024];
    NativePath(path, p, sizeof(p) - 2);
    size_t n = strlen(p);
    if (n && p[n - 1] != '\\') strcat(p, "\\");
    strcat(p, "*");
    xp_DIR* d = (xp_DIR*)malloc(sizeof(xp_DIR));
    d->h = FindFirstFileA(p, &d->fd);
    if (d->h == INVALID_HANDLE_VALUE) { free(d); errno = ENOENT; return NULL; }
    d->first = true;
    return d;
}

struct xp_dirent* xp_readdir(xp_DIR* d)
{
    if (!d->first && !FindNextFileA(d->h, &d->fd)) return NULL;
    d->first = false;
    strncpy(d->ent.d_name, d->fd.cFileName, sizeof(d->ent.d_name) - 1);
    d->ent.d_name[sizeof(d->ent.d_name) - 1] = 0;
    return &d->ent;
}

int xp_closedir(xp_DIR* d)
{
    if (!d) return -1;
    FindClose(d->h);
    free(d);
    return 0;
}

int   xp_isatty(int) { return 0; }
int   xp_fileno(FILE*) { return 0; }
int   xp_getpid(void) { return 0x5E7E; }            // must stay constant: UnRAR derives its in-memory password key from it
char* xp_getenv(const char*) { return NULL; }
char* xp_getpass(const char*) { static char empty[1] = { 0 }; return empty; }
char* xp_setlocale(int, const char*) { static char c[] = "C"; return c; }
xp_sighandler_t xp_signal(int, xp_sighandler_t) { return 0; }
int   xp_dup(int) { errno = EBADF; return -1; }
int   xp_link(const char*, const char*) { errno = EACCES; return -1; }    // no hard links on FATX
struct passwd* xp_getpwnam(const char*) { return NULL; }
struct group*  xp_getgrnam(const char*) { return NULL; }
int   xp_chown(const char*, unsigned int, unsigned int) { return 0; }

} // extern "C"
