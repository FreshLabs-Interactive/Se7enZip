// Font.h - pre-rasterised anti-aliased fonts (see FontData.cpp)
#pragma once

struct Glyph
{
    int offset;          // into bits[]
    int x, y;            // draw offset from pen position / line top
    int w, h;            // bitmap size (rows padded to whole bytes)
    int advance;
};

struct Font
{
    int                  lineHeight;
    int                  ascent;
    int                  firstChar;   // 32
    int                  numChars;    // 32..126 + extras
    const Glyph*         glyphs;
    const unsigned char* bits;        // 4-bit coverage
};

// Extra characters available in every font (use inside string literals)
#define CH_ELLIPSIS "\x7f"   // ...
#define CH_DOT      "\x80"   // middle dot
#define CH_ARROW    "\x81"   // right arrow
#define CH_DASH     "\x82"   // em dash

extern const Font g_font_small;     // Inter Regular 17
extern const Font g_font_small_b;   // Inter SemiBold 17
extern const Font g_font_body;      // Inter Regular 21
extern const Font g_font_body_b;    // Inter SemiBold 21
extern const Font g_font_head;      // Inter SemiBold 27
extern const Font g_font_title;     // Inter Bold 32
