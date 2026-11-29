// Fmt_Zip.cpp - ZIP extraction: stored, Deflate (zlib), LZMA (method 14),
// ZIP64 and classic ZipCrypto passwords. WinZip AES entries are reported as
// unsupported. Everything is streamed, so entry size is not limited by RAM.
#include "Extract.h"
#include "zlib.h"
#include "LzmaDec.h"
#include <string.h>

extern const ISzAlloc g_SzAlloc;   // Fmt_7z.cpp

struct ZipEntry
{
    std::string name;
    u32  crc;
    u64  compSize, uncompSize, localOffset;
    u16  flags, method;
    bool isDir, isLink;
};

static inline u16 Rd16(const u8* p) { return (u16)(p[0] | (p[1] << 8)); }
static inline u32 Rd32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static inline u64 Rd64(const u8* p) { return Rd32(p) | ((u64)Rd32(p + 4) << 32); }

static bool ReadAt(InFile& f, s64 pos, void* buf, unsigned n)
{
    return InFile_Seek(f, pos) && InFile_Read(f, buf, n) == (int)n;
}

static bool ReadCentralDirectory(ExtractJob* j, InFile& f, std::vector<ZipEntry>& out)
{
    s64 size = f.fileSize;
    if (size < 22) { Job_Fail(j, "Not a ZIP file (too small)"); return false; }

    unsigned tail = (unsigned)(size < 65557 ? size : 65557);
    std::vector<u8> buf(tail);
    if (!ReadAt(f, size - tail, &buf[0], tail)) { Job_Fail(j, "Cannot read ZIP"); return false; }

    int eocd = -1;
    for (int i = (int)tail - 22; i >= 0; --i)
        if (Rd32(&buf[i]) == 0x06054B50) { eocd = i; break; }
    if (eocd < 0) { Job_Fail(j, "ZIP end record not found (damaged or not a ZIP)"); return false; }

    const u8* e = &buf[eocd];
    u64 count = Rd16(e + 10), cdSize = Rd32(e + 12), cdOffset = Rd32(e + 16);
    if (Rd16(e + 4) != 0 && Rd16(e + 4) != 0xFFFF) { Job_Fail(j, "Split/multi-disk ZIPs are not supported"); return false; }

    // ZIP64 end of central directory
    s64 eocdPos = size - tail + eocd;
    if ((count == 0xFFFF || cdSize == 0xFFFFFFFF || cdOffset == 0xFFFFFFFF) && eocdPos >= 20)
    {
        u8 loc[20], z[56];
        if (ReadAt(f, eocdPos - 20, loc, 20) && Rd32(loc) == 0x07064B50 &&
            ReadAt(f, (s64)Rd64(loc + 8), z, 56) && Rd32(z) == 0x06064B50)
        {
            count = Rd64(z + 32); cdSize = Rd64(z + 40); cdOffset = Rd64(z + 48);
        }
    }

    if (!InFile_Seek(f, (s64)cdOffset)) { Job_Fail(j, "Cannot seek to ZIP directory"); return false; }
    for (u64 n = 0; n < count; ++n)
    {
        u8 h[46];
        if (InFile_Read(f, h, 46) != 46 || Rd32(h) != 0x02014B50)
        {
            Job_Fail(j, "ZIP directory is damaged");
            return false;
        }
        ZipEntry ze;
        ze.flags = Rd16(h + 8); ze.method = Rd16(h + 10); ze.crc = Rd32(h + 16);
        ze.compSize = Rd32(h + 20); ze.uncompSize = Rd32(h + 24);
        unsigned nameLen = Rd16(h + 28), extraLen = Rd16(h + 30), commentLen = Rd16(h + 32);
        u32 extAttr = Rd32(h + 38);
        ze.localOffset = Rd32(h + 42);

        std::vector<u8> var(nameLen + extraLen + commentLen + 1);
        if (InFile_Read(f, &var[0], nameLen + extraLen + commentLen) != (int)(nameLen + extraLen + commentLen))
        {
            Job_Fail(j, "ZIP directory is truncated");
            return false;
        }
        ze.name.assign((const char*)&var[0], nameLen);

        // extra fields: ZIP64 sizes, WinZip AES
        const u8* x = &var[nameLen];
        unsigned xp = 0;
        while (xp + 4 <= extraLen)
        {
            unsigned id = Rd16(x + xp), len = Rd16(x + xp + 2);
            const u8* d = x + xp + 4;
            if (id == 0x0001)
            {
                unsigned k = 0;
                if (ze.uncompSize == 0xFFFFFFFF && k + 8 <= len) { ze.uncompSize = Rd64(d + k); k += 8; }
                if (ze.compSize == 0xFFFFFFFF && k + 8 <= len)   { ze.compSize = Rd64(d + k); k += 8; }
                if (ze.localOffset == 0xFFFFFFFF && k + 8 <= len) { ze.localOffset = Rd64(d + k); k += 8; }
            }
            xp += 4 + len;
        }
        size_t nl = ze.name.size();
        ze.isDir = nl > 0 && (ze.name[nl - 1] == '/' || ze.name[nl - 1] == '\\');
        ze.isLink = ((extAttr >> 16) & 0170000) == 0120000;
        out.push_back(ze);
    }
    return true;
}

// ---- traditional PKWARE encryption ----
struct ZipCrypto
{
    u32 k0, k1, k2;
    const z_crc_t* tab;
    void Update(u8 c)
    {
        k0 = tab[(k0 ^ c) & 0xFF] ^ (k0 >> 8);
        k1 = (k1 + (k0 & 0xFF)) * 134775813 + 1;
        k2 = tab[(k2 ^ (k1 >> 24)) & 0xFF] ^ (k2 >> 8);
    }
    void Init(const std::string& pw)
    {
        tab = get_crc_table();
        k0 = 0x12345678; k1 = 0x23456789; k2 = 0x34567890;
        for (size_t i = 0; i < pw.size(); ++i) Update((u8)pw[i]);
    }
    void Decrypt(u8* p, unsigned n)
    {
        for (unsigned i = 0; i < n; ++i)
        {
            u32 t = (k2 | 2) & 0xFFFF;
            p[i] ^= (u8)((t * (t ^ 1)) >> 8);
            Update(p[i]);
        }
    }
};

enum { kChunk = 128 * 1024 };

static bool ExtractEntry(ExtractJob* j, InFile& f, const ZipEntry& ze, const std::string& outPath,
                         u8* inBuf, u8* outBuf)
{
    u8 lh[30];
    if (!ReadAt(f, (s64)ze.localOffset, lh, 30) || Rd32(lh) != 0x04034B50)
    {
        Job_Fail(j, "Damaged entry header: %s", ze.name.c_str());
        return false;
    }
    s64 dataPos = (s64)ze.localOffset + 30 + Rd16(lh + 26) + Rd16(lh + 28);
    u64 remaining = ze.compSize;

    // encryption header
    ZipCrypto zc;
    bool encrypted = (ze.flags & 1) != 0;
    if (encrypted)
    {
        u8 check = (ze.flags & 8) ? (u8)(Rd16(lh + 10) >> 8) : (u8)(ze.crc >> 24);
        for (int attempt = 0; ; ++attempt)
        {
            if (j->password.empty() && !Job_AskPassword(j, PathName(j->archivePath).c_str()))
            {
                Job_Fail(j, "A password is required for this archive");
                return false;
            }
            u8 hdr[12];
            if (!ReadAt(f, dataPos, hdr, 12)) { Job_Fail(j, "Truncated ZIP data"); return false; }
            zc.Init(j->password);
            zc.Decrypt(hdr, 12);
            if (hdr[11] == check) break;
            j->password.clear();
            if (attempt == 2) { Job_Fail(j, "Wrong password"); return false; }
        }
        dataPos += 12;
        remaining = remaining >= 12 ? remaining - 12 : 0;
    }
    if (!InFile_Seek(f, dataPos)) { Job_Fail(j, "Cannot seek ZIP data"); return false; }

    OutFile out;
    if (!Out_Open(j, out, outPath)) return false;

    uLong crc = crc32(0L, Z_NULL, 0);
    u64 written = 0;
    bool ok = true;

    z_stream zs;
    CLzmaDec lz;
    bool lzInit = false, zInit = false;
    memset(&zs, 0, sizeof(zs));

    if (ze.method == 8)
    {
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) { Job_Fail(j, "zlib init failed"); ok = false; }
        else zInit = true;
    }
    else if (ze.method == 14)
    {
        u8 hdr[9];
        if (remaining < 9 || InFile_Read(f, hdr, 9) != 9) { Job_Fail(j, "Bad LZMA header"); ok = false; }
        else
        {
            if (encrypted) zc.Decrypt(hdr, 9);
            remaining -= 9;
            LzmaDec_Construct(&lz);
            if (LzmaDec_Allocate(&lz, hdr + 4, 5, &g_SzAlloc) != SZ_OK) { Job_Fail(j, "Not enough memory for LZMA"); ok = false; }
            else { LzmaDec_Init(&lz); lzInit = true; }
        }
    }

    bool streamEnd = false;
    while (ok && !streamEnd && (remaining > 0 || ze.method != 0))
    {
        unsigned n = (unsigned)(remaining > kChunk ? kChunk : remaining);
        if (n > 0)
        {
            if (InFile_Read(f, inBuf, n) != (int)n) { Job_Fail(j, "Archive is truncated"); ok = false; break; }
            if (encrypted) zc.Decrypt(inBuf, n);
            remaining -= n;
        }
        else if (ze.method == 0)
            break;

        if (ze.method == 0)
        {
            crc = crc32(crc, inBuf, n);
            ok = Out_Write(j, out, inBuf, n);
            written += n;
        }
        else if (ze.method == 8)
        {
            zs.next_in = inBuf; zs.avail_in = n;
            do
            {
                zs.next_out = outBuf; zs.avail_out = kChunk;
                int r = inflate(&zs, Z_NO_FLUSH);
                if (r != Z_OK && r != Z_STREAM_END && !(r == Z_BUF_ERROR && n == 0))
                {
                    Job_Fail(j, "Data error in %s (archive damaged)", PathName(ze.name).c_str());
                    ok = false; break;
                }
                unsigned produced = kChunk - zs.avail_out;
                crc = crc32(crc, outBuf, produced);
                written += produced;
                if (produced && !Out_Write(j, out, outBuf, produced)) { ok = false; break; }
                if (r == Z_STREAM_END) { streamEnd = true; break; }
                if (n == 0 && produced == 0) { Job_Fail(j, "Archive is truncated"); ok = false; break; }
            } while (zs.avail_in > 0 || zs.avail_out == 0);
        }
        else // LZMA
        {
            SizeT inPos = 0;
            for (;;)
            {
                SizeT outLen = kChunk, inLen = n - inPos;
                u64 left = ze.uncompSize - written;
                if (outLen > left) outLen = (SizeT)left;
                ELzmaStatus st;
                SRes r = LzmaDec_DecodeToBuf(&lz, outBuf, &outLen, inBuf + inPos, &inLen,
                                             outLen == left ? LZMA_FINISH_END : LZMA_FINISH_ANY, &st);
                inPos += inLen;
                if (r != SZ_OK) { Job_Fail(j, "LZMA data error in %s", PathName(ze.name).c_str()); ok = false; break; }
                crc = crc32(crc, outBuf, (uInt)outLen);
                written += outLen;
                if (outLen && !Out_Write(j, out, outBuf, (unsigned)outLen)) { ok = false; break; }
                if (written == ze.uncompSize || st == LZMA_STATUS_FINISHED_WITH_MARK) { streamEnd = true; break; }
                if (inLen == 0 && outLen == 0)
                {
                    if (n == 0) { Job_Fail(j, "Archive is truncated"); ok = false; }
                    break;
                }
            }
        }
        if (j->cancel) ok = false;
    }

    if (zInit) inflateEnd(&zs);
    if (lzInit) LzmaDec_Free(&lz, &g_SzAlloc);

    if (ok && written != ze.uncompSize)
    {
        Job_Fail(j, "Size mismatch in %s", PathName(ze.name).c_str());
        ok = false;
    }
    if (ok && (u32)crc != ze.crc)
    {
        Job_Fail(j, encrypted ? "CRC error in %s (wrong password?)" : "CRC error in %s (archive damaged)",
                 PathName(ze.name).c_str());
        ok = false;
    }
    return Out_Close(j, out, ok) && ok;
}

bool Extract_Zip(ExtractJob* j)
{
    InFile f;
    if (!InFile_Open(f, j->archivePath)) { Job_Fail(j, "Cannot open the archive"); return false; }

    std::vector<ZipEntry> entries;
    bool ok = ReadCentralDirectory(j, f, entries);

    u64 total = 0;
    int files = 0;
    for (size_t i = 0; i < entries.size(); ++i)
        if (!entries[i].isDir) { total += entries[i].uncompSize; ++files; }
    Job_SetTotals(j, total, files);
    if (ok) ok = Job_CheckSpace(j, total);

    u8* inBuf = new u8[kChunk];
    u8* outBuf = new u8[kChunk];

    for (size_t i = 0; ok && i < entries.size() && !j->cancel; ++i)
    {
        const ZipEntry& ze = entries[i];
        std::string outPath;
        if (ze.isLink) { j->skipped++; continue; }
        if (!Job_OutputPath(j, ze.name, ze.isDir, outPath)) { if (!Job_Error(j).empty()) ok = false; continue; }
        if (ze.isDir) continue;

        Job_SetCurrent(j, ze.name);
        if (ze.method != 0 && ze.method != 8 && ze.method != 14)
        {
            j->skipped++;
            Plat::Log("Skipping %s: method %u not supported", ze.name.c_str(), ze.method);
            continue;
        }
        ok = ExtractEntry(j, f, ze, outPath, inBuf, outBuf);
        if (ok) j->filesDone++;
    }

    delete[] inBuf;
    delete[] outBuf;
    InFile_Close(f);
    if (ok && files > 0 && j->filesDone == 0)
    {
        Job_Fail(j, "No files could be extracted (unsupported compression or encryption)");
        ok = false;
    }
    return ok && !j->cancel;
}
