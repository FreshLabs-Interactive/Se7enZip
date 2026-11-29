# Se7enZip 1.0

An archive extractor that runs on RGH/JTAG Xbox 360 consoles. It's a rebuild of Se7enZip v0.6 by **Professional** (se7ensins) with a new interface and more formats.

![Browsing](screenshots/01_browse_archive.png)

## What's new compared with v0.6

| | v0.6 | 1.0 |
|---|---|---|
| Formats | ZIP (stored/deflate), TAR | ZIP (stored, Deflate, LZMA, ZIP64, ZipCrypto passwords), **7z** (LZMA, LZMA2, PPMd, BCJ/ARM/PPC/Delta filters), **RAR** 1.5–5.0 (solid, multi-part, passwords), TAR (GNU/PAX long names), TAR.GZ/TGZ, GZ |
| Size limit | 64 MB per file, held in RAM | Streamed to disk; no RAM limit (7z BCJ2 blocks up to 192 MB) |
| Interface | 5×7 pixel font, 10 fps redraw | Anti-aliased Inter font, icons, drive tabs, details panel, 60 fps |
| While extracting | Screen frozen | Progress bar, current file, speed, time left, **cancel** |
| Exit | None | **BACK** button or Start menu → back to your launcher |
| Safety | Blocks `..` paths | Also blocks absolute paths and renames anything FATX can't store |
| Free space | Not checked | Checked before extracting |

## Controls

| Button | Action |
|---|---|
| **A** | Open folder / extract archive (asks where) |
| **X** | Extract here (in the dialog: "Here") |
| **B** | Go up a folder / cancel |
| **Y** | Refresh files and drives |
| **LB / RB** | Previous / next drive |
| **D-pad, left stick** | Move (holds repeat) |
| **LT / RT**, **D-pad left/right** | Page up / page down |
| **START** | Menu (refresh drives, about, exit) |
| **BACK** | Exit to launcher (press twice to skip the question) |

Archives are extracted into a new folder named after the archive, next to it. If that folder already exists, " (2)", " (3)"… is added. Multi-part RARs can be started from any part; the first part is found automatically.

### Xbox file-name rules

FATX allows 42-character names and a limited set of characters. Names that break the rules are shortened (`Very long name~.txt`) or have the bad characters replaced with `_`. The result screen tells you how many names were changed.

## Not supported (yet)

- Password-protected **7z** (AES). ZIP and RAR passwords work.
- WinZip AES-encrypted ZIP entries, Deflate64, bzip2-in-ZIP.
- `.xz`, `.bz2`, `.tar.xz`. 
- Symbolic links inside archives (FATX has none); they're skipped and counted.
- RAR5 archives with dictionaries bigger than the free RAM (≈ 256 MB+).

See **BUILDING.md** to compile it and **THIRD_PARTY.md** for licences.

## Credits

- Original Se7enZip by Professional (se7ensins)
- UnRAR © Alexander Roshal. UnRAR source code may not be used to develop a RAR (WinRAR) compatible archiver.
- LZMA SDK by Igor Pavlov (public domain)
- zlib © Jean-loup Gailly and Mark Adler
- Inter typeface © The Inter Project Authors (SIL Open Font License 1.1)
