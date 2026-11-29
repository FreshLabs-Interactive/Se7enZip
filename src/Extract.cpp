// Extract.cpp - job thread, progress, safe output paths, buffered I/O
#include "Extract.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>

// ------------------------------------------------------------------ utils

int StrFormat(char* buf, int size, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
#ifdef _MSC_VER
    int n = _vsnprintf_s(buf, size, _TRUNCATE, fmt, ap);
#else
    int n = vsnprintf(buf, size, fmt, ap);
#endif
    va_end(ap);
    return n;
}

std::string FormatBytes(u64 n)
{
    char b[32];
    if (n < 1024)                 StrFormat(b, sizeof(b), "%u B", (unsigned)n);
    else if (n < 1024 * 1024)     StrFormat(b, sizeof(b), "%.1f KB", n / 1024.0);
    else if (n < (u64)1 << 30)    StrFormat(b, sizeof(b), "%.1f MB", n / 1048576.0);
    else                          StrFormat(b, sizeof(b), "%.2f GB", n / 1073741824.0);
    return b;
}

bool EndsWithNoCase(const std::string& s, const char* suffix)
{
    size_t n = strlen(suffix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; ++i)
        if (tolower((unsigned char)s[s.size() - n + i]) != tolower((unsigned char)suffix[i]))
            return false;
    return true;
}

std::string PathJoin(const std::string& dir, const std::string& name)
{
    if (dir.empty()) return name;
    if (dir[dir.size() - 1] == '\\') return dir + name;
    return dir + "\\" + name;
}

std::string PathParent(const std::string& path)
{
    std::string p = path;
    while (p.size() > 1 && p[p.size() - 1] == '\\' && p[p.size() - 2] != ':') p.erase(p.size() - 1);
    size_t pos = p.find_last_of('\\');
    if (pos == std::string::npos) return p;
    if (pos > 0 && p[pos - 1] == ':') return p.substr(0, pos + 1);   // "Hdd:\"
    return p.substr(0, pos);
}

std::string PathName(const std::string& path)
{
    size_t pos = path.find_last_of("\\/");
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

std::string StripArchiveExt(const std::string& name)
{
    static const char* exts[] = { ".tar.gz", ".tgz", ".zip", ".7z", ".rar", ".tar", ".gz", 0 };
    std::string n = name;
    for (int i = 0; exts[i]; ++i)
        if (EndsWithNoCase(n, exts[i])) { n.erase(n.size() - strlen(exts[i])); break; }
    // "movie.part1" -> "movie"
    size_t p = n.size();
    while (p > 0 && isdigit((unsigned char)n[p - 1])) --p;
    if (p >= 5 && p < n.size() && EndsWithNoCase(n.substr(0, p), ".part"))
        n.erase(p - 5);
    return n.empty() ? std::string("archive") : n;
}

// ------------------------------------------------------------- arc types

ArcType DetectArchiveType(const std::string& n)
{
    if (EndsWithNoCase(n, ".zip"))                                return ARC_ZIP;
    if (EndsWithNoCase(n, ".7z"))                                 return ARC_7Z;
    if (EndsWithNoCase(n, ".rar"))                                return ARC_RAR;
    if (EndsWithNoCase(n, ".tar.gz") || EndsWithNoCase(n, ".tgz")) return ARC_TGZ;
    if (EndsWithNoCase(n, ".tar"))                                return ARC_TAR;
    if (EndsWithNoCase(n, ".gz"))                                 return ARC_GZ;
    return ARC_NONE;
}

const char* ArcTypeLabel(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return "ZIP";  case ARC_7Z:  return "7Z";  case ARC_RAR: return "RAR";
    case ARC_TAR: return "TAR";  case ARC_TGZ: return "TGZ"; case ARC_GZ:  return "GZ";
    default:      return "";
    }
}

const char* ArcTypeDescription(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return "ZIP archive";   case ARC_7Z:  return "7-Zip archive";
    case ARC_RAR: return "RAR archive";   case ARC_TAR: return "TAR archive";
    case ARC_TGZ: return "Gzipped TAR archive";  case ARC_GZ: return "Gzip file";
    default:      return "File";
    }
}

u32 ArcTypeColor(ArcType t)
{
    switch (t)
    {
    case ARC_ZIP: return 0xFF3F86F0;   case ARC_7Z:  return 0xFF2DBE6C;
    case ARC_RAR: return 0xFFA463F2;   case ARC_TAR: case ARC_TGZ: return 0xFFF07A32;
    case ARC_GZ:  return 0xFFE0A030;   default:      return 0xFFA9B4C2;
    }
}

std::string RarFirstVolume(const std::string& path)
{
    // "name.partNN.rar" with NN > 1 -> "name.part1.rar" (same digit count)
    if (!EndsWithNoCase(path, ".rar")) return path;
    size_t end = path.size() - 4, p = end;
    while (p > 0 && isdigit((unsigned char)path[p - 1])) --p;
    if (p == end || p < 5 || !EndsWithNoCase(path.substr(0, p), ".part")) return path;
    std::string digits(end - p, '0');
    digits[digits.size() - 1] = '1';
    std::string first = path.substr(0, p) + digits + ".rar";
    bool isDir = false;
    return Plat::Exists(first, &isDir) ? first : path;
}

// FATX: max 42 characters, limited character set
std::string FatxSafeName(const std::string& in, bool* changed)
{
    static const char* ok = "!#$%&'()-.@[]^_`{}~ ";
    std::string s;
    for (size_t i = 0; i < in.size(); ++i)
    {
        unsigned char ch = (unsigned char)in[i];
        if (ch >= 0x80)                         // UTF-8 sequence -> one '_'
        {
            while (i + 1 < in.size() && ((unsigned char)in[i + 1] & 0xC0) == 0x80) ++i;
            s += '_';
        }
        else if (isalnum(ch) || (ch && strchr(ok, ch)))
            s += (char)ch;
        else
            s += '_';
    }
    while (!s.empty() && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '.')) s.erase(s.size() - 1);
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    if (s.empty() || s == "." || s == "..") s = "_";

    if (s.size() > 42)
    {
        size_t dot = s.find_last_of('.');
        std::string ext = (dot != std::string::npos && s.size() - dot <= 10) ? s.substr(dot) : "";
        s = s.substr(0, 42 - ext.size() - 1) + "~" + ext;
    }
    if (changed) *changed = (s != in);
    return s;
}

// ------------------------------------------------------------- job state

void Job_SetTotals(ExtractJob* j, u64 bytes, int files) { j->bytesTotal = bytes; j->filesTotal = files; }

void Job_SetCurrent(ExtractJob* j, const std::string& name)
{
    Plat::MutexLock(j->mutex);
    j->current = name;
    Plat::MutexUnlock(j->mutex);
}

std::string Job_Current(ExtractJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->current;
    Plat::MutexUnlock(j->mutex);
    return s;
}

std::string Job_Error(ExtractJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->error;
    Plat::MutexUnlock(j->mutex);
    return s;
}

void Job_Fail(ExtractJob* j, const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
#ifdef _MSC_VER
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, ap);
#else
    vsnprintf(buf, sizeof(buf), fmt, ap);
#endif
    va_end(ap);
    Plat::MutexLock(j->mutex);
    if (j->error.empty()) j->error = buf;
    Plat::MutexUnlock(j->mutex);
    Plat::Log("Extract error: %s", buf);
}

bool Job_CheckSpace(ExtractJob* j, u64 needed)
{
    u64 freeB = 0, total = 0;
    std::string root = j->outDir.substr(0, j->outDir.find(':') + 2);   // "Hdd:\"
    if (!Plat::FreeSpace(root, &freeB, &total))
        return true;                                   // unknown -> try anyway
    if (needed + 1024 * 1024 <= freeB)
        return true;
    Job_Fail(j, "Not enough free space: needs %s, only %s free.",
             FormatBytes(needed).c_str(), FormatBytes(freeB).c_str());
    return false;
}

bool Job_AskPassword(ExtractJob* j, const char* archiveName)
{
    j->waitingForInput = true;
    std::string pw;
    char desc[256];
    StrFormat(desc, sizeof(desc), "%s is password protected. Enter the password.", archiveName);
    bool ok = Plat::PromptText("Archive password", desc, pw, true);
    j->waitingForInput = false;
    if (!ok || pw.empty()) return false;
    j->password = pw;
    return true;
}

static bool MakeDirs(ExtractJob* j, const std::string& path)
{
    if (j->madeDirs.count(path)) return true;
    // create each level below the drive root
    size_t start = path.find(":\\");
    start = (start == std::string::npos) ? 0 : start + 2;
    for (size_t i = start; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '\\')
        {
            std::string part = path.substr(0, i);
            if (part.size() > start && !j->madeDirs.count(part))
            {
                Plat::CreateDir(part);
                j->madeDirs.insert(part);
            }
        }
    bool isDir = false;
    return Plat::Exists(path, &isDir) && isDir;
}

bool Job_OutputPath(ExtractJob* j, const std::string& entryName, bool isDir, std::string& outPath)
{
    // split on / and \, refuse anything that climbs out of outDir
    std::vector<std::string> parts;
    std::string cur;
    for (size_t i = 0; i <= entryName.size(); ++i)
    {
        char ch = i < entryName.size() ? entryName[i] : '/';
        if (ch == '/' || ch == '\\')
        {
            if (cur == "..") { j->skipped++; return false; }
            if (!cur.empty() && cur != ".") parts.push_back(cur);
            cur.clear();
        }
        else cur += ch;
    }
    if (parts.empty()) return false;
    if (parts[0].size() >= 2 && parts[0][1] == ':' && isalpha((unsigned char)parts[0][0]))
    { j->skipped++; return false; }                       // absolute "C:\..." path

    std::string path = j->outDir;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        bool changed = false;
        path = PathJoin(path, FatxSafeName(parts[i], &changed));
        if (changed && i == parts.size() - 1) j->renamed++;
    }
    if (!MakeDirs(j, isDir ? path : PathParent(path)))
    {
        Job_Fail(j, "Could not create folder %s", PathParent(path).c_str());
        return false;
    }
    outPath = path;
    return true;
}

// ------------------------------------------------------------- buffered I/O

static const unsigned kOutBuf = 256 * 1024;
static const unsigned kInBuf  = 256 * 1024;

bool Out_Open(ExtractJob* j, OutFile& o, const std::string& path)
{
    o.h = Plat::FileCreate(path);
    if (!o.h) { Job_Fail(j, "Cannot create %s", PathName(path).c_str()); return false; }
    o.buf = new u8[kOutBuf];
    o.used = 0;
    o.ok = true;
    return true;
}

static bool Out_Flush(ExtractJob* j, OutFile& o)
{
    if (o.used && o.ok)
    {
        if (!Plat::FileWrite(o.h, o.buf, o.used))
        {
            o.ok = false;
            Job_Fail(j, "Write failed (disk full or drive removed?)");
        }
    }
    o.used = 0;
    return o.ok;
}

bool Out_Write(ExtractJob* j, OutFile& o, const void* data, unsigned n)
{
    const u8* p = (const u8*)data;
    if (!j->progressFromInput) j->bytesDone += n;
    while (n && o.ok)
    {
        unsigned k = kOutBuf - o.used;
        if (k > n) k = n;
        memcpy(o.buf + o.used, p, k);
        o.used += k; p += k; n -= k;
        if (o.used == kOutBuf && !Out_Flush(j, o)) return false;
    }
    if (j->cancel) return false;
    return o.ok;
}

bool Out_Close(ExtractJob* j, OutFile& o, bool keep)
{
    bool ok = keep ? Out_Flush(j, o) : false;
    if (o.h) Plat::FileClose(o.h);
    delete[] o.buf;
    o.h = 0; o.buf = 0;
    return ok;
}

bool InFile_Open(InFile& f, const std::string& path)
{
    f.h = Plat::FileOpenRead(path);
    if (!f.h) return false;
    f.buf = new u8[kInBuf];
    f.pos = f.len = 0;
    f.fileSize = Plat::FileSize(f.h);
    return true;
}

int InFile_Read(InFile& f, void* dst, unsigned n)
{
    u8* d = (u8*)dst;
    unsigned got = 0;
    while (got < n)
    {
        if (f.pos == f.len)
        {
            if (n - got >= kInBuf)                    // big read: bypass buffer
            {
                int r = Plat::FileRead(f.h, d + got, n - got);
                if (r <= 0) break;
                got += r;
                continue;
            }
            int r = Plat::FileRead(f.h, f.buf, kInBuf);
            if (r <= 0) break;
            f.pos = 0; f.len = r;
        }
        unsigned k = f.len - f.pos;
        if (k > n - got) k = n - got;
        memcpy(d + got, f.buf + f.pos, k);
        f.pos += k; got += k;
    }
    return (int)got;
}

s64 InFile_Tell(InFile& f) { return Plat::FileTell(f.h) - (s64)(f.len - f.pos); }

bool InFile_Seek(InFile& f, s64 pos)
{
    s64 bufStart = Plat::FileTell(f.h) - f.len;
    if (pos >= bufStart && pos <= bufStart + f.len)       // inside buffer
    {
        f.pos = (unsigned)(pos - bufStart);
        return true;
    }
    f.pos = f.len = 0;
    return Plat::FileSeek(f.h, pos, 0);
}

void InFile_Close(InFile& f)
{
    if (f.h) Plat::FileClose(f.h);
    delete[] f.buf;
    f.h = 0; f.buf = 0;
}

// ------------------------------------------------------------- thread

static unsigned JobThread(void* arg)
{
    ExtractJob* j = (ExtractJob*)arg;
    bool ok = false;
    switch (j->type)
    {
    case ARC_ZIP: ok = Extract_Zip(j); break;
    case ARC_TAR: ok = Extract_Tar(j, false); break;
    case ARC_TGZ: ok = Extract_Tar(j, true); break;
    case ARC_GZ:  ok = Extract_Gz(j); break;
    case ARC_7Z:  ok = Extract_7z(j); break;
    case ARC_RAR: ok = Extract_Rar(j); break;
    default: Job_Fail(j, "Unsupported archive type"); break;
    }
    if (j->cancel) ok = false;
    if (ok && j->filesDone == 0 && j->filesTotal == 0 && j->madeDirs.empty())
    {
        Job_Fail(j, "No files found " "\x82" " the archive is empty or damaged");
        ok = false;
    }
    if (!ok && !j->cancel && Job_Error(j).empty())
        Job_Fail(j, "Extraction failed");
    j->success = ok;
    j->endMs = Plat::TickMs();
    j->finished = true;
    return 0;
}

ExtractJob* Job_Start(const std::string& archive, const std::string& outDir, ArcType type)
{
    ExtractJob* j = new ExtractJob();
    j->archivePath = archive;
    j->outDir = outDir;
    j->type = type;
    j->bytesDone = j->bytesTotal = 0;
    j->filesDone = j->filesTotal = 0;
    j->cancel = j->finished = j->waitingForInput = false;
    j->progressFromInput = false;
    j->success = false;
    j->skipped = j->renamed = 0;
    j->startMs = j->endMs = Plat::TickMs();
    j->mutex = Plat::MutexCreate();
    j->thread = Plat::ThreadStart(JobThread, j);
    return j;
}

void Job_Free(ExtractJob* j)
{
    if (!j) return;
    j->cancel = true;
    if (j->thread) Plat::ThreadJoin(j->thread);
    Plat::MutexFree(j->mutex);
    delete j;
}
