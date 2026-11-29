// Fmt_7z.cpp - 7z extraction with the public-domain LZMA SDK (Igor Pavlov).
//
// Solid blocks are decoded as a stream and split into files on the fly, so
// big archives do not need to fit in the console's 512 MB of RAM. This covers
// Copy, LZMA, LZMA2 and PPMd, optionally followed by one branch filter
// (BCJ/x86, PPC, ARM, ARMT, ARM64, IA64, SPARC, RISC-V) or Delta - i.e. what
// 7-Zip produces by default. Other chains (BCJ2) fall back to the SDK's
// in-memory decoder for blocks up to 192 MB. AES-encrypted 7z is not supported.
#include "Extract.h"
extern "C" {
#include "7z.h"
#include "7zCrc.h"
#include "7zTypes.h"
#include "Bra.h"
#include "Delta.h"
#include "LzmaDec.h"
#include "Lzma2Dec.h"
#include "Ppmd7.h"
#include "CpuArch.h"
}
#include <stdlib.h>
#include <string.h>

static void* SzAlloc(ISzAllocPtr, size_t size) { return size ? malloc(size) : 0; }
static void  SzFree(ISzAllocPtr, void* p) { free(p); }
extern const ISzAlloc g_SzAlloc = { SzAlloc, SzFree };

enum
{
    k_Copy = 0, k_Delta = 3, k_ARM64 = 0xA, k_RISCV = 0xB, k_LZMA2 = 0x21,
    k_LZMA = 0x30101, k_PPMD = 0x30401, k_BCJ = 0x3030103, k_BCJ2 = 0x303011B,
    k_PPC = 0x3030205, k_IA64 = 0x3030401, k_ARM = 0x3030501, k_ARMT = 0x3030701,
    k_SPARC = 0x3030805, k_AES = 0x6F10701
};

static const size_t kMemFallbackMax = 192u << 20;
static const size_t kChunk = 1u << 20;

// ---------------------------------------------------------------- streams

struct FileSeekIn
{
    ISeekInStream vt;      // must stay first
    void* h;
};

static SRes FS_Read(ISeekInStreamPtr pp, void* buf, size_t* size)
{
    FileSeekIn* p = (FileSeekIn*)pp;
    int r = Plat::FileRead(p->h, buf, (unsigned)*size);
    if (r < 0) { *size = 0; return SZ_ERROR_READ; }
    *size = (size_t)r;
    return SZ_OK;
}

static SRes FS_Seek(ISeekInStreamPtr pp, Int64* pos, ESzSeek origin)
{
    FileSeekIn* p = (FileSeekIn*)pp;
    if (!Plat::FileSeek(p->h, *pos, (int)origin)) return SZ_ERROR_READ;
    *pos = Plat::FileTell(p->h);
    return SZ_OK;
}

// byte reader for PPMd
struct ByteIn
{
    IByteIn  vt;           // must stay first
    InFile*  f;
    u64      left;
    bool     extra;
};

static Byte BI_Read(IByteInPtr pp)
{
    ByteIn* p = (ByteIn*)pp;
    u8 b = 0;
    if (p->left == 0 || InFile_Read(*p->f, &b, 1) != 1) { p->extra = true; return 0; }
    p->left--;
    return b;
}

// ---------------------------------------------------------------- output sink

struct Sink
{
    ExtractJob*        job;
    const CSzArEx*     db;
    std::vector<u32>   files;       // file indices of this folder, in order
    size_t             next;
    u32                cur;
    u64                left;
    bool               open, discard;
    u32                crc;
    OutFile            out;
    bool               ok;
};

static std::string FileName7z(const CSzArEx* db, u32 i)
{
    size_t len = SzArEx_GetFileNameUtf16(db, i, NULL);
    std::vector<UInt16> w(len + 1);
    SzArEx_GetFileNameUtf16(db, i, &w[0]);
    std::string s;
    for (size_t k = 0; k < len && w[k]; ++k)
    {
        u32 c = w[k];
        if (c >= 0xD800 && c < 0xDC00 && k + 1 < len && w[k + 1] >= 0xDC00 && w[k + 1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + (w[++k] - 0xDC00);
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 63)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}

static bool Sink_Finish(Sink& s)
{
    if (!s.open) return true;
    s.open = false;
    if (s.discard) return true;
    bool ok = s.ok;
    if (ok && SzBitWithVals_Check(&s.db->CRCs, s.cur) && CRC_GET_DIGEST(s.crc) != s.db->CRCs.Vals[s.cur])
    {
        Job_Fail(s.job, "CRC error in %s (archive damaged)", PathName(FileName7z(s.db, s.cur)).c_str());
        ok = false;
    }
    if (!Out_Close(s.job, s.out, ok)) ok = false;
    if (ok) s.job->filesDone++;
    s.ok = ok;
    return ok;
}

static bool Sink_OpenNext(Sink& s)
{
    while (s.next < s.files.size())
    {
        s.cur = s.files[s.next++];
        s.left = SzArEx_GetFileSize(s.db, s.cur);
        s.crc = CRC_INIT_VAL;
        std::string name = FileName7z(s.db, s.cur), path;
        s.discard = !Job_OutputPath(s.job, name, false, path);
        if (s.discard && !Job_Error(s.job).empty()) return false;
        if (!s.discard)
        {
            Job_SetCurrent(s.job, name);
            if (!Out_Open(s.job, s.out, path)) return false;
        }
        s.open = true;
        if (s.left > 0) return true;
        if (!Sink_Finish(s)) return false;          // zero-length file inside a folder
    }
    return true;
}

static bool Sink_Write(Sink& s, const u8* data, size_t n)
{
    while (n > 0 && s.ok)
    {
        if (!s.open && !Sink_OpenNext(s)) { s.ok = false; break; }
        if (!s.open) break;                          // more data than files (ignore)
        size_t k = (size_t)(s.left < n ? s.left : n);
        if (s.discard)
            s.job->bytesDone += k;
        else
        {
            s.crc = CrcUpdate(s.crc, data, k);
            if (!Out_Write(s.job, s.out, data, (unsigned)k)) s.ok = false;
        }
        data += k; n -= k; s.left -= k;
        if (s.left == 0 && !Sink_Finish(s)) s.ok = false;
    }
    if (s.job->cancel) s.ok = false;
    return s.ok;
}

// ---------------------------------------------------------------- filters

struct Filter
{
    u32 method;
    u32 pc;
    u32 x86;
    unsigned dist;
    Byte state[DELTA_STATE_SIZE];
};

// filters buf in place; returns how many leading bytes are final
static size_t Filter_Run(Filter& f, u8* buf, size_t n, bool last)
{
    if (f.method == k_Delta) { Delta_Decode(f.state, f.dist, buf, n); return n; }
    Byte* end = buf;
    switch (f.method)
    {
    case k_BCJ:   end = z7_BranchConvSt_X86_Dec(buf, n, f.pc, &f.x86); break;
    case k_PPC:   end = z7_BranchConv_PPC_Dec(buf, n, f.pc); break;
    case k_IA64:  end = z7_BranchConv_IA64_Dec(buf, n, f.pc); break;
    case k_SPARC: end = z7_BranchConv_SPARC_Dec(buf, n, f.pc); break;
    case k_ARM:   end = z7_BranchConv_ARM_Dec(buf, n, f.pc); break;
    case k_ARMT:  end = z7_BranchConv_ARMT_Dec(buf, n, f.pc); break;
    case k_ARM64: end = z7_BranchConv_ARM64_Dec(buf, n, f.pc); break;
    case k_RISCV: end = z7_BranchConv_RISCV_Dec(buf, n, f.pc); break;
    }
    size_t done = (size_t)(end - buf);
    f.pc += (u32)done;
    return last ? n : done;
}

static bool IsFilter(u32 m)
{
    return m == k_Delta || m == k_BCJ || m == k_PPC || m == k_IA64 || m == k_SPARC ||
           m == k_ARM || m == k_ARMT || m == k_ARM64 || m == k_RISCV;
}

static bool IsMain(u32 m) { return m == k_Copy || m == k_LZMA || m == k_LZMA2 || m == k_PPMD; }

// ---------------------------------------------------------------- folder decode

static bool DecodeFolderStreaming(ExtractJob* j, const CSzArEx* db, u32 fi, const CSzFolder& folder,
                                  const Byte* props, Sink& sink)
{
    const CSzAr* ar = &db->db;
    const CSzCoderInfo& main = folder.Coders[0];
    const UInt64* unpackSizes = &ar->CoderUnpackSizes[ar->FoToCoderUnpackSizes[fi]];
    u64 mainOut = unpackSizes[0];
    u32 packIndex = ar->FoStartPackStreamIndex[fi];
    u64 packPos = db->dataPos + ar->PackPositions[packIndex];
    u64 packSize = ar->PackPositions[packIndex + 1] - ar->PackPositions[packIndex];

    Filter flt;
    memset(&flt, 0, sizeof(flt));
    bool hasFilter = folder.NumCoders == 2;
    if (hasFilter)
    {
        const CSzCoderInfo& fc = folder.Coders[1];
        flt.method = fc.MethodID;
        flt.x86 = Z7_BRANCH_CONV_ST_X86_STATE_INIT_VAL;
        if (flt.method == k_Delta)
        {
            flt.dist = (fc.PropsSize == 1) ? props[fc.PropsOffset] + 1u : 1u;
            Delta_Init(flt.state);
        }
        else if (fc.PropsSize == 4)
            flt.pc = GetUi32(props + fc.PropsOffset);
    }

    InFile in;
    if (!InFile_Open(in, j->archivePath) || !InFile_Seek(in, (s64)packPos))
    {
        InFile_Close(in);
        Job_Fail(j, "Cannot read the archive");
        return false;
    }

    u8* inBuf = new u8[kChunk];
    u8* outBuf = new u8[kChunk + 64];      // + room for filter carry-over
    size_t carry = 0;                       // unfiltered bytes kept at outBuf start
    u64 produced = 0, packLeft = packSize;
    u32 folderCrc = CRC_INIT_VAL;
    bool ok = true;

    CLzmaDec lzma; CLzma2Dec lzma2; CPpmd7 ppmd; ByteIn bi;
    bool lzInit = false, lz2Init = false, ppInit = false;
    SizeT inPos = 0, inLen = 0;

    if (main.MethodID == k_LZMA)
    {
        LzmaDec_Construct(&lzma);
        ok = LzmaDec_Allocate(&lzma, props + main.PropsOffset, main.PropsSize, &g_SzAlloc) == SZ_OK;
        if (ok) { LzmaDec_Init(&lzma); lzInit = true; }
    }
    else if (main.MethodID == k_LZMA2)
    {
        Lzma2Dec_Construct(&lzma2);
        ok = main.PropsSize == 1 && Lzma2Dec_Allocate(&lzma2, props[main.PropsOffset], &g_SzAlloc) == SZ_OK;
        if (ok) { Lzma2Dec_Init(&lzma2); lz2Init = true; }
    }
    else if (main.MethodID == k_PPMD)
    {
        const Byte* pp = props + main.PropsOffset;
        unsigned order = pp[0];
        u32 mem = GetUi32(pp + 1);
        Ppmd7_Construct(&ppmd);
        ok = main.PropsSize >= 5 && order >= PPMD7_MIN_ORDER && order <= PPMD7_MAX_ORDER &&
             mem >= PPMD7_MIN_MEM_SIZE && mem <= PPMD7_MAX_MEM_SIZE;
        if (!ok) Job_Fail(j, "Unsupported PPMd settings in this 7z");
        else ok = Ppmd7_Alloc(&ppmd, mem, &g_SzAlloc) != 0;
        if (ok)
        {
            ppInit = true;
            bi.vt.Read = BI_Read; bi.f = &in; bi.left = packSize; bi.extra = false;
            Ppmd7_Init(&ppmd, order);
            ppmd.rc.dec.Stream = &bi.vt;
            ok = Ppmd7z_RangeDec_Init(&ppmd.rc.dec) != 0;
        }
    }
    if (!ok) Job_Fail(j, "Not enough memory to decode this 7z block");   // (first error wins)

    while (ok && produced < mainOut)
    {
        size_t want = kChunk;
        if (want > mainOut - produced) want = (size_t)(mainOut - produced);
        u8* dst = outBuf + carry;
        size_t got = 0;

        if (main.MethodID == k_PPMD)
        {
            for (; got < want; ++got)
            {
                int sym = Ppmd7z_DecodeSymbol(&ppmd);
                if (bi.extra || sym < 0) break;
                dst[got] = (u8)sym;
            }
            if (got < want) { Job_Fail(j, "PPMd data error (archive damaged)"); ok = false; break; }
        }
        else if (main.MethodID == k_Copy)
        {
            int r = InFile_Read(in, dst, (unsigned)want);
            if (r != (int)want) { Job_Fail(j, "Archive is truncated"); ok = false; break; }
            got = want;
        }
        else
        {
            while (got < want)
            {
                if (inPos == inLen)
                {
                    unsigned k = (unsigned)(packLeft > kChunk ? kChunk : packLeft);
                    int r = k ? InFile_Read(in, inBuf, k) : 0;
                    if (r < 0) r = 0;
                    packLeft -= r; inPos = 0; inLen = r;
                }
                SizeT outL = want - got, inL = inLen - inPos;
                ELzmaStatus st;
                SRes r;
                bool lastOut = (produced + got + outL == mainOut);
                if (main.MethodID == k_LZMA)
                    r = LzmaDec_DecodeToBuf(&lzma, dst + got, &outL, inBuf + inPos, &inL,
                                            lastOut ? LZMA_FINISH_END : LZMA_FINISH_ANY, &st);
                else
                    r = Lzma2Dec_DecodeToBuf(&lzma2, dst + got, &outL, inBuf + inPos, &inL,
                                             lastOut ? LZMA_FINISH_END : LZMA_FINISH_ANY, &st);
                inPos += inL; got += outL;
                if (r != SZ_OK) { Job_Fail(j, "LZMA data error (archive damaged)"); ok = false; break; }
                if (outL == 0 && inL == 0)
                {
                    if (st == LZMA_STATUS_FINISHED_WITH_MARK) break;
                    if (inLen == 0 || packLeft == 0) { Job_Fail(j, "Archive is truncated"); ok = false; break; }
                }
                if (j->cancel) { ok = false; break; }
            }
            if (ok && got < want) { Job_Fail(j, "7z block ended early (archive damaged)"); ok = false; }
            if (!ok) break;
        }

        produced += got;
        size_t avail = carry + got, final_ = avail;
        if (hasFilter)
            final_ = Filter_Run(flt, outBuf, avail, produced == mainOut);
        folderCrc = CrcUpdate(folderCrc, outBuf, final_);
        if (!Sink_Write(sink, outBuf, final_)) { ok = false; break; }
        carry = avail - final_;
        if (carry) memmove(outBuf, outBuf + final_, carry);
    }

    if (ok && SzBitWithVals_Check(&ar->FolderCRCs, fi) && CRC_GET_DIGEST(folderCrc) != ar->FolderCRCs.Vals[fi])
    {
        Job_Fail(j, "CRC error in 7z block (archive damaged)");
        ok = false;
    }

    if (lzInit) LzmaDec_Free(&lzma, &g_SzAlloc);
    if (lz2Init) Lzma2Dec_Free(&lzma2, &g_SzAlloc);
    if (ppInit) Ppmd7_Free(&ppmd, &g_SzAlloc);
    delete[] inBuf;
    delete[] outBuf;
    InFile_Close(in);
    return ok;
}

static const char* SResText(SRes r)
{
    switch (r)
    {
    case SZ_ERROR_UNSUPPORTED: return "uses a feature that is not supported (e.g. encrypted headers)";
    case SZ_ERROR_MEM:         return "needs more memory than is available";
    case SZ_ERROR_CRC:         return "has a CRC error (damaged)";
    case SZ_ERROR_NO_ARCHIVE:  return "is not a 7z archive";
    case SZ_ERROR_INPUT_EOF:   return "is truncated (incomplete download?)";
    default:                   return "could not be read (damaged)";
    }
}

bool Extract_7z(ExtractJob* j)
{
    static bool crcReady = false;
    if (!crcReady) { CrcGenerateTable(); crcReady = true; }

    FileSeekIn fs;
    fs.vt.Read = FS_Read; fs.vt.Seek = FS_Seek;
    fs.h = Plat::FileOpenRead(j->archivePath);
    if (!fs.h) { Job_Fail(j, "Cannot open the archive"); return false; }

    CLookToRead2 look;
    LookToRead2_CreateVTable(&look, False);
    look.buf = (Byte*)malloc(1 << 18);
    look.bufSize = 1 << 18;
    look.realStream = &fs.vt;
    LookToRead2_INIT(&look);

    CSzArEx db;
    SzArEx_Init(&db);
    SRes res = SzArEx_Open(&db, &look.vt, &g_SzAlloc, &g_SzAlloc);
    bool ok = (res == SZ_OK);
    if (!ok) Job_Fail(j, "This 7z archive %s", SResText(res));

    // totals, folders -> files, directories and empty files
    std::vector< std::vector<u32> > perFolder;
    if (ok)
    {
        perFolder.resize(db.db.NumFolders);
        u64 total = 0;
        int files = 0;
        for (u32 i = 0; i < db.NumFiles; ++i)
        {
            if (SzArEx_IsDir(&db, i)) continue;
            total += SzArEx_GetFileSize(&db, i);
            ++files;
            if (db.FileToFolder[i] != (UInt32)-1) perFolder[db.FileToFolder[i]].push_back(i);
        }
        Job_SetTotals(j, total, files);
        ok = Job_CheckSpace(j, total);

        for (u32 i = 0; ok && i < db.NumFiles; ++i)
        {
            bool isDir = SzArEx_IsDir(&db, i) != 0;
            if (!isDir && db.FileToFolder[i] != (UInt32)-1) continue;
            std::string path, name = FileName7z(&db, i);
            if (!Job_OutputPath(j, name, isDir, path)) { if (!Job_Error(j).empty()) ok = false; continue; }
            if (!isDir)                                       // empty file
            {
                OutFile o;
                ok = Out_Open(j, o, path) && Out_Close(j, o, true);
                if (ok) j->filesDone++;
            }
        }
    }

    for (u32 fi = 0; ok && fi < db.db.NumFolders && !j->cancel; ++fi)
    {
        if (perFolder[fi].empty()) continue;
        Sink sink;
        sink.job = j; sink.db = &db; sink.files = perFolder[fi]; sink.next = 0;
        sink.cur = 0; sink.left = 0; sink.open = sink.discard = false; sink.crc = 0; sink.ok = true;

        CSzFolder folder;
        CSzData sd;
        const Byte* props = db.db.CodersData + db.db.FoCodersOffsets[fi];
        sd.Data = props;
        sd.Size = db.db.FoCodersOffsets[fi + 1] - db.db.FoCodersOffsets[fi];
        if (SzGetNextFolderItem(&folder, &sd) != SZ_OK) { Job_Fail(j, "Damaged 7z header"); ok = false; break; }

        bool aes = false;
        for (u32 c = 0; c < folder.NumCoders; ++c) if (folder.Coders[c].MethodID == k_AES) aes = true;
        if (aes) { Job_Fail(j, "Password-protected (AES) 7z archives are not supported yet"); ok = false; break; }

        bool streamable =
            folder.NumPackStreams == 1 && IsMain(folder.Coders[0].MethodID) &&
            (folder.NumCoders == 1 ||
             (folder.NumCoders == 2 && IsFilter(folder.Coders[1].MethodID) && folder.NumBonds == 1 &&
              folder.Bonds[0].InIndex == 1 && folder.Bonds[0].OutIndex == 0));

        if (streamable)
            ok = DecodeFolderStreaming(j, &db, fi, folder, props, sink);
        else
        {
            // e.g. BCJ2: decode the whole block in memory
            u64 size = SzAr_GetFolderUnpackSize(&db.db, fi);
            if (size > kMemFallbackMax)
            {
                Job_Fail(j, "This 7z uses a filter (BCJ2) on a %s block - too big for memory",
                         FormatBytes(size).c_str());
                ok = false; break;
            }
            Byte* buf = (Byte*)malloc((size_t)size ? (size_t)size : 1);
            if (!buf) { Job_Fail(j, "Not enough memory"); ok = false; break; }
            Job_SetCurrent(j, FileName7z(&db, perFolder[fi][0]));
            res = SzAr_DecodeFolder(&db.db, fi, &look.vt, db.dataPos, buf, (size_t)size, &g_SzAlloc);
            if (res != SZ_OK) { Job_Fail(j, "This 7z archive %s", SResText(res)); ok = false; }
            else ok = Sink_Write(sink, buf, (size_t)size);
            free(buf);
        }
        if (sink.open)
        {
            if (sink.ok && ok) { Job_Fail(j, "7z block is shorter than its files (damaged)"); ok = false; }
            sink.ok = false;
            Sink_Finish(sink);
        }
        if (!sink.ok) ok = false;
    }

    SzArEx_Free(&db, &g_SzAlloc);
    free(look.buf);
    Plat::FileClose(fs.h);
    return ok && !j->cancel;
}
