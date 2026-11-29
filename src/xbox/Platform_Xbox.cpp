// Platform_Xbox.cpp - Platform.h for the Xbox 360 (XDK)
#include <xtl.h>
#include <stdio.h>
#include <stdarg.h>
#include "../Platform.h"

#ifndef INVALID_FILE_ATTRIBUTES          // missing from some XDK headers
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif

// ---- kernel exports (xboxkrnl.exe, linked via xboxkrnl.lib) ----
typedef struct _OB_STRING { USHORT Length; USHORT MaximumLength; PCHAR Buffer; } OB_STRING;
extern "C" LONG __stdcall ObCreateSymbolicLink(OB_STRING* link, OB_STRING* device);
extern "C" LONG __stdcall ObDeleteSymbolicLink(OB_STRING* link);

namespace Plat
{

// ------------------------------------------------------------------ files

void* FileOpenRead(const std::string& path)
{
    HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    return h == INVALID_HANDLE_VALUE ? 0 : h;
}

void* FileCreate(const std::string& path)
{
    HANDLE h = CreateFileA(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    return h == INVALID_HANDLE_VALUE ? 0 : h;
}

int FileRead(void* f, void* buf, unsigned n)
{
    DWORD got = 0;
    if (!ReadFile((HANDLE)f, buf, n, &got, NULL)) return -1;
    return (int)got;
}

bool FileWrite(void* f, const void* buf, unsigned n)
{
    const char* p = (const char*)buf;
    while (n > 0)
    {
        DWORD put = 0;
        if (!WriteFile((HANDLE)f, p, n, &put, NULL) || put == 0) return false;
        p += put; n -= put;
    }
    return true;
}

bool FileSeek(void* f, s64 pos, int origin)
{
    LONG hi = (LONG)(pos >> 32);
    DWORD lo = SetFilePointer((HANDLE)f, (LONG)(pos & 0xFFFFFFFF), &hi,
                              origin == 1 ? FILE_CURRENT : origin == 2 ? FILE_END : FILE_BEGIN);
    return !(lo == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR);
}

s64 FileTell(void* f)
{
    LONG hi = 0;
    DWORD lo = SetFilePointer((HANDLE)f, 0, &hi, FILE_CURRENT);
    return ((s64)hi << 32) | lo;
}

s64 FileSize(void* f)
{
    DWORD hi = 0, lo = GetFileSize((HANDLE)f, &hi);
    return ((s64)hi << 32) | lo;
}

void FileClose(void* f) { if (f) CloseHandle((HANDLE)f); }

bool CreateDir(const std::string& path)
{
    return CreateDirectoryA(path.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

static DWORD s_lastError = 0;
unsigned LastError() { return s_lastError; }

// A drive root is reachable only if the device answers. (FindFirstFile on an
// unmounted "Hdd:" can fail with ERROR_FILE_NOT_FOUND too, so that error must
// NOT be read as "mounted but empty".)
static bool RootAvailable(const std::string& root)
{
    ULARGE_INTEGER a, t, f;
    if (GetDiskFreeSpaceExA(root.c_str(), &a, &t, &f)) return true;
    WIN32_FIND_DATA fd;
    HANDLE h = FindFirstFileA((root + "*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { FindClose(h); return true; }
    s_lastError = GetLastError();
    return false;
}

bool Exists(const std::string& path, bool* isDir)
{
    if (path.size() >= 2 && path[path.size() - 1] == '\\' && path[path.size() - 2] == ':')
    {
        bool ok = RootAvailable(path);
        if (isDir) *isDir = ok;
        return ok;
    }
    DWORD a = GetFileAttributesA(path.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return false;
    if (isDir) *isDir = (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return true;
}

bool ListDir(const std::string& dir, std::vector<DirEntry>& out)
{
    std::string mask = dir;
    if (mask.empty() || mask[mask.size() - 1] != '\\') mask += "\\";
    mask += "*";
    WIN32_FIND_DATA fd;
    HANDLE h = FindFirstFileA(mask.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
    {
        s_lastError = GetLastError();
        return s_lastError == ERROR_FILE_NOT_FOUND || s_lastError == ERROR_NO_MORE_FILES;
    }
    do
    {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        DirEntry e;
        e.name = fd.cFileName;
        e.isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        e.size = ((u64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        e.mtime = ((u64)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        out.push_back(e);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return true;
}

bool FreeSpace(const std::string& root, u64* freeBytes, u64* totalBytes)
{
    ULARGE_INTEGER avail, total, freeAll;
    if (!GetDiskFreeSpaceExA(root.c_str(), &avail, &total, &freeAll)) return false;
    *freeBytes = avail.QuadPart;
    *totalBytes = total.QuadPart;
    return true;
}

std::string LibPath(const std::string& path)
{
    std::string p = path;
    for (size_t i = 0; i < p.size(); ++i) if (p[i] == '\\') p[i] = '/';
    return p;
}

// ------------------------------------------------------------------ system

static std::string s_driveReport;

static void Mount(const char* link, const char* device)
{
    std::string root = std::string(link) + "\\";
    char line[96];
    if (RootAvailable(root))                              // already mounted (e.g. by the launcher)
    {
        sprintf_s(line, sizeof(line), "%s ok", link);
    }
    else
    {
        char linkPath[64];
        sprintf_s(linkPath, sizeof(linkPath), "\\??\\%s", link);
        OB_STRING l = { (USHORT)strlen(linkPath), (USHORT)(strlen(linkPath) + 1), linkPath };
        OB_STRING d = { (USHORT)strlen(device), (USHORT)(strlen(device) + 1), (PCHAR)device };
        ObDeleteSymbolicLink(&l);
        LONG st = ObCreateSymbolicLink(&l, &d);
        bool now = RootAvailable(root);
        if (now)        sprintf_s(line, sizeof(line), "%s mounted", link);
        else if (st < 0) sprintf_s(line, sizeof(line), "%s link failed %08X", link, (unsigned)st);
        else            sprintf_s(line, sizeof(line), "%s absent (%u)", link, (unsigned)s_lastError);
    }
    if (!s_driveReport.empty()) s_driveReport += "   ";
    s_driveReport += line;
}

std::string DriveReport() { return s_driveReport; }

void MountDrives()
{
    s_driveReport.clear();
    Mount("Hdd:",  "\\Device\\Harddisk0\\Partition1");
    Mount("Usb0:", "\\Device\\Mass0");
    Mount("Usb1:", "\\Device\\Mass1");
    Mount("Usb2:", "\\Device\\Mass2");
    Mount("Dvd:",  "\\Device\\Cdrom0");
}

unsigned TickMs() { return GetTickCount(); }
void SleepMs(unsigned ms) { Sleep(ms); }

void Log(const char* fmt, ...)
{
    char buf[600];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    OutputDebugStringA("[Se7enZip] ");
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
}

void FormatFileTime(u64 t, char* out, int size)
{
    FILETIME ft, local;
    ft.dwLowDateTime = (DWORD)t;
    ft.dwHighDateTime = (DWORD)(t >> 32);
    SYSTEMTIME st;
    (void)local;                                   // FATX stores local time already
    if (!FileTimeToSystemTime(&ft, &st)) { out[0] = 0; return; }
    sprintf_s(out, size, "%04u-%02u-%02u  %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

void ClockText(char* out, int size)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    sprintf_s(out, size, "%02u:%02u", st.wHour, st.wMinute);
}

bool ReadPad(PadState* pad)
{
    pad->connected = false;
    pad->buttons = 0;
    pad->stickY = 0;
    for (DWORD i = 0; i < 4; ++i)
    {
        XINPUT_STATE s;
        ZeroMemory(&s, sizeof(s));
        if (XInputGetState(i, &s) != ERROR_SUCCESS) continue;
        pad->connected = true;
        pad->buttons |= s.Gamepad.wButtons;
        if (s.Gamepad.bLeftTrigger > 128)  pad->buttons |= BTN_LT;
        if (s.Gamepad.bRightTrigger > 128) pad->buttons |= BTN_RT;
        if (pad->stickY == 0) pad->stickY = s.Gamepad.sThumbLY;
    }
    return pad->connected;
}

void ExitToLauncher()
{
    // DashLaunch's default item (Aurora, FSD, ...) or the dashboard
    XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
}

bool PromptText(const char* title, const char* description, std::string& result, bool password)
{
    WCHAR wTitle[128], wDesc[256], wResult[256];
    int i;
    for (i = 0; title[i] && i < 127; ++i) wTitle[i] = (WCHAR)(unsigned char)title[i];
    wTitle[i] = 0;
    for (i = 0; description[i] && i < 255; ++i) wDesc[i] = (WCHAR)(unsigned char)description[i];
    wDesc[i] = 0;
    wResult[0] = 0;

    DWORD flags = VKBD_DEFAULT;
#ifdef VKBD_LATIN_PASSWORD
    if (password) flags = VKBD_LATIN_PASSWORD;
#endif
    XOVERLAPPED ov;
    ZeroMemory(&ov, sizeof(ov));
    DWORD r = XShowKeyboardUI(0, flags, L"", wTitle, wDesc, wResult, 256, &ov);
    if (r != ERROR_IO_PENDING && r != ERROR_SUCCESS) return false;
    while (!XHasOverlappedIoCompleted(&ov)) Sleep(50);
    if (XGetOverlappedResult(&ov, NULL, TRUE) != ERROR_SUCCESS) return false;   // cancelled

    result.clear();
    for (i = 0; wResult[i] && i < 255; ++i)
        result += (wResult[i] < 0x80) ? (char)wResult[i] : '?';
    return true;
}

// ------------------------------------------------------------------ threads

struct ThreadStartInfo { ThreadFn fn; void* arg; };

static DWORD WINAPI ThreadProc(LPVOID p)
{
    ThreadStartInfo info = *(ThreadStartInfo*)p;
    delete (ThreadStartInfo*)p;
    return info.fn(info.arg);
}

void* ThreadStart(ThreadFn fn, void* arg)
{
    ThreadStartInfo* info = new ThreadStartInfo;
    info->fn = fn; info->arg = arg;
    HANDLE h = CreateThread(NULL, 1024 * 1024, ThreadProc, info, CREATE_SUSPENDED, NULL);
    if (!h) { delete info; return 0; }
    XSetThreadProcessor(h, 2);              // keep the UI thread (core 0) responsive
    ResumeThread(h);
    return h;
}

void ThreadJoin(void* t)
{
    if (!t) return;
    WaitForSingleObject((HANDLE)t, INFINITE);
    CloseHandle((HANDLE)t);
}

void* MutexCreate()
{
    CRITICAL_SECTION* cs = new CRITICAL_SECTION;
    InitializeCriticalSection(cs);
    return cs;
}
void MutexLock(void* m)   { EnterCriticalSection((CRITICAL_SECTION*)m); }
void MutexUnlock(void* m) { LeaveCriticalSection((CRITICAL_SECTION*)m); }
void MutexFree(void* m)   { DeleteCriticalSection((CRITICAL_SECTION*)m); delete (CRITICAL_SECTION*)m; }

} // namespace Plat
