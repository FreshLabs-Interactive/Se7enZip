# Third-party components

| Component | Version | Licence | Location |
|---|---|---|---|
| zlib | 1.3.1 | zlib licence (`third_party/zlib/LICENSE`) | `third_party/zlib/` (inflate subset, unmodified) |
| LZMA SDK (7-Zip C code) | 26.06 | Public domain (see file headers) | `third_party/lzma/` (decoder subset, unmodified) |
| UnRAR | 6.24 | UnRAR licence (`third_party/unrar/license.txt`) | `third_party/unrar/` (**modified**, see below) |
| Inter typeface | 4.x | SIL Open Font License 1.1 (`third_party/fonts/OFL.txt`) | rasterised into `src/FontData.cpp` |

## UnRAR licence notice

UnRAR source code may be used in any software to handle RAR archives without limitations free of charge, but cannot be used to develop RAR (WinRAR) compatible archiver and to re-create RAR compression algorithm, which is proprietary. Distribution of modified UnRAR source code in separate form or as a part of other software is permitted, provided that full text of this paragraph, starting from "UnRAR source code" words, is included in license, or in documentation if license is not available, and in source code comments of resulting package.

### Changes made to UnRAR 6.24

Every change is wrapped in `#ifdef SE7EN_XBOX`, so the files build exactly as before on other platforms.

| File | Change |
|---|---|
| `os.hpp` | Uses `../unrar_xbox/xbox_posix.h` instead of the Unix system headers; no `lutimes` or nanosecond times |
| `ui.hpp` | `uiMsg()` becomes an empty variadic macro, because VS2010 has no variadic templates and messages are unused in library mode |
| `blake2s.hpp` | Two `static constexpr` constants become `enum`s, for VS2010 |
| `unicode.cpp` | Names are converted as UTF-8 (same path as the macOS build) |
| `pathfn.cpp` | Xbox device paths such as `Usb0:/x.rar` count as absolute paths |
| `raros.hpp` | Don't switch to the Windows build when the Xbox compiler defines `_WIN32` |
| `rawint.hpp` | Portable byte swap instead of the `_byteswap_ulong` intrinsic |
| `archive.cpp`, `headers.cpp` | `x = {}` replaced by `x = Type()`, for VS2010 |
| `secpassword.hpp/.cpp` | Member initialiser moved into the constructor, for VS2010 |

New files (part of the port, under the same licence terms): `third_party/unrar_xbox/xbox_posix.h`, `xbox_posix.cpp` (POSIX functions on top of XAPI) and `unrar_all.cpp` (single-file build).

## Inter

The glyph tables in `src/FontData.cpp` were generated from Inter Regular, SemiBold and Bold by `tests/tools/mkfont.py`. Under the SIL OFL they remain under that licence; see `third_party/fonts/OFL.txt`.
