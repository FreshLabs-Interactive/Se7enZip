// Gfx.h - small software rasteriser for a 32-bit ARGB framebuffer
#pragma once
#include "Platform.h"
#include "Font.h"

struct Canvas
{
    u32* px;
    int  w, h, pitch;                 // pitch in pixels
    int  clipX0, clipY0, clipX1, clipY1;
};

void Gfx_Init(Canvas& c, u32* pixels, int w, int h);
void Gfx_SetClip(Canvas& c, int x, int y, int w, int h);
void Gfx_ResetClip(Canvas& c);

// Colours are 0xAARRGGBB; alpha < 0xFF blends.
void Gfx_Clear(Canvas& c, u32 color);
void Gfx_Fill(Canvas& c, int x, int y, int w, int h, u32 color);
void Gfx_GradientV(Canvas& c, int x, int y, int w, int h, u32 top, u32 bottom);
void Gfx_RoundRect(Canvas& c, int x, int y, int w, int h, int r, u32 color);
void Gfx_RoundRectOutline(Canvas& c, int x, int y, int w, int h, int r, int t, u32 color);
void Gfx_Circle(Canvas& c, float cx, float cy, float r, u32 color);
void Gfx_Triangle(Canvas& c, float x0, float y0, float x1, float y1, float x2, float y2, u32 color);

// Text. y is the top of the line box. Returns the x after the last glyph.
int  Gfx_Text(Canvas& c, const Font& f, int x, int y, const char* s, u32 color);
int  Gfx_TextWidth(const Font& f, const char* s);
int  Gfx_TextWidthN(const Font& f, const char* s, int n);
// Draws s, cutting it with "..." to fit maxW (fromLeft: keeps the end, for paths)
int  Gfx_TextFit(Canvas& c, const Font& f, int x, int y, int maxW, const char* s, u32 color, bool fromLeft = false);
void Gfx_TextRight(Canvas& c, const Font& f, int right, int y, const char* s, u32 color);
void Gfx_TextCenter(Canvas& c, const Font& f, int cx, int y, const char* s, u32 color);
// Word-wraps into at most maxLines lines; returns lines used
int  Gfx_TextWrap(Canvas& c, const Font& f, int x, int y, int maxW, int maxLines,
                  const char* s, u32 color, int lineGap = 2);

// Widgets
int  Gfx_ButtonGlyph(Canvas& c, int x, int cy, char button);         // A/B/X/Y circle
int  Gfx_PillGlyph(Canvas& c, int x, int cy, const char* label);     // LB, RB, START, BACK
int  Gfx_Hint(Canvas& c, int x, int cy, const char* button, const char* label, u32 textColor);
void Gfx_IconFolder(Canvas& c, int x, int y, int s);
void Gfx_IconFile(Canvas& c, int x, int y, int s);
void Gfx_IconArchive(Canvas& c, int x, int y, int s, u32 color, const char* label);
void Gfx_IconDrive(Canvas& c, int x, int y, int s, u32 color);
void Gfx_IconCheck(Canvas& c, int cx, int cy, int r, u32 bg);
void Gfx_IconCross(Canvas& c, int cx, int cy, int r, u32 bg);
void Gfx_ProgressBar(Canvas& c, int x, int y, int w, int h, double frac, u32 track, u32 fill);
void Gfx_Spinner(Canvas& c, int cx, int cy, int r, unsigned timeMs, u32 color);
