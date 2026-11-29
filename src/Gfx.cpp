// Gfx.cpp - software rasteriser (anti-aliased shapes and text)
#include "Gfx.h"
#include <string.h>
#include <math.h>

static inline u32 Blend(u32 d, u32 s, u32 a)       // a: 0..255
{
    u32 ia = 255 - a;
    u32 rb = (((s & 0xFF00FF) * a + (d & 0xFF00FF) * ia) >> 8) & 0xFF00FF;
    u32 g  = (((s & 0x00FF00) * a + (d & 0x00FF00) * ia) >> 8) & 0x00FF00;
    return 0xFF000000 | rb | g;
}

static inline void Plot(Canvas& c, int x, int y, u32 color, u32 a)
{
    if (x < c.clipX0 || y < c.clipY0 || x >= c.clipX1 || y >= c.clipY1 || a == 0)
        return;
    u32* p = c.px + y * c.pitch + x;
    *p = (a >= 255) ? (color | 0xFF000000) : Blend(*p, color, a);
}

static inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void Gfx_Init(Canvas& c, u32* pixels, int w, int h)
{
    c.px = pixels; c.w = w; c.h = h; c.pitch = w;
    Gfx_ResetClip(c);
}

void Gfx_SetClip(Canvas& c, int x, int y, int w, int h)
{
    c.clipX0 = x < 0 ? 0 : x;
    c.clipY0 = y < 0 ? 0 : y;
    c.clipX1 = (x + w > c.w) ? c.w : x + w;
    c.clipY1 = (y + h > c.h) ? c.h : y + h;
}

void Gfx_ResetClip(Canvas& c) { c.clipX0 = 0; c.clipY0 = 0; c.clipX1 = c.w; c.clipY1 = c.h; }

void Gfx_Clear(Canvas& c, u32 color)
{
    for (int i = 0, n = c.pitch * c.h; i < n; ++i)
        c.px[i] = color;
}

void Gfx_Fill(Canvas& c, int x, int y, int w, int h, u32 color)
{
    int x0 = x < c.clipX0 ? c.clipX0 : x, y0 = y < c.clipY0 ? c.clipY0 : y;
    int x1 = x + w > c.clipX1 ? c.clipX1 : x + w, y1 = y + h > c.clipY1 ? c.clipY1 : y + h;
    if (x0 >= x1 || y0 >= y1)
        return;
    u32 a = color >> 24;
    for (int yy = y0; yy < y1; ++yy)
    {
        u32* p = c.px + yy * c.pitch + x0;
        if (a >= 255)
            for (int xx = x0; xx < x1; ++xx) *p++ = color;
        else
            for (int xx = x0; xx < x1; ++xx, ++p) *p = Blend(*p, color, a);
    }
}

static u32 Lerp(u32 a, u32 b, int t)   // t 0..256
{
    u32 r = 0;
    for (int sh = 0; sh < 32; sh += 8)
    {
        int ca = (a >> sh) & 0xFF, cb = (b >> sh) & 0xFF;
        r |= (u32)(ca + ((cb - ca) * t >> 8)) << sh;
    }
    return r;
}

void Gfx_GradientV(Canvas& c, int x, int y, int w, int h, u32 top, u32 bottom)
{
    for (int i = 0; i < h; ++i)
        Gfx_Fill(c, x, y + i, w, 1, Lerp(top, bottom, h > 1 ? i * 256 / (h - 1) : 0));
}

void Gfx_RoundRect(Canvas& c, int x, int y, int w, int h, int r, u32 color)
{
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0) { Gfx_Fill(c, x, y, w, h, color); return; }

    u32 ca = color >> 24;
    Gfx_Fill(c, x, y + r, w, h - 2 * r, color);               // middle band
    for (int row = 0; row < r; ++row)
    {
        float py = row + 0.5f;                                 // distance from top edge
        for (int col = 0; col < r; ++col)
        {
            float dx = r - (col + 0.5f), dy = r - py;
            float cov = Clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
            u32 a = (u32)(cov * ca + 0.5f);
            Plot(c, x + col,         y + row,         color, a);
            Plot(c, x + w - 1 - col, y + row,         color, a);
            Plot(c, x + col,         y + h - 1 - row, color, a);
            Plot(c, x + w - 1 - col, y + h - 1 - row, color, a);
        }
        Gfx_Fill(c, x + r, y + row,         w - 2 * r, 1, color);
        Gfx_Fill(c, x + r, y + h - 1 - row, w - 2 * r, 1, color);
    }
}

void Gfx_RoundRectOutline(Canvas& c, int x, int y, int w, int h, int r, int t, u32 color)
{
    // simple outline: thin edges plus anti-aliased corner rings
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    Gfx_Fill(c, x + r, y, w - 2 * r, t, color);
    Gfx_Fill(c, x + r, y + h - t, w - 2 * r, t, color);
    Gfx_Fill(c, x, y + r, t, h - 2 * r, color);
    Gfx_Fill(c, x + w - t, y + r, t, h - 2 * r, color);
    u32 ca = color >> 24;
    for (int row = 0; row < r; ++row)
        for (int col = 0; col < r; ++col)
        {
            float dx = r - (col + 0.5f), dy = r - (row + 0.5f);
            float d = sqrtf(dx * dx + dy * dy);
            float cov = Clamp01(r - d + 0.5f) * Clamp01(d - (r - t) + 0.5f);
            u32 a = (u32)(cov * ca + 0.5f);
            Plot(c, x + col, y + row, color, a);
            Plot(c, x + w - 1 - col, y + row, color, a);
            Plot(c, x + col, y + h - 1 - row, color, a);
            Plot(c, x + w - 1 - col, y + h - 1 - row, color, a);
        }
}

void Gfx_Circle(Canvas& c, float cx, float cy, float r, u32 color)
{
    int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
    int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
    u32 ca = color >> 24;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float cov = Clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f);
            if (cov > 0.0f) Plot(c, x, y, color, (u32)(cov * ca + 0.5f));
        }
}

// thick anti-aliased line segment with round caps
static void Capsule(Canvas& c, float x0, float y0, float x1, float y1, float rad, u32 color)
{
    int bx0 = (int)floorf((x0 < x1 ? x0 : x1) - rad - 1), bx1 = (int)ceilf((x0 > x1 ? x0 : x1) + rad + 1);
    int by0 = (int)floorf((y0 < y1 ? y0 : y1) - rad - 1), by1 = (int)ceilf((y0 > y1 ? y0 : y1) + rad + 1);
    float vx = x1 - x0, vy = y1 - y0, len2 = vx * vx + vy * vy;
    u32 ca = color >> 24;
    for (int y = by0; y <= by1; ++y)
        for (int x = bx0; x <= bx1; ++x)
        {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = len2 > 0 ? Clamp01((px * vx + py * vy) / len2) : 0.0f;
            float dx = px - vx * t, dy = py - vy * t;
            float cov = Clamp01(rad - sqrtf(dx * dx + dy * dy) + 0.5f);
            if (cov > 0.0f) Plot(c, x, y, color, (u32)(cov * ca + 0.5f));
        }
}

void Gfx_Triangle(Canvas& c, float x0, float y0, float x1, float y1, float x2, float y2, u32 color)
{
    float minx = x0, maxx = x0, miny = y0, maxy = y0;
    if (x1 < minx) minx = x1; if (x2 < minx) minx = x2; if (x1 > maxx) maxx = x1; if (x2 > maxx) maxx = x2;
    if (y1 < miny) miny = y1; if (y2 < miny) miny = y2; if (y1 > maxy) maxy = y1; if (y2 > maxy) maxy = y2;
    u32 ca = color >> 24;
    for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); ++y)
        for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); ++x)
        {
            int inside = 0;                                       // 4x4 supersampling
            for (int sy = 0; sy < 4; ++sy)
                for (int sx = 0; sx < 4; ++sx)
                {
                    float px = x + (sx + 0.5f) / 4, py = y + (sy + 0.5f) / 4;
                    float e0 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0);
                    float e1 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1);
                    float e2 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2);
                    if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0))
                        ++inside;
                }
            if (inside) Plot(c, x, y, color, ca * inside / 16);
        }
}

// ---------------------------------------------------------------- text

static const Glyph* GlyphFor(const Font& f, unsigned char ch)
{
    int idx = (int)ch - f.firstChar;
    if (idx < 0 || idx >= f.numChars)
        idx = '?' - f.firstChar;
    return &f.glyphs[idx];
}

int Gfx_TextWidthN(const Font& f, const char* s, int n)
{
    int w = 0;
    for (int i = 0; i < n && s[i]; ++i)
        w += GlyphFor(f, (unsigned char)s[i])->advance;
    return w;
}

int Gfx_TextWidth(const Font& f, const char* s) { return Gfx_TextWidthN(f, s, 0x7FFFFFFF); }

static int DrawTextN(Canvas& c, const Font& f, int x, int y, const char* s, int n, u32 color)
{
    u32 ca = color >> 24;
    for (int i = 0; i < n && s[i]; ++i)
    {
        const Glyph* g = GlyphFor(f, (unsigned char)s[i]);
        if (g->w > 0 && x + g->x < c.clipX1 && x + g->x + g->w > c.clipX0)
        {
            int stride = (g->w + 1) / 2;
            const unsigned char* bits = f.bits + g->offset;
            for (int gy = 0; gy < g->h; ++gy)
            {
                int py = y + g->y + gy;
                if (py < c.clipY0 || py >= c.clipY1) continue;
                const unsigned char* row = bits + gy * stride;
                for (int gx = 0; gx < g->w; ++gx)
                {
                    unsigned cov = (gx & 1) ? (row[gx >> 1] & 15) : (row[gx >> 1] >> 4);
                    if (cov) Plot(c, x + g->x + gx, py, color, cov * 17 * ca / 255);
                }
            }
        }
        x += g->advance;
    }
    return x;
}

int Gfx_Text(Canvas& c, const Font& f, int x, int y, const char* s, u32 color)
{
    return DrawTextN(c, f, x, y, s, 0x7FFFFFFF, color);
}

int Gfx_TextFit(Canvas& c, const Font& f, int x, int y, int maxW, const char* s, u32 color, bool fromLeft)
{
    int len = (int)strlen(s);
    if (Gfx_TextWidth(f, s) <= maxW)
        return Gfx_Text(c, f, x, y, s, color);
    int ell = Gfx_TextWidth(f, CH_ELLIPSIS);
    if (!fromLeft)
    {
        int n = len;
        while (n > 0 && Gfx_TextWidthN(f, s, n) + ell > maxW) --n;
        x = DrawTextN(c, f, x, y, s, n, color);
        return Gfx_Text(c, f, x, y, CH_ELLIPSIS, color);
    }
    int start = 0;
    while (start < len && Gfx_TextWidth(f, s + start) + ell > maxW) ++start;
    x = Gfx_Text(c, f, x, y, CH_ELLIPSIS, color);
    return Gfx_Text(c, f, x, y, s + start, color);
}

void Gfx_TextRight(Canvas& c, const Font& f, int right, int y, const char* s, u32 color)
{
    Gfx_Text(c, f, right - Gfx_TextWidth(f, s), y, s, color);
}

void Gfx_TextCenter(Canvas& c, const Font& f, int cx, int y, const char* s, u32 color)
{
    Gfx_Text(c, f, cx - Gfx_TextWidth(f, s) / 2, y, s, color);
}

int Gfx_TextWrap(Canvas& c, const Font& f, int x, int y, int maxW, int maxLines,
                 const char* s, u32 color, int lineGap)
{
    int lines = 0;
    const char* p = s;
    while (*p && lines < maxLines)
    {
        // find how many chars fit on this line, breaking at spaces / separators
        int n = 0, lastBreak = -1;
        while (p[n] && p[n] != '\n' && Gfx_TextWidthN(f, p, n + 1) <= maxW)
        {
            if (p[n] == ' ' || p[n] == '\\' || p[n] == '/' || p[n] == '-' || p[n] == '_')
                lastBreak = n;
            ++n;
        }
        if (p[n] && p[n] != '\n' && lastBreak >= 0)
            n = lastBreak + 1;
        if (n == 0 && *p != '\n') n = 1;

        bool last = (lines == maxLines - 1) && p[n] && p[n] != '\n';
        if (last)
            Gfx_TextFit(c, f, x, y, maxW, p, color);   // ellipsise the rest
        else
            DrawTextN(c, f, x, y, p, n, color);
        p += n;
        if (*p == '\n') ++p;
        while (*p == ' ') ++p;
        y += f.lineHeight + lineGap;
        ++lines;
        if (last) break;
    }
    return lines;
}

// ---------------------------------------------------------------- widgets

int Gfx_ButtonGlyph(Canvas& c, int x, int cy, char button)
{
    u32 bg = 0xFF5DB82A, fg = 0xFFFFFFFF;                     // A
    if (button == 'B') bg = 0xFFE0433A;
    if (button == 'X') bg = 0xFF2F7FE0;
    if (button == 'Y') { bg = 0xFFF2C21B; fg = 0xFF1B1F24; }
    const int r = 13;
    Gfx_Circle(c, x + r + 0.0f, (float)cy, (float)r, bg);
    char s[2] = { button, 0 };
    Gfx_TextCenter(c, g_font_small_b, x + r, cy - g_font_small_b.lineHeight / 2, s, fg);
    return x + 2 * r;
}

int Gfx_PillGlyph(Canvas& c, int x, int cy, const char* label)
{
    int tw = Gfx_TextWidth(g_font_small_b, label);
    int w = tw + 18, h = 26;
    Gfx_RoundRect(c, x, cy - h / 2, w, h, 7, 0xFF3B4350);
    Gfx_Text(c, g_font_small_b, x + 9, cy - g_font_small_b.lineHeight / 2, label, 0xFFF1F4F7);
    return x + w;
}

int Gfx_Hint(Canvas& c, int x, int cy, const char* button, const char* label, u32 textColor)
{
    if (button[0] && !button[1])
        x = Gfx_ButtonGlyph(c, x, cy, button[0]);
    else
        x = Gfx_PillGlyph(c, x, cy, button);
    x += 9;
    x = Gfx_Text(c, g_font_small, x, cy - g_font_small.lineHeight / 2, label, textColor);
    return x + 26;
}

void Gfx_IconFolder(Canvas& c, int x, int y, int s)
{
    int r = s / 10 + 1;
    Gfx_RoundRect(c, x + s * 6 / 100, y + s * 16 / 100, s * 42 / 100, s * 24 / 100, r, 0xFFC98E1E);
    Gfx_RoundRect(c, x + s * 4 / 100, y + s * 26 / 100, s * 92 / 100, s * 62 / 100, r, 0xFFF2B640);
    Gfx_Fill(c, x + s * 4 / 100 + r, y + s * 26 / 100 + 1, s * 92 / 100 - 2 * r, s / 28 + 1, 0x40FFFFFF);
}

static void Page(Canvas& c, int x, int y, int s, u32 color)
{
    int px = x + s * 17 / 100, py = y + s * 6 / 100, pw = s * 66 / 100, ph = s * 88 / 100;
    int fold = s * 22 / 100;
    Gfx_RoundRect(c, px, py, pw, ph, s / 14 + 1, color);
    // folded corner
    Gfx_Triangle(c, (float)(px + pw - fold), (float)py, (float)(px + pw), (float)py,
                 (float)(px + pw), (float)(py + fold), 0xFF0E1116);
    Gfx_Triangle(c, (float)(px + pw - fold), (float)py, (float)(px + pw), (float)(py + fold),
                 (float)(px + pw - fold), (float)(py + fold), 0x60FFFFFF);
}

void Gfx_IconFile(Canvas& c, int x, int y, int s)
{
    Page(c, x, y, s, 0xFFA9B4C2);
    for (int i = 0; i < 3; ++i)
        Gfx_Fill(c, x + s * 29 / 100, y + s * (44 + i * 14) / 100, s * 42 / 100, s / 20 + 1, 0x70263039);
}

void Gfx_IconArchive(Canvas& c, int x, int y, int s, u32 color, const char* label)
{
    Page(c, x, y, s, color);
    // zipper
    int zx = x + s * 46 / 100, zw = s * 8 / 100 + 1;
    for (int i = 0; i < 4; ++i)
        Gfx_Fill(c, zx + ((i & 1) ? zw : 0), y + s * (12 + i * 7) / 100, zw, s * 6 / 100 + 1, 0x90FFFFFF);
    if (label && s >= 40)
    {
        const Font& f = (s >= 60) ? g_font_body_b : g_font_small_b;
        Gfx_TextCenter(c, f, x + s / 2, y + s * 52 / 100, label, 0xFFFFFFFF);
    }
}

void Gfx_IconDrive(Canvas& c, int x, int y, int s, u32 color)
{
    Gfx_RoundRect(c, x + s / 10, y + s * 3 / 10, s * 8 / 10, s * 4 / 10, s / 10, color);
    Gfx_Circle(c, x + s * 0.74f, y + s * 0.5f, s * 0.06f, 0xFF0E1116);
}

void Gfx_IconCheck(Canvas& c, int cx, int cy, int r, u32 bg)
{
    Gfx_Circle(c, (float)cx, (float)cy, (float)r, bg);
    float t = r * 0.13f;
    Capsule(c, cx - r * 0.42f, cy + r * 0.02f, cx - r * 0.12f, cy + r * 0.32f, t, 0xFFFFFFFF);
    Capsule(c, cx - r * 0.12f, cy + r * 0.32f, cx + r * 0.45f, cy - r * 0.30f, t, 0xFFFFFFFF);
}

void Gfx_IconCross(Canvas& c, int cx, int cy, int r, u32 bg)
{
    Gfx_Circle(c, (float)cx, (float)cy, (float)r, bg);
    float t = r * 0.13f, k = r * 0.36f;
    Capsule(c, cx - k, cy - k, cx + k, cy + k, t, 0xFFFFFFFF);
    Capsule(c, cx - k, cy + k, cx + k, cy - k, t, 0xFFFFFFFF);
}

void Gfx_ProgressBar(Canvas& c, int x, int y, int w, int h, double frac, u32 track, u32 fill)
{
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    Gfx_RoundRect(c, x, y, w, h, h / 2, track);
    int fw = (int)(w * frac + 0.5);
    if (fw > 0)
        Gfx_RoundRect(c, x, y, fw < h ? h : fw, h, h / 2, fill);
}

void Gfx_Spinner(Canvas& c, int cx, int cy, int r, unsigned timeMs, u32 color)
{
    const int dots = 10;
    int head = (int)(timeMs / 80) % dots;
    for (int i = 0; i < dots; ++i)
    {
        float ang = 6.2831853f * i / dots;
        int age = (head - i + dots) % dots;
        u32 a = (u32)(255 - age * 22);
        Gfx_Circle(c, cx + sinf(ang) * r, cy - cosf(ang) * r, r * 0.16f, (color & 0xFFFFFF) | (a << 24));
    }
}
