// Ui.cpp - all screens, drawn into the 1280x720 software framebuffer
#include "App.h"
#include <string.h>
#include <stdlib.h>

static const int M = 40;                         // outer margin
static const int LIST_X = 40, LIST_Y = 140, LIST_W = 780, LIST_H = 470;
static const int ROWS_Y = 196, ROW_H = 44;
static const int DET_X = 840, DET_Y = 140, DET_W = 400, DET_H = 470;
static const int HINT_CY = 668;

int Ui_VisibleRows() { return (LIST_Y + LIST_H - 8 - ROWS_Y) / ROW_H; }

static u32* s_bg = 0;                            // cached background

static void DrawBackground(Canvas& c)
{
    if (!s_bg)
    {
        s_bg = (u32*)malloc(SCREEN_W * SCREEN_H * 4);
        Canvas b;
        Gfx_Init(b, s_bg, SCREEN_W, SCREEN_H);
        Gfx_GradientV(b, 0, 0, SCREEN_W, SCREEN_H, COL_BG2, COL_BG);
        // soft accent glow behind the header
        for (int r = 0; r < 12; ++r)
            Gfx_Circle(b, 200.0f, -380.0f, 640.0f - r * 30, 0x023DDC84);
        Gfx_Fill(b, 0, 0, SCREEN_W, 3, COL_ACCENT);
    }
    memcpy(c.px, s_bg, SCREEN_W * SCREEN_H * 4);
}

static void DrawLogo(Canvas& c, int x, int y, int s)
{
    Gfx_RoundRect(c, x, y, s, s, s / 4, COL_ACCENT);
    // a bold "7"
    float k = s / 44.0f;
    Gfx_Fill(c, x + (int)(12 * k), y + (int)(11 * k), (int)(21 * k), (int)(6 * k), 0xFF0D1015);
    Gfx_Triangle(c, x + 27 * k, y + 17 * k, x + 33 * k, y + 17 * k, x + 21 * k, y + 35 * k, 0xFF0D1015);
    Gfx_Triangle(c, x + 21 * k, y + 35 * k, x + 15 * k, y + 35 * k, x + 27 * k, y + 17 * k, 0xFF0D1015);
}

static void DrawHeader(Canvas& c, App& a)
{
    DrawLogo(c, M, 22, 44);
    int x = Gfx_Text(c, g_font_title, M + 58, 24, APP_NAME, COL_TEXT);
    Gfx_Text(c, g_font_small, x + 14, 36, "Archive extractor for Xbox 360", COL_TEXT_DIM);
    char clock[16];
    Plat::ClockText(clock, sizeof(clock));
    Gfx_TextRight(c, g_font_body_b, SCREEN_W - M, 32, clock, COL_TEXT_DIM);

    // drive tabs
    int cy = 106;
    int tx = Gfx_PillGlyph(c, M, cy, "LB") + 12;
    for (int d = 0; d < a.numDrives; ++d)
    {
        const Drive& dr = a.drives[d];
        int tw = Gfx_TextWidth(g_font_small_b, dr.label) + 30;
        bool active = (d == a.drive);
        u32 col = active ? COL_ACCENT : (dr.available ? COL_TEXT_DIM : COL_TEXT_FAINT);
        if (active)
        {
            Gfx_RoundRect(c, tx, cy - 17, tw, 34, 17, 0xFF1C3A2A);
            Gfx_RoundRectOutline(c, tx, cy - 17, tw, 34, 17, 1, 0xFF2C6B47);
        }
        Gfx_Text(c, g_font_small_b, tx + 15, cy - g_font_small_b.lineHeight / 2, dr.label, col);
        if (!dr.available)
            Gfx_Fill(c, tx + 15, cy, tw - 30, 1, 0x605E6977);
        tx += tw + 6;
    }
    Gfx_PillGlyph(c, tx + 6, cy, "RB");
}

static void FileTypeText(const FileItem& it, char* out, int n)
{
    if (it.isDir) { StrFormat(out, n, "Folder"); return; }
    std::string sz = FormatBytes(it.size);
    if (it.arc != ARC_NONE) StrFormat(out, n, "%s " CH_DOT " %s", ArcTypeLabel(it.arc), sz.c_str());
    else StrFormat(out, n, "%s", sz.c_str());
}

static void DrawItemIcon(Canvas& c, const FileItem& it, int x, int y, int s)
{
    if (it.isDir) Gfx_IconFolder(c, x, y, s);
    else if (it.arc != ARC_NONE) Gfx_IconArchive(c, x, y, s, ArcTypeColor(it.arc), ArcTypeLabel(it.arc));
    else Gfx_IconFile(c, x, y, s);
}

static void DrawList(Canvas& c, App& a)
{
    Gfx_RoundRect(c, LIST_X, LIST_Y, LIST_W, LIST_H, 16, COL_PANEL);

    // path header
    Gfx_IconFolder(c, LIST_X + 18, LIST_Y + 12, 30);
    char count[48];
    StrFormat(count, sizeof(count), a.items.size() == 1 ? "1 item" : "%d items", (int)a.items.size());
    int cw = Gfx_TextWidth(g_font_small, count);
    Gfx_TextFit(c, g_font_body_b, LIST_X + 60, LIST_Y + 14, LIST_W - 100 - cw, a.path.c_str(), COL_TEXT, true);
    Gfx_TextRight(c, g_font_small, LIST_X + LIST_W - 22, LIST_Y + 18, count, COL_TEXT_DIM);
    Gfx_Fill(c, LIST_X + 16, LIST_Y + 50, LIST_W - 32, 1, COL_LINE);

    int vis = Ui_VisibleRows();
    int rowsBottom = ROWS_Y + vis * ROW_H;

    if (!a.drives[a.drive].available)
    {
        Gfx_IconDrive(c, LIST_X + LIST_W / 2 - 40, ROWS_Y + 90, 80, COL_TEXT_FAINT);
        std::string t = std::string(a.drives[a.drive].label) + " is not connected";
        Gfx_TextCenter(c, g_font_head, LIST_X + LIST_W / 2, ROWS_Y + 190, t.c_str(), COL_TEXT);
        Gfx_TextCenter(c, g_font_body, LIST_X + LIST_W / 2, ROWS_Y + 232,
                       "Plug it in and press Y, or use LB / RB to pick another drive.", COL_TEXT_DIM);
        return;
    }
    if (a.items.empty())
    {
        Gfx_IconFolder(c, LIST_X + LIST_W / 2 - 40, ROWS_Y + 80, 80);
        Gfx_TextCenter(c, g_font_head, LIST_X + LIST_W / 2, ROWS_Y + 186,
                       a.listError ? "This folder can't be opened" : "This folder is empty", COL_TEXT);
        char hint[96];
        if (a.listError) StrFormat(hint, sizeof(hint), "Error %u " CH_DOT " press Y to retry, B to go back.", Plat::LastError());
        else StrFormat(hint, sizeof(hint), "Press B to go back.");
        Gfx_TextCenter(c, g_font_body, LIST_X + LIST_W / 2, ROWS_Y + 228, hint, COL_TEXT_DIM);
        return;
    }

    Gfx_SetClip(c, LIST_X, ROWS_Y - 4, LIST_W, rowsBottom - ROWS_Y + 8);
    for (int r = 0; r < vis && a.scroll + r < (int)a.items.size(); ++r)
    {
        int idx = a.scroll + r;
        const FileItem& it = a.items[idx];
        int y = ROWS_Y + r * ROW_H;
        bool selected = (idx == a.sel);
        if (selected)
        {
            Gfx_RoundRect(c, LIST_X + 10, y, LIST_W - 34, ROW_H - 2, 10, COL_SELECT);
            Gfx_RoundRect(c, LIST_X + 10, y + 8, 4, ROW_H - 18, 2, COL_ACCENT);
        }
        else if (r & 1)
            Gfx_RoundRect(c, LIST_X + 10, y, LIST_W - 34, ROW_H - 2, 10, COL_ROW_ALT);

        DrawItemIcon(c, it, LIST_X + 26, y + 6, 30);
        char type[64];
        FileTypeText(it, type, sizeof(type));
        int tw = Gfx_TextWidth(g_font_small, type);
        int right = LIST_X + LIST_W - 40;
        Gfx_TextFit(c, selected ? g_font_body_b : g_font_body, LIST_X + 68, y + 8,
                    right - tw - 24 - (LIST_X + 68), it.name.c_str(), COL_TEXT);
        Gfx_TextRight(c, g_font_small, right, y + 11, type,
                      it.arc != ARC_NONE ? (ArcTypeColor(it.arc) | 0xFF000000) : COL_TEXT_DIM);
    }
    Gfx_ResetClip(c);

    // scrollbar
    int n = (int)a.items.size();
    if (n > vis)
    {
        int trackY = ROWS_Y, trackH = rowsBottom - ROWS_Y;
        int thumbH = trackH * vis / n;
        if (thumbH < 30) thumbH = 30;
        int thumbY = trackY + (trackH - thumbH) * a.scroll / (n - vis);
        Gfx_RoundRect(c, LIST_X + LIST_W - 16, trackY, 5, trackH, 2, 0xFF222831);
        Gfx_RoundRect(c, LIST_X + LIST_W - 16, thumbY, 5, thumbH, 2, 0xFF4A5462);
    }
}

static void DrawStorage(Canvas& c, App& a, int x, int y, int w)
{
    const Drive& dr = a.drives[a.drive];
    Gfx_Text(c, g_font_small_b, x, y, dr.label, COL_TEXT_DIM);
    if (dr.totalBytes == 0) return;
    std::string t = FormatBytes(dr.freeBytes) + " free of " + FormatBytes(dr.totalBytes);
    Gfx_TextRight(c, g_font_small, x + w, y, t.c_str(), COL_TEXT_DIM);
    double used = 1.0 - (double)dr.freeBytes / (double)dr.totalBytes;
    Gfx_ProgressBar(c, x, y + 28, w, 8, used, 0xFF262D38, used > 0.9 ? COL_WARN : 0xFF5C6B7D);
}

static void DrawDetails(Canvas& c, App& a)
{
    Gfx_RoundRect(c, DET_X, DET_Y, DET_W, DET_H, 16, COL_PANEL);
    int x = DET_X + 24, w = DET_W - 48;
    DrawStorage(c, a, x, DET_Y + DET_H - 62, w);

    const FileItem* it = App_Selected();
    if (!it || !a.drives[a.drive].available)
    {
        Gfx_Text(c, g_font_body, x, DET_Y + 28, "Nothing selected", COL_TEXT_FAINT);
        return;
    }
    DrawItemIcon(c, *it, x - 6, DET_Y + 20, 60);
    u32 typeCol = it->arc != ARC_NONE ? (ArcTypeColor(it->arc) | 0xFF000000) : COL_TEXT_DIM;
    Gfx_Text(c, g_font_body_b, x + 66, DET_Y + 26, it->isDir ? "Folder" : ArcTypeDescription(it->arc), typeCol);
    if (!it->isDir)
        Gfx_Text(c, g_font_small, x + 66, DET_Y + 56, FormatBytes(it->size).c_str(), COL_TEXT_DIM);

    int y = DET_Y + 100;
    int lines = Gfx_TextWrap(c, g_font_head, x, y, w, 2, it->name.c_str(), COL_TEXT);
    y += lines * (g_font_head.lineHeight + 2) + 14;
    if (it->mtime)
    {
        char date[40];
        Plat::FormatFileTime(it->mtime, date, sizeof(date));
        Gfx_Text(c, g_font_small, x, y + 3, "Modified", COL_TEXT_FAINT);
        Gfx_Text(c, g_font_body, x + 92, y, date, COL_TEXT_DIM);
    }

    // action box
    int boxY = DET_Y + DET_H - 196;
    Gfx_RoundRect(c, x - 8, boxY, w + 16, 118, 12, COL_PANEL2);
    if (it->arc != ARC_NONE)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Extracts to a new folder:", COL_TEXT_FAINT);
        std::string dest = PathName(App_DestinationFor(*it)) + "\\";
        Gfx_TextFit(c, g_font_body_b, x + 6, boxY + 36, w - 12, dest.c_str(), COL_TEXT);
        int hx = Gfx_Hint(c, x + 6, boxY + 92, "A", "Extract", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 92, "X", "Extract here", COL_TEXT);
    }
    else if (it->isDir)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Folder", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_body, x + 6, boxY + 36, w - 12, 1, "Browse its contents.", COL_TEXT_DIM);
        Gfx_Hint(c, x + 6, boxY + 92, "A", "Open folder", COL_TEXT);
    }
    else
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Not an archive", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_small, x + 6, boxY + 38, w - 12, 3,
                     "Se7enZip extracts ZIP, 7z, RAR (incl. multi-part), TAR, TAR.GZ and GZ files.",
                     COL_TEXT_DIM);
    }
}

static void DrawHints(Canvas& c, App& a)
{
    Gfx_Fill(c, M, HINT_CY - 30, SCREEN_W - 2 * M, 1, COL_LINE);
    int x = M;
    const FileItem* it = App_Selected();
    if (it && it->isDir)              x = Gfx_Hint(c, x, HINT_CY, "A", "Open", COL_TEXT_DIM);
    else if (it && it->arc != ARC_NONE)
    {
        x = Gfx_Hint(c, x, HINT_CY, "A", "Extract", COL_TEXT_DIM);
        x = Gfx_Hint(c, x, HINT_CY, "X", "Extract here", COL_TEXT_DIM);
    }
    x = Gfx_Hint(c, x, HINT_CY, "B", "Back", COL_TEXT_DIM);
    x = Gfx_Hint(c, x, HINT_CY, "Y", "Refresh", COL_TEXT_DIM);

    // right-aligned group
    const char* lab[] = { "Menu", "Exit" };
    const char* btn[] = { "START", "BACK" };
    int wTotal = 0;
    for (int i = 0; i < 2; ++i)
        wTotal += Gfx_TextWidth(g_font_small_b, btn[i]) + 18 + 9 + Gfx_TextWidth(g_font_small, lab[i]) + 26;
    int rx = SCREEN_W - M - wTotal + 26;
    for (int i = 0; i < 2; ++i) rx = Gfx_Hint(c, rx, HINT_CY, btn[i], lab[i], COL_TEXT_DIM);
}

static void DrawToast(Canvas& c, App& a)
{
    if (a.toast.empty()) return;
    unsigned age = a.now - a.toastTime;
    if (age > 3500) return;
    u32 alpha = age > 3000 ? (3500 - age) * 255 / 500 : 255;
    int tw = Gfx_TextWidth(g_font_body, a.toast.c_str());
    int w = tw + 48, h = 46, x = (SCREEN_W - w) / 2, y = LIST_Y + LIST_H - h - 18;
    Gfx_RoundRect(c, x, y, w, h, 23, (alpha * 0xF0 / 255) << 24 | 0x2A313C);
    Gfx_Text(c, g_font_body, x + 24, y + 9, a.toast.c_str(), (alpha << 24) | (a.toastColor & 0xFFFFFF));
}

// ---------------------------------------------------------------- modals

static void Dim(Canvas& c) { Gfx_Fill(c, 0, 0, SCREEN_W, SCREEN_H, 0xB8000000); }

static void Card(Canvas& c, int x, int y, int w, int h)
{
    Gfx_RoundRect(c, x + 4, y + 8, w, h, 20, 0x60000000);           // shadow
    Gfx_RoundRect(c, x, y, w, h, 20, 0xFF1A2029);
    Gfx_RoundRectOutline(c, x, y, w, h, 20, 1, 0xFF2C3440);
}

static void DrawExtractDialog(Canvas& c, App& a)
{
    const FileItem* it = App_Selected();
    if (!it) return;
    int w = 700, h = 372, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Text(c, g_font_head, x + 32, y + 26, "Extract archive", COL_TEXT);

    DrawItemIcon(c, *it, x + 28, y + 76, 56);
    Gfx_TextFit(c, g_font_body_b, x + 96, y + 80, w - 130, it->name.c_str(), COL_TEXT);
    char info[96];
    StrFormat(info, sizeof(info), "%s " CH_DOT " %s", ArcTypeDescription(it->arc), FormatBytes(it->size).c_str());
    Gfx_Text(c, g_font_small, x + 96, y + 110, info, COL_TEXT_DIM);

    // two destination choices
    const char* titles[2] = { "New folder", "Here" };
    std::string paths[2] = { a.extractTarget + "\\", a.path };
    const char* keys[2] = { "A", "X" };
    for (int i = 0; i < 2; ++i)
    {
        int oy = y + 150 + i * 70;
        bool sel = (a.dialogSel == i);
        Gfx_RoundRect(c, x + 24, oy, w - 48, 60, 12, sel ? COL_SELECT : 0xFF20262F);
        if (sel) Gfx_RoundRectOutline(c, x + 24, oy, w - 48, 60, 12, 2, COL_ACCENT_DK);
        Gfx_ButtonGlyph(c, x + 40, oy + 30, keys[i][0]);
        Gfx_Text(c, g_font_body_b, x + 82, oy + 6, titles[i], COL_TEXT);
        Gfx_TextFit(c, g_font_small, x + 82, oy + 33, w - 140, paths[i].c_str(), COL_TEXT_DIM, true);
    }
    const Drive& dr = a.drives[a.drive];
    if (dr.totalBytes)
    {
        std::string fs = FormatBytes(dr.freeBytes) + " free on " + dr.label;
        Gfx_Text(c, g_font_small, x + 32, y + h - 48, fs.c_str(), COL_TEXT_FAINT);
    }
    int hx = x + w - 32 - (Gfx_TextWidth(g_font_small, "Cancel") + 26 + 9);
    Gfx_Hint(c, hx, y + h - 38, "B", "Cancel", COL_TEXT_DIM);
}

static void DrawSimpleDialog(Canvas& c, const char* title, const std::string& text,
                             const char* aLabel, const char* bLabel, u32 accent)
{
    int w = 620, h = 250, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Fill(c, x + 32, y + 26, 4, 30, accent);
    Gfx_Text(c, g_font_head, x + 48, y + 24, title, COL_TEXT);
    Gfx_TextWrap(c, g_font_body, x + 32, y + 82, w - 64, 3, text.c_str(), COL_TEXT_DIM, 4);
    int hx = x + 32;
    if (aLabel) hx = Gfx_Hint(c, hx, y + h - 40, "A", aLabel, COL_TEXT);
    if (bLabel) Gfx_Hint(c, hx, y + h - 40, "B", bLabel, COL_TEXT);
}

static void DrawProgress(Canvas& c, App& a)
{
    ExtractJob* j = a.job;
    if (!j) return;
    int w = 780, h = 330, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);

    Gfx_Spinner(c, x + 50, y + 50, 14, a.now, COL_ACCENT);
    Gfx_Text(c, g_font_head, x + 82, y + 20, j->cancel ? "Cancelling" CH_ELLIPSIS : "Extracting", COL_TEXT);
    Gfx_TextFit(c, g_font_body, x + 82, y + 56, w - 120, PathName(j->archivePath).c_str(), COL_TEXT_DIM);

    u64 total = j->bytesTotal, done = j->bytesDone;
    double frac = total ? (double)done / (double)total : 0.0;
    if (frac > 1) frac = 1;

    std::string cur = j->waitingForInput ? std::string("Waiting for password" CH_ELLIPSIS) : Job_Current(j);
    Gfx_Text(c, g_font_small, x + 32, y + 112, "Current file", COL_TEXT_FAINT);
    Gfx_TextFit(c, g_font_body_b, x + 32, y + 136, w - 64, cur.empty() ? "Reading archive" CH_ELLIPSIS : PathName(cur).c_str(), COL_TEXT);

    Gfx_ProgressBar(c, x + 32, y + 190, w - 64, 14, frac, 0xFF262D38, COL_ACCENT);
    char pct[16];
    StrFormat(pct, sizeof(pct), "%d%%", (int)(frac * 100));
    Gfx_TextRight(c, g_font_head, x + w - 32, y + 214, pct, COL_TEXT);

    unsigned elapsed = a.now - j->startMs;
    double speed = elapsed > 500 ? done / (elapsed / 1000.0) : 0;
    char stats[160];
    if (j->filesTotal > 0)
        StrFormat(stats, sizeof(stats), "%d of %d files " CH_DOT " %s of %s",
                  j->filesDone, j->filesTotal, FormatBytes(done).c_str(), FormatBytes(total).c_str());
    else
        StrFormat(stats, sizeof(stats), "%d files " CH_DOT " %s", j->filesDone, FormatBytes(done).c_str());
    Gfx_Text(c, g_font_body, x + 32, y + 218, stats, COL_TEXT_DIM);

    char eta[96] = "";
    if (speed > 0 && total > done && elapsed > 1500)
    {
        unsigned left = (unsigned)((total - done) / speed);
        if (left < 60) StrFormat(eta, sizeof(eta), "%s/s " CH_DOT " less than a minute left", FormatBytes((u64)speed).c_str());
        else StrFormat(eta, sizeof(eta), "%s/s " CH_DOT " about %u min left", FormatBytes((u64)speed).c_str(), (left + 59) / 60);
    }
    else if (speed > 0)
        StrFormat(eta, sizeof(eta), "%s/s", FormatBytes((u64)speed).c_str());
    Gfx_Text(c, g_font_small, x + 32, y + 252, eta, COL_TEXT_FAINT);

    if (!j->cancel && !j->waitingForInput)
        Gfx_Hint(c, x + 32, y + h - 34, "B", "Cancel", COL_TEXT_DIM);
}

static void DrawResult(Canvas& c, App& a)
{
    int w = 680, h = 320, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    if (a.resultOk) Gfx_IconCheck(c, x + 58, y + 58, 26, COL_ACCENT_DK);
    else if (a.resultCancelled) Gfx_IconCross(c, x + 58, y + 58, 26, 0xFF7A5A1F);
    else Gfx_IconCross(c, x + 58, y + 58, 26, 0xFF8A2E2A);
    Gfx_Text(c, g_font_head, x + 100, y + 40, a.resultTitle.c_str(), COL_TEXT);
    Gfx_TextWrap(c, g_font_body, x + 32, y + 106, w - 64, 5, a.resultText.c_str(), COL_TEXT_DIM, 4);
    int hx = x + 32;
    bool isDir = false;
    if (!a.resultDir.empty() && a.resultDir != a.path && Plat::Exists(a.resultDir, &isDir) && isDir)
        hx = Gfx_Hint(c, hx, y + h - 38, "A", "Open folder", COL_TEXT);
    Gfx_Hint(c, hx, y + h - 38, "B", "Close", COL_TEXT);
}

static void DrawMenu(Canvas& c, App& a)
{
    int n = App_MenuCount();
    int w = 440, h = 110 + n * 54 + 50, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Text(c, g_font_head, x + 32, y + 26, "Menu", COL_TEXT);
    for (int i = 0; i < n; ++i)
    {
        int iy = y + 84 + i * 54;
        if (i == a.menuSel)
        {
            Gfx_RoundRect(c, x + 18, iy, w - 36, 46, 12, COL_SELECT);
            Gfx_RoundRect(c, x + 18, iy + 10, 4, 26, 2, COL_ACCENT);
        }
        Gfx_Text(c, i == a.menuSel ? g_font_body_b : g_font_body, x + 38, iy + 9, App_MenuItem(i),
                 i == n - 1 ? COL_ERROR : COL_TEXT);
    }
    int hx = Gfx_Hint(c, x + 32, y + h - 36, "A", "Select", COL_TEXT_DIM);
    Gfx_Hint(c, hx, y + h - 36, "B", "Close", COL_TEXT_DIM);
}

static void DrawAbout(Canvas& c, App& a)
{
    int w = 760, h = 470, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    DrawLogo(c, x + 32, y + 30, 52);
    Gfx_Text(c, g_font_title, x + 100, y + 34, APP_NAME " " APP_VERSION, COL_TEXT);
    int ty = y + 104;
    ty += (g_font_body.lineHeight + 4) * Gfx_TextWrap(c, g_font_body, x + 32, ty, w - 64, 2,
        "Extracts ZIP, 7z, RAR (incl. multi-part and passwords), TAR, TAR.GZ and GZ archives on the console.",
        COL_TEXT, 4) + 10;
    ty += (g_font_small.lineHeight + 4) * Gfx_TextWrap(c, g_font_small, x + 32, ty, w - 64, 2,
        "Rebuilt from Se7enZip v0.6 by Professional (se7ensins).", COL_TEXT_DIM, 4) + 14;
    Gfx_Text(c, g_font_small_b, x + 32, ty, "Open-source components", COL_TEXT_DIM);
    ty += 30;
    const char* lines[] = {
        "UnRAR " CH_DOT " Copyright Alexander Roshal. UnRAR source code may not be used to",
        "develop a RAR (WinRAR) compatible archiver.",
        "LZMA SDK " CH_DOT " Igor Pavlov, public domain",
        "zlib " CH_DOT " Copyright Jean-loup Gailly and Mark Adler",
        "Inter typeface " CH_DOT " The Inter Project Authors, SIL Open Font License 1.1" };
    for (int i = 0; i < 5; ++i, ty += 26)
        Gfx_Text(c, g_font_small, x + 32, ty, lines[i], COL_TEXT_DIM);
    std::string drives = "Drives: " + Plat::DriveReport();
    Gfx_TextFit(c, g_font_small, x + 32, ty + 8, w - 64, drives.c_str(), COL_TEXT_FAINT);
    Gfx_Hint(c, x + 32, y + h - 38, "B", "Close", COL_TEXT_DIM);
}

void Ui_Draw(Canvas& c, App& a)
{
    DrawBackground(c);
    DrawHeader(c, a);
    DrawList(c, a);
    DrawDetails(c, a);
    DrawHints(c, a);
    DrawToast(c, a);

    switch (a.mode)
    {
    case MODE_MENU:     Dim(c); DrawMenu(c, a); break;
    case MODE_ABOUT:    Dim(c); DrawAbout(c, a); break;
    case MODE_PROGRESS: Dim(c); DrawProgress(c, a); break;
    case MODE_RESULT:   Dim(c); DrawResult(c, a); break;
    case MODE_DIALOG:
        Dim(c);
        if (a.dialog == DLG_EXTRACT) DrawExtractDialog(c, a);
        else if (a.dialog == DLG_EXIT)
            DrawSimpleDialog(c, "Exit Se7enZip?", "You'll go back to your launcher (for example Aurora or FSD).",
                             "Exit", "Stay", COL_ERROR);
        else if (a.dialog == DLG_CANCEL)
        {
            DrawProgress(c, a);
            Dim(c);
            DrawSimpleDialog(c, "Cancel extraction?",
                             "Files that are already extracted are kept. The file being written right now is removed.",
                             "Cancel extraction", "Keep going", COL_WARN);
        }
        else if (a.dialog == DLG_MESSAGE)
            DrawSimpleDialog(c, a.dialogTitle.c_str(), a.dialogText, "OK", 0, COL_ACCENT);
        break;
    default: break;
    }
}
