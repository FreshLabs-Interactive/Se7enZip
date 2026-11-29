// Platform.h - everything the app needs from the OS.
// Platform_Xbox.cpp implements it for the Xbox 360 (XDK); tests/ has a Linux
// version so the UI and the extractors can be tested on a PC.
#pragma once
#include <string>
#include <vector>

typedef unsigned long long u64;
typedef long long          s64;
typedef unsigned int       u32;
typedef unsigned char      u8;
typedef unsigned short     u16;

// Controller (bit values match XINPUT_GAMEPAD_*)
enum
{
    BTN_UP = 0x0001, BTN_DOWN = 0x0002, BTN_LEFT = 0x0004, BTN_RIGHT = 0x0008,
    BTN_START = 0x0010, BTN_BACK = 0x0020, BTN_LTHUMB = 0x0040, BTN_RTHUMB = 0x0080,
    BTN_LB = 0x0100, BTN_RB = 0x0200, BTN_A = 0x1000, BTN_B = 0x2000,
    BTN_X = 0x4000, BTN_Y = 0x8000,
    // synthetic
    BTN_LT = 0x10000, BTN_RT = 0x20000
};

struct PadState
{
    bool     connected;
    unsigned buttons;      // BTN_* incl. LT/RT when pressed past half
    int      stickY;       // left stick Y, -32768..32767 (up = positive)
};

struct DirEntry
{
    std::string name;
    bool        isDir;
    u64         size;
    u64         mtime;     // FILETIME: 100 ns units since 1601-01-01
};

namespace Plat
{
    // ---- files (paths use '\', e.g. "Hdd:\Downloads\a.zip") ----
    void* FileOpenRead(const std::string& path);
    void* FileCreate(const std::string& path);           // create or truncate
    int   FileRead(void* f, void* buf, unsigned n);       // bytes read, -1 on error
    bool  FileWrite(void* f, const void* buf, unsigned n);
    bool  FileSeek(void* f, s64 pos, int origin);         // 0 = set, 1 = cur, 2 = end
    s64   FileTell(void* f);
    s64   FileSize(void* f);
    void  FileClose(void* f);

    bool  CreateDir(const std::string& path);             // true if created or exists
    bool  Exists(const std::string& path, bool* isDir);
    bool  ListDir(const std::string& dir, std::vector<DirEntry>& out);
    bool  FreeSpace(const std::string& root, u64* freeBytes, u64* totalBytes);
    // Path in the form the bundled UnRAR library expects ('/' separators on Xbox)
    std::string LibPath(const std::string& path);
    unsigned    LastError();                              // last file-system error code
    std::string DriveReport();                            // result of MountDrives(), shown in About

    // ---- system ----
    void     MountDrives();
    unsigned TickMs();
    void     SleepMs(unsigned ms);
    void     Log(const char* fmt, ...);
    void     FormatFileTime(u64 ft, char* out, int outSize);   // "2026-11-29  14:05"
    void     ClockText(char* out, int outSize);                // "14:05"
    bool     ReadPad(PadState* pad);
    void     ExitToLauncher();

    // Blocking on-screen keyboard (call from the worker thread).
    bool     PromptText(const char* title, const char* description,
                        std::string& result, bool password);

    // ---- threads ----
    typedef unsigned (*ThreadFn)(void*);
    void* ThreadStart(ThreadFn fn, void* arg);
    void  ThreadJoin(void* t);       // waits and frees
    void* MutexCreate();
    void  MutexLock(void* m);
    void  MutexUnlock(void* m);
    void  MutexFree(void* m);
}
