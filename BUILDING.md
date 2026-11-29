# Building Se7enZip 1.0

Everything builds as **one Xbox 360 project**: the app, zlib, the LZMA SDK and UnRAR. UnRAR is pulled in through a single "unity" file, so no per-file settings are needed.

## 1. What you need

| Item | Notes |
|---|---|
| Windows PC | Windows 7, 10 or 11 |
| Visual Studio 2010 Professional or higher, with SP1 | Express can't load the Xbox 360 platform |
| Xbox 360 XDK | 2.0.21256 (Sep 2013) or another late 2.0 XDK, installed after VS2010 |
| RGH/JTAG console | DashLaunch plus a launcher (Aurora, FSD or XeXMenu), and FTP or USB to copy files |

## 2. Build and run

1. Pick **Release | Xbox 360**. Debug works but decompresses several times slower.
2. Press **F7**. The output is `Release\Se7enZip.xex`.
3. Rename it to `default.xex` and copy it to e.g. `Hdd:\Apps\Se7enZip\` by FTP (Aurora/FSD: `xboxftp`/`xboxftp`, passive, 1 connection) or USB.
4. Launch it from Aurora, FSD or XeXMenu.


