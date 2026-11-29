// App.h - application state shared by the logic (App.cpp) and screens (Ui.cpp)
#pragma once
#include "Platform.h"
#include "Gfx.h"
#include "Extract.h"

#define APP_NAME    "Se7enZip"
#define APP_VERSION "1.0"

enum { SCREEN_W = 1280, SCREEN_H = 720 };

// Theme
static const u32 COL_BG         = 0xFF0D1015;
static const u32 COL_BG2        = 0xFF12161C;
static const u32 COL_PANEL      = 0xFF161B22;
static const u32 COL_PANEL2     = 0xFF1B212A;
static const u32 COL_ROW_ALT    = 0xFF181D25;
static const u32 COL_LINE       = 0xFF262D38;
static const u32 COL_SELECT     = 0xFF1E3A2C;
static const u32 COL_TEXT       = 0xFFECF0F4;
static const u32 COL_TEXT_DIM   = 0xFF9AA5B2;
static const u32 COL_TEXT_FAINT = 0xFF5E6977;
static const u32 COL_ACCENT     = 0xFF3DDC84;
static const u32 COL_ACCENT_DK  = 0xFF1F7A4A;
static const u32 COL_WARN       = 0xFFF2B84B;
static const u32 COL_ERROR      = 0xFFFF5F57;

enum Mode { MODE_BROWSE, MODE_MENU, MODE_DIALOG, MODE_PROGRESS, MODE_RESULT, MODE_ABOUT };
enum DialogKind { DLG_NONE, DLG_EXTRACT, DLG_EXIT, DLG_CANCEL, DLG_MESSAGE };

struct Drive
{
    const char* root;      // "Hdd:\"
    const char* label;     // "Hard Drive"
    bool        available;
    u64         freeBytes, totalBytes;
};

struct FileItem
{
    std::string name;
    std::string fullPath;
    bool        isDir;
    u64         size;
    u64         mtime;
    ArcType     arc;
};

struct App
{
    Mode        mode;
    Drive       drives[6];
    int         numDrives;
    int         drive;
    std::string path;                    // current folder, e.g. "Hdd:\Downloads"
    std::vector<FileItem> items;
    int         sel, scroll;
    bool        listError;

    // dialog
    DialogKind  dialog;
    int         dialogSel;               // highlighted button
    std::string dialogTitle, dialogText;
    std::string extractTarget;           // "<dir>\<stem>" proposal

    // menu
    int         menuSel;

    // job / result
    ExtractJob* job;
    bool        resultOk, resultCancelled;
    std::string resultTitle, resultText, resultDir;

    // toast
    std::string toast;
    unsigned    toastTime;
    u32         toastColor;

    // input
    unsigned    prevButtons;
    int         repeatDir;
    unsigned    repeatAt;
    unsigned    now;
    unsigned    lastDriveCheck;
    bool        exitRequested;
};

extern App g_app;

void App_Init();
void App_Update(const PadState& pad, unsigned nowMs);
void App_Draw(Canvas& c);
bool App_ExitRequested();
void App_Shutdown();

// Ui.cpp
void Ui_Draw(Canvas& c, App& a);
int  Ui_VisibleRows();

// App.cpp helpers used by Ui.cpp
const FileItem* App_Selected();
std::string     App_DestinationFor(const FileItem& it);
const char*     App_MenuItem(int i);
int             App_MenuCount();
