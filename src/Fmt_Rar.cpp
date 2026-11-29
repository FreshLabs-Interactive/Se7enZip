// Fmt_Rar.cpp - RAR 1.5 - 5.0 extraction through the UnRAR library (RARLAB).
//
// UnRAR is used in "test" mode: it decodes and checks every file, and hands
// the data to our callback, which writes it with the app's own safe-path and
// FATX-name logic. UnRAR therefore never creates files itself.
//
// Licence note required by the UnRAR licence (third_party/unrar/license.txt):
//   UnRAR source code may be used in any software to handle RAR archives
//   without limitations free of charge, but cannot be used to develop RAR
//   (WinRAR) compatible archiver and to re-create RAR compression algorithm,
//   which is proprietary. Distribution of modified UnRAR source code in
//   separate form or as a part of other software is permitted, provided that
//   full text of this paragraph, starting from "UnRAR source code" words, is
//   included in license, or in documentation if license is not available,
//   and in source code comments of resulting package.

#include "Extract.h"
#include <string.h>

// dll.hpp needs UnRAR's portable type macros; this file must not include xtl.h
#ifndef _UNIX
#define _UNIX
#define SE7EN_DEFINED_UNIX
#endif
#include "dll.hpp"

struct RarCtx
{
    ExtractJob* job;
    OutFile*    out;
    bool        writeError;
    bool        askedPassword;
    int         volume;
};

static std::string WideToUtf8(const wchar_t* w)
{
    std::string s;
    for (; *w; ++w)
    {
        u32 c = (u32)*w;
        if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && w[1] >= 0xDC00 && w[1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + ((u32)*++w - 0xDC00);
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 63)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}

static int CALLBACK RarCallback(UINT msg, LPARAM user, LPARAM p1, LPARAM p2)
{
    RarCtx* ctx = (RarCtx*)user;
    ExtractJob* j = ctx->job;
    switch (msg)
    {
    case UCM_PROCESSDATA:
        if (j->cancel) return -1;
        if (ctx->out && !Out_Write(j, *ctx->out, (const void*)p1, (unsigned)p2))
        {
            ctx->writeError = !j->cancel;
            return -1;
        }
        if (!ctx->out) j->bytesDone += (u64)p2;              // skipped entry
        return 1;

    case UCM_NEEDPASSWORDW:
    {
        if (j->password.empty())
        {
            ctx->askedPassword = true;
            if (!Job_AskPassword(j, PathName(j->archivePath).c_str()))
                return -1;
        }
        wchar_t* dst = (wchar_t*)p1;
        size_t max = (size_t)p2, i = 0;
        // password is ASCII from the on-screen keyboard
        for (; i + 1 < max && i < j->password.size(); ++i) dst[i] = (wchar_t)(u8)j->password[i];
        dst[i] = 0;
        return 1;
    }

    case UCM_CHANGEVOLUMEW:
        if (p2 == RAR_VOL_ASK)
        {
            Job_Fail(j, "Next volume is missing: %s", PathName(WideToUtf8((const wchar_t*)p1)).c_str());
            return -1;
        }
        ctx->volume++;
        return 1;
    }
    return 0;
}

static const char* RarErrorText(int e)
{
    switch (e)
    {
    case ERAR_NO_MEMORY:        return "Not enough memory (archive uses a very large dictionary)";
    case ERAR_BAD_DATA:         return "CRC error - archive damaged or wrong password";
    case ERAR_BAD_ARCHIVE:      return "Not a valid RAR archive";
    case ERAR_UNKNOWN_FORMAT:   return "Unknown RAR format (made by a newer RAR version?)";
    case ERAR_EOPEN:            return "Cannot open the archive or one of its volumes";
    case ERAR_EREAD:            return "Read error (drive removed?)";
    case ERAR_MISSING_PASSWORD: return "A password is required for this archive";
    case ERAR_BAD_PASSWORD:     return "Wrong password";
    case ERAR_EREFERENCE:       return "Cannot extract a file reference (needs the referenced file)";
    default:                    return "RAR extraction failed";
    }
}

// RAR5 hard links and "file copies" point at a file extracted earlier
static bool CopyExtracted(ExtractJob* j, const std::string& from, const std::string& to)
{
    void* in = Plat::FileOpenRead(from);
    if (!in) return false;
    OutFile out;
    bool ok = Out_Open(j, out, to);
    char buf[64 * 1024];
    while (ok)
    {
        int r = Plat::FileRead(in, buf, sizeof(buf));
        if (r < 0) ok = false;
        if (r <= 0) break;
        ok = Out_Write(j, out, buf, (unsigned)r);
    }
    Plat::FileClose(in);
    return Out_Close(j, out, ok) && ok;
}

static HANDLE OpenRar(ExtractJob* j, RarCtx& ctx, unsigned mode, std::string& libPath, int* err)
{
    RAROpenArchiveDataEx od;
    memset(&od, 0, sizeof(od));
    od.ArcName = (char*)libPath.c_str();
    od.OpenMode = mode;
    od.Callback = RarCallback;
    od.UserData = (LPARAM)&ctx;
    HANDLE h = RAROpenArchiveEx(&od);
    *err = od.OpenResult;
    if (h && od.OpenResult != ERAR_SUCCESS) { RARCloseArchive(h); h = 0; }
    return h;
}

static bool RarPass(ExtractJob* j, bool* retryPassword)
{
    *retryPassword = false;
    std::string first = RarFirstVolume(j->archivePath);
    std::string libPath = Plat::LibPath(first);
    RarCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.job = j;

    // pass 1: list to get totals (headers only, fast even for solid archives)
    int err = 0;
    HANDLE h = OpenRar(j, ctx, RAR_OM_LIST, libPath, &err);
    if (!h) { Job_Fail(j, "%s", RarErrorText(err)); return false; }
    RARHeaderDataEx hd;
    u64 total = 0;
    int files = 0;
    for (;;)
    {
        memset(&hd, 0, sizeof(hd));
        int r = RARReadHeaderEx(h, &hd);
        if (r == ERAR_END_ARCHIVE) break;
        if (r != ERAR_SUCCESS) { RARCloseArchive(h); Job_Fail(j, "%s", RarErrorText(r)); return false; }
        if (!(hd.Flags & RHDF_DIRECTORY) && !(hd.Flags & RHDF_SPLITBEFORE))
        {
            total += ((u64)hd.UnpSizeHigh << 32) | hd.UnpSize;
            ++files;
        }
        if (RARProcessFile(h, RAR_SKIP, NULL, NULL) != ERAR_SUCCESS) break;
    }
    RARCloseArchive(h);
    Job_SetTotals(j, total, files);
    if (!Job_CheckSpace(j, total)) return false;

    // pass 2: decode
    ctx.volume = 0;
    h = OpenRar(j, ctx, RAR_OM_EXTRACT, libPath, &err);
    if (!h) { Job_Fail(j, "%s", RarErrorText(err)); return false; }

    bool ok = true;
    static wchar_t redir[1024];
    while (ok && !j->cancel)
    {
        memset(&hd, 0, sizeof(hd));
        redir[0] = 0;
        hd.RedirName = redir;
        hd.RedirNameSize = 1024;
        int r = RARReadHeaderEx(h, &hd);
        if (r == ERAR_END_ARCHIVE) break;
        if (r != ERAR_SUCCESS) { Job_Fail(j, "%s", RarErrorText(r)); ok = false; break; }

        std::string name = WideToUtf8(hd.FileNameW);
        bool isDir = (hd.Flags & RHDF_DIRECTORY) != 0;
        std::string outPath;
        bool link = hd.RedirType == 4 || hd.RedirType == 5;  // hard link / file copy
        bool want = (hd.RedirType == 0 || link) && Job_OutputPath(j, name, isDir, outPath);
        if (!Job_Error(j).empty()) { ok = false; break; }
        if (link && want)
        {
            std::string target, src = WideToUtf8(redir);
            bool copied = Job_OutputPath(j, src, false, target) && CopyExtracted(j, target, outPath);
            if (copied) j->filesDone++; else j->skipped++;
            want = false;
        }
        else if (hd.RedirType != 0) j->skipped++;            // symbolic links / junctions

        if (!want || isDir)
        {
            r = RARProcessFile(h, RAR_SKIP, NULL, NULL);
            if (r != ERAR_SUCCESS) { Job_Fail(j, "%s", RarErrorText(r)); ok = false; }
            continue;
        }

        Job_SetCurrent(j, name);
        OutFile out;
        if (!Out_Open(j, out, outPath)) { ok = false; break; }
        ctx.out = &out;
        ctx.writeError = false;
        r = RARProcessFileW(h, RAR_TEST, NULL, NULL);
        ctx.out = 0;
        bool fileOk = (r == ERAR_SUCCESS) && !ctx.writeError && !j->cancel;
        Out_Close(j, out, fileOk);
        if (fileOk) { j->filesDone++; continue; }

        if (r == ERAR_BAD_PASSWORD && ctx.askedPassword)
        {
            j->password.clear();
            *retryPassword = true;                           // ask again and restart
        }
        else if (!j->cancel && !ctx.writeError)
            Job_Fail(j, "%s: %s", RarErrorText(r), PathName(name).c_str());
        ok = false;
    }
    RARCloseArchive(h);
    return ok && !j->cancel;
}

bool Extract_Rar(ExtractJob* j)
{
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        bool retry = false;
        j->bytesDone = 0;
        j->filesDone = 0;
        if (RarPass(j, &retry)) return true;
        if (!retry || j->cancel) return false;
    }
    Job_Fail(j, "Wrong password");
    return false;
}

#ifdef SE7EN_DEFINED_UNIX
#undef _UNIX
#endif
