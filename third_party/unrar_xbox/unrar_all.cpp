// unrar_all.cpp - builds the whole UnRAR library (6.24, DLL/library mode) as one
// translation unit with the Xbox 360 settings, so it can sit in the normal app
// project without per-file options.
//
// UnRAR source code may be used in any software to handle RAR archives
// without limitations free of charge, but cannot be used to develop RAR
// (WinRAR) compatible archiver and to re-create RAR compression algorithm,
// which is proprietary. Distribution of modified UnRAR source code in
// separate form or as a part of other software is permitted, provided that
// full text of this paragraph, starting from "UnRAR source code" words, is
// included in license, or in documentation if license is not available,
// and in source code comments of resulting package.

#ifndef _UNIX
#define _UNIX            // UnRAR portable code path ...
#endif
#ifndef SE7EN_XBOX
#define SE7EN_XBOX       // ... with the XAPI POSIX shim (xbox_posix.h)
#endif
#define RARDLL           // library API (dll.hpp), no console UI
#define SILENT
#ifdef _MSC_VER
#pragma warning(disable: 4996 4244 4267 4018 4800 4146)
#endif

// global.cpp must come first: it defines INCLUDEGLOBAL before rar.hpp is first
// included, which turns the extern declarations in global.hpp into definitions.
#include "../unrar/global.cpp"
#include "../unrar/strlist.cpp"
#include "../unrar/strfn.cpp"
#include "../unrar/pathfn.cpp"
#include "../unrar/smallfn.cpp"
#include "../unrar/file.cpp"
#include "../unrar/filefn.cpp"
#include "../unrar/filcreat.cpp"
#include "../unrar/archive.cpp"
#include "../unrar/arcread.cpp"
#include "../unrar/unicode.cpp"
#include "../unrar/system.cpp"
#include "../unrar/crypt.cpp"
#include "../unrar/crc.cpp"
#include "../unrar/rawread.cpp"
#include "../unrar/encname.cpp"
#include "../unrar/resource.cpp"
#include "../unrar/match.cpp"
#include "../unrar/timefn.cpp"
#include "../unrar/rdwrfn.cpp"
#include "../unrar/consio.cpp"
#include "../unrar/options.cpp"
#include "../unrar/errhnd.cpp"
#include "../unrar/rarvm.cpp"
#include "../unrar/secpassword.cpp"
#include "../unrar/rijndael.cpp"
#include "../unrar/getbits.cpp"
#include "../unrar/sha1.cpp"
#include "../unrar/sha256.cpp"
#include "../unrar/blake2s.cpp"
#include "../unrar/hash.cpp"
#include "../unrar/extinfo.cpp"
#include "../unrar/extract.cpp"
#include "../unrar/volume.cpp"
#include "../unrar/list.cpp"
#include "../unrar/find.cpp"
#include "../unrar/unpack.cpp"
#include "../unrar/headers.cpp"
#include "../unrar/threadpool.cpp"
#include "../unrar/rs16.cpp"
#include "../unrar/cmddata.cpp"
#include "../unrar/ui.cpp"
#include "../unrar/filestr.cpp"
#include "../unrar/scantree.cpp"
#include "../unrar/dll.cpp"
#include "../unrar/qopen.cpp"
