// Extract.h - background extraction jobs shared by all archive formats
#pragma once
#include "Platform.h"
#include <set>

enum ArcType { ARC_NONE = 0, ARC_ZIP, ARC_7Z, ARC_RAR, ARC_TAR, ARC_TGZ, ARC_GZ };

ArcType     DetectArchiveType(const std::string& fileName);
const char* ArcTypeLabel(ArcType t);         // "ZIP", "7Z", ...
const char* ArcTypeDescription(ArcType t);   // "ZIP archive", ...
u32         ArcTypeColor(ArcType t);
std::string RarFirstVolume(const std::string& path);   // ".part3.rar" -> ".part1.rar"

struct ExtractJob
{
    // input (set before start)
    std::string archivePath;
    std::string outDir;          // ends without '\'
    ArcType     type;

    // progress - written by the worker, read by the UI thread
    volatile u64  bytesDone, bytesTotal;
    volatile int  filesDone, filesTotal;
    volatile bool cancel;
    volatile bool finished;
    volatile bool waitingForInput;
    bool          progressFromInput;  // back-end updates bytesDone itself
    unsigned      startMs, endMs;

    // result
    bool        success;
    int         skipped;          // unsafe / unsupported entries skipped
    int         renamed;          // names changed to fit FATX rules
    std::string password;         // cached between entries / volumes

    // internals
    void*       mutex;
    void*       thread;
    std::string current;          // guarded by mutex
    std::string error;            // guarded by mutex
    std::set<std::string> madeDirs;
};

ExtractJob* Job_Start(const std::string& archive, const std::string& outDir, ArcType type);
void        Job_Free(ExtractJob* job);           // joins the thread
std::string Job_Current(ExtractJob* job);
std::string Job_Error(ExtractJob* job);

// ---- helpers for the format back-ends (worker thread) ----
inline bool Job_Cancelled(ExtractJob* j) { return j->cancel; }
void Job_SetTotals(ExtractJob* j, u64 bytes, int files);
void Job_SetCurrent(ExtractJob* j, const std::string& name);
void Job_Fail(ExtractJob* j, const char* fmt, ...);   // first error wins
bool Job_CheckSpace(ExtractJob* j, u64 needed);
bool Job_AskPassword(ExtractJob* j, const char* archiveName);

// Turns a path stored in an archive ("a/b/c.txt", UTF-8) into a safe output
// path under outDir. Rejects absolute paths and "..". Creates parent folders.
bool Job_OutputPath(ExtractJob* j, const std::string& entryName, bool isDir, std::string& outPath);

// Buffered output file that reports progress and checks for cancel
struct OutFile
{
    void*    h;
    u8*      buf;
    unsigned used;
    bool     ok;
    OutFile() : h(0), buf(0), used(0), ok(false) {}
};
bool Out_Open(ExtractJob* j, OutFile& o, const std::string& path);
bool Out_Write(ExtractJob* j, OutFile& o, const void* data, unsigned n);
bool Out_Close(ExtractJob* j, OutFile& o, bool keep);   // keep=false deletes partial file

// Buffered input
struct InFile
{
    void* h;
    u8*   buf;
    unsigned pos, len;
    s64   fileSize;
    InFile() : h(0), buf(0), pos(0), len(0), fileSize(0) {}
};
bool InFile_Open(InFile& f, const std::string& path);
int  InFile_Read(InFile& f, void* dst, unsigned n);     // returns bytes read
bool InFile_Seek(InFile& f, s64 pos);
s64  InFile_Tell(InFile& f);
void InFile_Close(InFile& f);

// Format back-ends (Fmt_*.cpp)
bool Extract_Zip(ExtractJob* j);
bool Extract_Tar(ExtractJob* j, bool gzip);
bool Extract_Gz(ExtractJob* j);
bool Extract_7z(ExtractJob* j);
bool Extract_Rar(ExtractJob* j);

// Utilities
std::string FatxSafeName(const std::string& name, bool* changed);
std::string FormatBytes(u64 n);
int         StrFormat(char* buf, int size, const char* fmt, ...);
std::string PathJoin(const std::string& dir, const std::string& name);
std::string PathParent(const std::string& path);   // "Hdd:\a\b" -> "Hdd:\a"
std::string PathName(const std::string& path);     // "Hdd:\a\b.zip" -> "b.zip"
std::string StripArchiveExt(const std::string& name);
bool        EndsWithNoCase(const std::string& s, const char* suffix);
