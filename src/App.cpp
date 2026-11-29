// App.cpp - navigation, drives, dialogs, menu and the extraction job lifecycle
#include "App.h"
#include <string.h>
#include <ctype.h>
#include <algorithm>

App g_app;

static const char* kMenuItems[] = { "Back to files", "Refresh drives", "About Se7enZip", "Exit to launcher" };
static const int   kMenuCount = 4;

// ------------------------------------------------------------------ helpers

static void Toast(const std::string& text, u32 color = COL_TEXT)
{
    g_app.toast = text;
    g_app.toastTime = g_app.now;
    g_app.toastColor = color;
}

static int NaturalCompare(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        if (isdigit((unsigned char)a[i]) && isdigit((unsigned char)b[j]))
        {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && a[i2] == '0') ++i2;
            while (j2 < b.size() && b[j2] == '0') ++j2;
            size_t ie = i2, je = j2;
            while (ie < a.size() && isdigit((unsigned char)a[ie])) ++ie;
            while (je < b.size() && isdigit((unsigned char)b[je])) ++je;
            if (ie - i2 != je - j2) return (ie - i2) < (je - j2) ? -1 : 1;
            int c = a.compare(i2, ie - i2, b, j2, je - j2);
            if (c) return c;
            i = ie; j = je;
            continue;
        }
        int ca = tolower((unsigned char)a[i]), cb = tolower((unsigned char)b[j]);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i; ++j;
    }
    return (int)(a.size() - i) - (int)(b.size() - j);
}

static bool ItemLess(const FileItem& a, const FileItem& b)
{
    if (a.isDir != b.isDir) return a.isDir;
    return NaturalCompare(a.name, b.name) < 0;
}

static bool AtDriveRoot()
{
    return g_app.path == g_app.drives[g_app.drive].root;
}

static void UpdateFreeSpace(int d)
{
    Drive& dr = g_app.drives[d];
    dr.freeBytes = dr.totalBytes = 0;
    if (dr.available) Plat::FreeSpace(dr.root, &dr.freeBytes, &dr.totalBytes);
}

static void LoadDir(const std::string& selectName = std::string())
{
    std::vector<DirEntry> entries;
    g_app.items.clear();
    g_app.listError = !Plat::ListDir(g_app.path, entries);
    for (size_t i = 0; i < entries.size(); ++i)
    {
        FileItem it;
        it.name = entries[i].name;
        it.fullPath = PathJoin(g_app.path, it.name);
        it.isDir = entries[i].isDir;
        it.size = entries[i].size;
        it.mtime = entries[i].mtime;
        it.arc = it.isDir ? ARC_NONE : DetectArchiveType(it.name);
        g_app.items.push_back(it);
    }
    std::sort(g_app.items.begin(), g_app.items.end(), ItemLess);

    g_app.sel = 0;
    for (size_t i = 0; !selectName.empty() && i < g_app.items.size(); ++i)
        if (g_app.items[i].name == selectName) { g_app.sel = (int)i; break; }
    g_app.scroll = 0;
    int vis = Ui_VisibleRows();
    if (g_app.sel >= vis) g_app.scroll = g_app.sel - vis / 2;
}

static void SelectDrive(int d)
{
    g_app.drive = d;
    g_app.path = g_app.drives[d].root;
    UpdateFreeSpace(d);
    LoadDir();
}

static void RefreshDrives(bool announce)
{
    for (int d = 0; d < g_app.numDrives; ++d)
    {
        bool isDir = false;
        bool now = Plat::Exists(g_app.drives[d].root, &isDir);
        if (announce && now != g_app.drives[d].available)
        {
            std::string msg = std::string(g_app.drives[d].label) + (now ? " connected" : " disconnected");
            Toast(msg, now ? COL_ACCENT : COL_WARN);
        }
        g_app.drives[d].available = now;
    }
    if (!g_app.drives[g_app.drive].available)
    {
        for (int d = 0; d < g_app.numDrives; ++d)
            if (g_app.drives[d].available) { SelectDrive(d); return; }
        g_app.items.clear();
    }
}

static void CycleDrive(int dir)
{
    for (int step = 1; step < g_app.numDrives; ++step)
    {
        int d = (g_app.drive + dir * step + g_app.numDrives * 2) % g_app.numDrives;
        if (g_app.drives[d].available) { SelectDrive(d); return; }
    }
    Toast("No other drives found " CH_DASH " plug in a USB drive and press Y", COL_TEXT_DIM);
}

const FileItem* App_Selected()
{
    if (g_app.sel < 0 || g_app.sel >= (int)g_app.items.size()) return 0;
    return &g_app.items[g_app.sel];
}

std::string App_DestinationFor(const FileItem& it)
{
    std::string stem = FatxSafeName(StripArchiveExt(it.name), 0);
    std::string dest = PathJoin(g_app.path, stem);
    bool isDir = false;
    for (int n = 2; Plat::Exists(dest, &isDir) && n < 1000; ++n)
    {
        char suffix[16];
        StrFormat(suffix, sizeof(suffix), " (%d)", n);
        std::string s = stem;
        if (s.size() + strlen(suffix) > 42) s.erase(42 - strlen(suffix));
        dest = PathJoin(g_app.path, s + suffix);
    }
    return dest;
}

static void OpenDialog(DialogKind k)
{
    g_app.dialog = k;
    g_app.dialogSel = 0;
    g_app.mode = MODE_DIALOG;
}

static void ShowMessage(const std::string& title, const std::string& text)
{
    g_app.dialogTitle = title;
    g_app.dialogText = text;
    OpenDialog(DLG_MESSAGE);
}

static void StartExtraction(const FileItem& it, const std::string& outDir)
{
    g_app.job = Job_Start(it.fullPath, outDir, it.arc);
    g_app.mode = MODE_PROGRESS;
    g_app.dialog = DLG_NONE;
}

static std::string Duration(unsigned ms)
{
    unsigned s = ms / 1000;
    char b[32];
    if (s < 60) StrFormat(b, sizeof(b), "%u s", s ? s : 1);
    else if (s < 3600) StrFormat(b, sizeof(b), "%u:%02u min", s / 60, s % 60);
    else StrFormat(b, sizeof(b), "%u:%02u h", s / 3600, (s / 60) % 60);
    return b;
}

static void FinishJob()
{
    ExtractJob* j = g_app.job;
    char b[256];
    g_app.resultOk = j->success;
    g_app.resultCancelled = j->cancel;
    g_app.resultDir = j->outDir;
    std::string text;
    if (j->success)
    {
        g_app.resultTitle = "Extraction complete";
        StrFormat(b, sizeof(b), "%d %s (%s) extracted in %s.", j->filesDone, j->filesDone == 1 ? "file" : "files",
                  FormatBytes(j->bytesDone).c_str(), Duration(j->endMs - j->startMs).c_str());
        text = b;
    }
    else if (j->cancel)
    {
        g_app.resultTitle = "Extraction cancelled";
        StrFormat(b, sizeof(b), "%d of %d files were extracted before you cancelled.", j->filesDone, j->filesTotal);
        text = b;
    }
    else
    {
        g_app.resultTitle = "Extraction failed";
        text = Job_Error(j);
        if (!text.empty() && text[text.size() - 1] != '.') text += ".";
        if (j->filesDone > 0)
        {
            StrFormat(b, sizeof(b), " %d files were extracted before the error.", j->filesDone);
            text += b;
        }
    }
    if (j->renamed > 0)
    {
        StrFormat(b, sizeof(b), "\n%d %s renamed to fit the Xbox file-name rules (42 characters, no special characters).",
                  j->renamed, j->renamed == 1 ? "name was" : "names were");
        text += b;
    }
    if (j->skipped > 0)
    {
        StrFormat(b, sizeof(b), "\n%d %s skipped (links, unsafe paths or unsupported compression).",
                  j->skipped, j->skipped == 1 ? "entry was" : "entries were");
        text += b;
    }
    g_app.resultText = text;
    Job_Free(j);
    g_app.job = 0;
    g_app.mode = MODE_RESULT;
    UpdateFreeSpace(g_app.drive);
    std::string keep = App_Selected() ? App_Selected()->name : std::string();
    int keepSel = g_app.sel, keepScroll = g_app.scroll;
    LoadDir(keep);
    if (keep.empty()) { g_app.sel = keepSel; g_app.scroll = keepScroll; }
}

static void ClampSelection()
{
    int n = (int)g_app.items.size();
    if (g_app.sel >= n) g_app.sel = n - 1;
    if (g_app.sel < 0) g_app.sel = 0;
    int vis = Ui_VisibleRows();
    if (g_app.sel < g_app.scroll) g_app.scroll = g_app.sel;
    if (g_app.sel >= g_app.scroll + vis) g_app.scroll = g_app.sel - vis + 1;
    if (g_app.scroll > n - vis) g_app.scroll = n - vis;
    if (g_app.scroll < 0) g_app.scroll = 0;
}

// ------------------------------------------------------------------ input

static int RepeatAxis(const PadState& pad)
{
    if (pad.buttons & BTN_UP)   return -1;
    if (pad.buttons & BTN_DOWN) return 1;
    if (pad.stickY > 16000)     return -1;
    if (pad.stickY < -16000)    return 1;
    if (pad.buttons & (BTN_LT | BTN_LEFT))  return -100;   // page up
    if (pad.buttons & (BTN_RT | BTN_RIGHT)) return 100;    // page down
    return 0;
}

// returns -1/+1 (or -100/+100 for pages) with key repeat, 0 if nothing
static int Navigation(const PadState& pad)
{
    int dir = RepeatAxis(pad);
    if (dir == 0) { g_app.repeatDir = 0; return 0; }
    if (dir != g_app.repeatDir)
    {
        g_app.repeatDir = dir;
        g_app.repeatAt = g_app.now + 380;
        return dir;
    }
    if ((int)(g_app.now - g_app.repeatAt) >= 0)
    {
        g_app.repeatAt = g_app.now + (dir == 1 || dir == -1 ? 70 : 160);
        return dir;
    }
    return 0;
}

static void UpdateBrowse(unsigned pressed, int nav)
{
    if (nav)
    {
        int n = (int)g_app.items.size();
        if (n > 0)
        {
            if (nav == 1 || nav == -1)
                g_app.sel = (g_app.sel + nav + n) % n;              // wraps
            else
                g_app.sel += (nav > 0 ? 1 : -1) * (Ui_VisibleRows() - 1);
            ClampSelection();
        }
    }

    const FileItem* it = App_Selected();
    if (pressed & BTN_A)
    {
        if (it && it->isDir)
        {
            g_app.path = it->fullPath;
            LoadDir();
        }
        else if (it && it->arc != ARC_NONE)
        {
            g_app.extractTarget = App_DestinationFor(*it);
            OpenDialog(DLG_EXTRACT);
        }
        else if (it)
            Toast("Not an archive " CH_DASH " Se7enZip opens ZIP, 7z, RAR, TAR and GZ files", COL_TEXT_DIM);
    }
    else if ((pressed & BTN_X) && it && it->arc != ARC_NONE)
    {
        g_app.extractTarget = App_DestinationFor(*it);
        OpenDialog(DLG_EXTRACT);
        g_app.dialogSel = 1;                                         // "Extract here" highlighted
    }
    else if (pressed & BTN_B)
    {
        if (AtDriveRoot())
            Toast(std::string("Already at the top of ") + g_app.drives[g_app.drive].label, COL_TEXT_DIM);
        else
        {
            std::string child = PathName(g_app.path);
            g_app.path = PathParent(g_app.path);
            LoadDir(child);
        }
    }
    else if (pressed & BTN_Y)
    {
        RefreshDrives(true);
        UpdateFreeSpace(g_app.drive);
        std::string keep = it ? it->name : std::string();
        LoadDir(keep);
        Toast("Refreshed", COL_TEXT_DIM);
    }
    else if (pressed & BTN_LB) CycleDrive(-1);
    else if (pressed & BTN_RB) CycleDrive(1);
    else if (pressed & BTN_START) { g_app.mode = MODE_MENU; g_app.menuSel = 0; }
    else if (pressed & BTN_BACK) OpenDialog(DLG_EXIT);
}

static void UpdateDialog(unsigned pressed, int nav)
{
    switch (g_app.dialog)
    {
    case DLG_EXTRACT:
    {
        const FileItem* it = App_Selected();
        if (nav == 1 || nav == -1 || nav == 100 || nav == -100) g_app.dialogSel ^= 1;
        bool confirm = (pressed & BTN_A) != 0;
        if (it && (pressed & BTN_X)) { g_app.dialogSel = 1; confirm = true; }
        if (it && confirm)
            StartExtraction(*it, g_app.dialogSel == 1 ? g_app.path : g_app.extractTarget);
        else if (pressed & (BTN_B | BTN_BACK))
            g_app.mode = MODE_BROWSE;
        break;
    }
    case DLG_EXIT:
        if (pressed & (BTN_A | BTN_BACK)) g_app.exitRequested = true;
        else if (pressed & BTN_B) g_app.mode = MODE_BROWSE;
        break;
    case DLG_CANCEL:
        if (g_app.job && g_app.job->finished) { g_app.dialog = DLG_NONE; g_app.mode = MODE_PROGRESS; break; }
        if (pressed & BTN_A) { if (g_app.job) g_app.job->cancel = true; g_app.mode = MODE_PROGRESS; g_app.dialog = DLG_NONE; }
        else if (pressed & BTN_B) { g_app.mode = MODE_PROGRESS; g_app.dialog = DLG_NONE; }
        break;
    case DLG_MESSAGE:
        if (pressed & (BTN_A | BTN_B)) g_app.mode = MODE_BROWSE;
        break;
    default:
        g_app.mode = MODE_BROWSE;
    }
}

static void UpdateMenu(unsigned pressed, int nav)
{
    if (nav == 1 || nav == -1) g_app.menuSel = (g_app.menuSel + nav + kMenuCount) % kMenuCount;
    if (pressed & (BTN_B | BTN_START)) { g_app.mode = MODE_BROWSE; return; }
    if (!(pressed & BTN_A)) return;
    switch (g_app.menuSel)
    {
    case 0: g_app.mode = MODE_BROWSE; break;
    case 1:
        Plat::MountDrives();
        RefreshDrives(true);
        UpdateFreeSpace(g_app.drive);
        LoadDir(App_Selected() ? App_Selected()->name : std::string());
        g_app.mode = MODE_BROWSE;
        Toast("Drives refreshed", COL_TEXT_DIM);
        break;
    case 2: g_app.mode = MODE_ABOUT; break;
    case 3: g_app.mode = MODE_BROWSE; OpenDialog(DLG_EXIT); break;
    }
}

// ------------------------------------------------------------------ public

const char* App_MenuItem(int i) { return (i >= 0 && i < kMenuCount) ? kMenuItems[i] : ""; }
int         App_MenuCount() { return kMenuCount; }

void App_Init()
{
    static const char* roots[]  = { "Hdd:\\", "Usb0:\\", "Usb1:\\", "Usb2:\\", "Game:\\", "Dvd:\\" };
    static const char* labels[] = { "Hard Drive", "USB 1", "USB 2", "USB 3", "App Folder", "Disc" };
    g_app.numDrives = 6;
    for (int d = 0; d < 6; ++d)
    {
        g_app.drives[d].root = roots[d];
        g_app.drives[d].label = labels[d];
        g_app.drives[d].available = false;
        g_app.drives[d].freeBytes = g_app.drives[d].totalBytes = 0;
    }
    g_app.mode = MODE_BROWSE;
    g_app.dialog = DLG_NONE;
    g_app.job = 0;
    g_app.sel = g_app.scroll = 0;
    g_app.menuSel = 0;
    g_app.prevButtons = 0xFFFFFFFF;           // ignore buttons held at launch
    g_app.repeatDir = 0;
    g_app.now = Plat::TickMs();
    g_app.toastTime = 0;
    g_app.exitRequested = false;
    g_app.drive = 0;

    Plat::MountDrives();
    RefreshDrives(false);
    g_app.lastDriveCheck = g_app.now;
    for (int d = 0; d < g_app.numDrives; ++d)
        if (g_app.drives[d].available) { SelectDrive(d); return; }
    g_app.path = g_app.drives[0].root;
}

void App_Update(const PadState& pad, unsigned nowMs)
{
    g_app.now = nowMs;
    unsigned buttons = pad.connected ? pad.buttons : 0;
    unsigned pressed = buttons & ~g_app.prevButtons;
    g_app.prevButtons = buttons;
    int nav = Navigation(pad);

    // job finished?
    if (g_app.job && g_app.job->finished && g_app.mode == MODE_PROGRESS)
        FinishJob();

    // background drive hot-plug check while browsing
    if (g_app.mode == MODE_BROWSE && nowMs - g_app.lastDriveCheck > 4000)
    {
        g_app.lastDriveCheck = nowMs;
        RefreshDrives(true);
    }

    switch (g_app.mode)
    {
    case MODE_BROWSE:  UpdateBrowse(pressed, nav); break;
    case MODE_DIALOG:  UpdateDialog(pressed, nav); break;
    case MODE_MENU:    UpdateMenu(pressed, nav); break;
    case MODE_ABOUT:   if (pressed & (BTN_A | BTN_B | BTN_START)) g_app.mode = MODE_BROWSE; break;
    case MODE_PROGRESS:
        if (g_app.job && !g_app.job->waitingForInput && (pressed & (BTN_B | BTN_BACK)) && !g_app.job->cancel)
            OpenDialog(DLG_CANCEL);
        break;
    case MODE_RESULT:
        if ((pressed & BTN_A) && !g_app.resultDir.empty())
        {
            bool isDir = false;
            if (Plat::Exists(g_app.resultDir, &isDir) && isDir && g_app.resultDir != g_app.path)
            {
                g_app.path = g_app.resultDir;
                LoadDir();
            }
            g_app.mode = MODE_BROWSE;
        }
        else if (pressed & BTN_B)
            g_app.mode = MODE_BROWSE;
        break;
    }
}

void App_Draw(Canvas& c) { Ui_Draw(c, g_app); }

bool App_ExitRequested() { return g_app.exitRequested; }

void App_Shutdown()
{
    if (g_app.job) { Job_Free(g_app.job); g_app.job = 0; }
}
