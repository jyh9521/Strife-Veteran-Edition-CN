//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//    简体中文文本：译文查找、排版，以及叠在 320x200 画面上的高分辨率文字层
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifndef CN_TEST
#include "SDL.h"
#include "m_argv.h"
#endif

#include "cn_text.h"
#include "i_swap.h"
#include "i_timer.h"
#include "i_video.h"
#include "tables.h"

typedef unsigned long long cnhash_t;

// strife-cn.wad 里的三种数据块，格式由 tools/build_wad.py 定义
typedef struct
{
    unsigned int hashlo, hashhi;
    unsigned int source;    // 0；保留
    unsigned int target;    // 相对数据块开头的偏移
} cnentry_t;

typedef struct
{
    unsigned int   code;
    short          xoff, yoff;
    unsigned short w, h;
    unsigned short advance;
    unsigned short pad;
    unsigned int   data;    // 相对数据块开头的偏移；依次是各层的 w*h 字节
} cnglyph_t;

typedef struct
{
    char      magic[4];
    int       numglyphs;
    int       planes;
    int       em;           // 字身高度（文字层像素）
    cnglyph_t glyphs[1];
} cnfont_t;

typedef struct
{
    char      magic[4];
    int       numentries;
    cnentry_t entries[1];
} cntable_t;

typedef struct
{
    int  font;              // 0 小字 1 大字 2 标签 3 帮助页
    int  lineheight;        // 320x200 单位
    int  origheight;        // 原版字高，用来和原位置对齐
    byte top[3], bottom[3]; // 笔画颜色渐变
    byte edgetop[3], edgebottom[3];
    byte outer[3];
    // 不为 0 时改用原版字体的分行颜色，不做平滑渐变
    int  steps;
    const byte (*fill)[3];
    const byte (*edge)[3];  // NULL 表示单色描边 outer
    boolean noedge;
} cnstyledef_t;

// 以下颜色逐行取自原版图片
#define BIG_STEPS 17
static const byte bigfill[BIG_STEPS][3] =
{
    { 135, 15, 15 }, { 135, 15, 15 }, { 119, 11, 11 }, { 107, 7, 7 }, { 91, 7, 7 },
    { 79, 0, 0 }, { 63, 0, 0 }, { 63, 0, 0 }, { 51, 0, 0 }, { 51, 0, 0 }, { 39, 0, 0 },
    { 39, 0, 0 }, { 39, 0, 0 }, { 23, 0, 0 }, { 23, 0, 0 }, { 23, 0, 0 }, { 23, 0, 0 }
};
static const byte bigedge[BIG_STEPS][3] =
{
    { 107, 87, 71 }, { 107, 87, 71 }, { 119, 99, 79 }, { 119, 99, 79 }, { 131, 111, 91 },
    { 131, 111, 91 }, { 131, 111, 91 }, { 143, 127, 99 }, { 143, 127, 99 }, { 143, 127, 99 },
    { 155, 139, 111 }, { 155, 139, 111 }, { 155, 139, 111 }, { 167, 155, 119 },
    { 167, 155, 119 }, { 167, 155, 119 }, { 167, 155, 119 }
};
static const byte labelfill[5][3] =
    { { 215, 179, 0 }, { 231, 211, 0 }, { 215, 179, 0 }, { 199, 151, 0 }, { 183, 127, 0 } };
static const byte labeldim[1][3] = { { 199, 151, 0 } };
static const byte labelhead[5][3] =
    { { 47, 111, 27 }, { 35, 95, 19 }, { 23, 79, 11 }, { 15, 67, 7 }, { 15, 67, 7 } };
static const byte helphead[5][3] =
    { { 107, 7, 7 }, { 119, 11, 11 }, { 135, 15, 15 }, { 147, 19, 19 }, { 163, 23, 23 } };
static const byte helpkey[5][3] =
    { { 135, 63, 0 }, { 151, 83, 0 }, { 167, 103, 0 }, { 183, 127, 0 }, { 199, 151, 0 } };
static const byte helpmouse[5][3] =
    { { 35, 103, 115 }, { 47, 115, 127 }, { 59, 127, 139 }, { 75, 139, 155 }, { 91, 155, 167 } };
static const byte helppad[5][3] =
    { { 155, 151, 151 }, { 171, 167, 167 }, { 183, 183, 183 }, { 199, 195, 195 }, { 215, 211, 211 } };

static const cnstyledef_t styles[CN_NUMSTYLES] =
{
    { 0, 12,  7, { 247, 211,  71 }, { 223, 159,   0 }, {  55,   0,   0 }, {  55,   0,   0 }, { 0, 0, 0 } },
    { 0, 12,  6, { 243, 223,  15 }, { 207, 147,   0 }, {  47,  43,  19 }, {  47,  43,  19 }, { 0, 0, 0 } },
    { 0, 12,  6, { 243, 223,  15 }, { 207, 147,   0 }, {  27,  15,  15 }, {  27,  15,  15 }, { 0, 0, 0 } },
    { 1, 20, 17, { 0 }, { 0 }, { 0 }, { 0 }, { 19, 11, 11 }, BIG_STEPS, bigfill, bigedge },
    { 0, 13,  7, { 255, 251, 235 }, { 235, 223, 191 }, {   0,   0,   0 }, {   0,   0,   0 }, { 0, 0, 0 } },
    { 2, 10,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, 5, labelfill, NULL, true },
    { 2, 10,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, 1, labeldim,  NULL, true },
    { 2, 10,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 0 }, 5, labelhead, NULL, true },
    { 3, 12,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 19, 11, 11 }, 5, helphead,  NULL },
    { 3, 12,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 19, 11, 11 }, 5, helpkey,   NULL },
    { 3, 12,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 19, 11, 11 }, 5, helpmouse, NULL },
    { 3, 12,  7, { 0 }, { 0 }, { 0 }, { 0 }, { 19, 11, 11 }, 5, helppad,   NULL },
};

static boolean      cn_enabled;
static byte        *cn_file;
static int          cn_filelen;
static cntable_t   *cn_strings;
static cntable_t   *cn_subs;
static cnfont_t    *cn_fonts[4];

static unsigned int cn_layer[CN_LAYER_W * CN_LAYER_H];
static int          cn_dirty1 = CN_LAYER_H, cn_dirty2 = 0;

//=============================================================================
//
// 数据读取
//

static void *CN_FindLump(const char *name, int filelen)
{
    int num = *(int *)(cn_file + 4);
    int ofs = *(int *)(cn_file + 8);
    int i;

    if(num < 0 || ofs < 0 || (long long)ofs + (long long)num * 16 > filelen)
        return NULL;

    for(i = 0; i < num; i++)
    {
        byte *dir = cn_file + ofs + i * 16;
        int   pos = ((int *)dir)[0], size = ((int *)dir)[1];

        if(!strncmp((char *)dir + 8, name, 8) && pos >= 0 && size >= 16 &&
           (long long)pos + size <= filelen)
            return cn_file + pos;
    }

    return NULL;
}

static boolean CN_LoadFile(const char *path)
{
    FILE *f = fopen(path, "rb");
    long  len;

    if(!f)
        return false;

    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);

    if(len >= 12 && (cn_file = malloc(len)) != NULL &&
       fread(cn_file, 1, len, f) == (size_t)len && !memcmp(cn_file, "PWAD", 4))
    {
        cn_filelen  = len;
        cn_strings  = CN_FindLump("CNTEXT", len);
        cn_subs     = CN_FindLump("CNSUBS", len);
        cn_fonts[0] = CN_FindLump("CNFONTS", len);
        cn_fonts[1] = CN_FindLump("CNFONTB", len);
        cn_fonts[2] = CN_FindLump("CNFONTL", len);
        cn_fonts[3] = CN_FindLump("CNFONTH", len);
    }
    fclose(f);

    return cn_strings && cn_subs && cn_fonts[0] && cn_fonts[1] && cn_fonts[2] && cn_fonts[3];
}

void CN_Init(void)
{
    static boolean done;

    if(done)
        return;
    done = true;

#ifndef CN_TEST
    {
        char  path[1024];
        char *base;

        // -english：临时切回英文
        if(M_CheckParm("-english"))
            return;

        // 引擎用 ANSI 接口打开文件，这里和它保持一致，先试当前目录
        if(CN_LoadFile("strife-cn.wad"))
        {
            cn_enabled = true;
            return;
        }
        if((base = SDL_GetBasePath()) != NULL)
        {
            SDL_snprintf(path, sizeof(path), "%sstrife-cn.wad", base);
            SDL_free(base);
            cn_enabled = CN_LoadFile(path);
        }
    }
#else
    cn_enabled = CN_LoadFile("strife-cn.wad");
#endif
}

boolean CN_Enabled(void)
{
    return cn_enabled;
}

const void *CN_GetLump(const char *name)
{
    return cn_enabled ? CN_FindLump(name, cn_filelen) : NULL;
}

//=============================================================================
//
// 译文查找
//

//
// 原版字体没有大小写之分，对话文字又会被就地插入换行，
// 所以计算散列时统一成大写，并把连续空白当作一个空格；下划线在原版字体里就是空格。
//
static cnhash_t CN_Hash(const char *s)
{
    cnhash_t h = 14695981039346656037ULL;
    boolean  space = false, started = false;
    byte     c;

    for(; (c = (byte)*s) != 0; s++)
    {
        if(c == ' ' || c == '_' || c == '\n' || c == '\r' || c == '\t')
        {
            space = started;
            continue;
        }
        if(space)
        {
            h = (h ^ ' ') * 1099511628211ULL;
            space = false;
        }
        if(c >= 'a' && c <= 'z')
            c -= 'a' - 'A';
        h = (h ^ c) * 1099511628211ULL;
        started = true;
    }

    return h;
}

static const char *CN_Find(cntable_t *table, const char *s)
{
    cnhash_t h = CN_Hash(s);
    int lo = 0, hi = table->numentries - 1;

    while(lo <= hi)
    {
        int mid = (lo + hi) / 2;
        cnentry_t *e = &table->entries[mid];
        cnhash_t   k = ((cnhash_t)e->hashhi << 32) | e->hashlo;

        if(k == h)
            return (const char *)table + e->target;
        if(k < h)
            lo = mid + 1;
        else
            hi = mid - 1;
    }

    return NULL;
}

boolean CN_Has(const char *s)
{
    if(!s)
        return false;
    for(; *s; s++)
    {
        if(*s & 0x80)
            return true;
    }
    return false;
}

const char *CN_T(const char *s)
{
    const char *t;

    if(!cn_enabled || !s || !*s || CN_Has(s))
        return s;

    return (t = CN_Find(cn_strings, s)) ? t : s;
}

const char *CN_FindSubtitle(const char *voice)
{
    return cn_enabled ? CN_Find(cn_subs, voice) : NULL;
}

//=============================================================================
//
// 排版
//

static unsigned int CN_NextChar(const char **p)
{
    const byte *s = (const byte *)*p;
    unsigned int c = *s++;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;

    if(n)
    {
        c &= 0x3F >> n;
        while(n-- && (*s & 0xC0) == 0x80)
            c = (c << 6) | (*s++ & 0x3F);
    }
    *p = (const char *)s;

    return c;
}

static cnglyph_t *CN_Glyph(cnfont_t *font, unsigned int code)
{
    int lo = 0, hi = font->numglyphs - 1;

    while(lo <= hi)
    {
        int mid = (lo + hi) / 2;

        if(font->glyphs[mid].code == code)
            return &font->glyphs[mid];
        if(font->glyphs[mid].code < code)
            lo = mid + 1;
        else
            hi = mid - 1;
    }

    return code != '?' ? CN_Glyph(font, '?') : NULL;
}

static int CN_Advance(cnfont_t *font, unsigned int code)
{
    cnglyph_t *g = CN_Glyph(font, code == '_' ? ' ' : code);
    return g ? g->advance : 0;
}

// 不能出现在行首的标点
static boolean CN_NoStart(unsigned int c)
{
    switch(c)
    {
    case 0xFF0C: case 0x3002: case 0xFF01: case 0xFF1F: case 0xFF1B: case 0xFF1A:
    case 0x3001: case 0xFF09: case 0x300D: case 0x300F: case 0x300B: case 0x201D:
    case 0x2019: case 0x2026: case 0x2014: case 0x00B7: case '%': case ',':
    case '.': case '!': case '?': case ')': case ':': case ';':
        return true;
    default:
        return false;
    }
}

// 不能出现在行尾的标点
static boolean CN_NoEnd(unsigned int c)
{
    return c == 0xFF08 || c == 0x300C || c == 0x300E || c == 0x300A ||
           c == 0x201C || c == 0x2018 || c == '(';
}

static boolean CN_IsWord(unsigned int c)
{
    return c < 0x80 && c != ' ' && c != '\n';
}

int CN_LineHeight(cnstyle_t style)
{
    return styles[style].lineheight;
}

int CN_LineBreak(const char *s, cnstyle_t style, int maxwidth, int *next)
{
    cnfont_t    *font = cn_fonts[styles[style].font];
    const char  *p = s, *lastbreak = NULL;
    unsigned int prev = 0;
    int          width = 0, limit = maxwidth * CN_SCALE;

    while(*p)
    {
        const char  *start = p;
        unsigned int c = CN_NextChar(&p);

        if(c == '\n')
        {
            *next = p - s;
            return start - s;
        }

        // prev 与 c 之间能不能断行
        if(prev && !CN_NoStart(c) && !CN_NoEnd(prev) &&
           !(CN_IsWord(prev) && CN_IsWord(c)) && c != ' ')
            lastbreak = start;

        width += CN_Advance(font, c);
        if(maxwidth > 0 && width > limit && prev && c != ' ')
        {
            const char *brk = lastbreak ? lastbreak : start;
            const char *end = brk;

            while(end > s && end[-1] == ' ')
                end--;
            *next = brk - s;
            return end - s;
        }
        prev = c;
    }

    *next = p - s;
    return p - s;
}

static int CN_SpanWidth(const char *s, int len, cnfont_t *font)
{
    const char *end = s + len;
    int width = 0;

    while(s < end)
        width += CN_Advance(font, CN_NextChar(&s));

    return width;
}

static const char *CN_SkipSpaces(const char *s)
{
    while(*s == ' ')
        s++;
    return s;
}

int CN_Width(const char *s, cnstyle_t style)
{
    cnfont_t *font = cn_fonts[styles[style].font];
    int widest = 0;

    while(*s)
    {
        int next, len, w;

        s   = CN_SkipSpaces(s);
        len = CN_LineBreak(s, style, 0, &next);
        w   = CN_SpanWidth(s, len, font);
        if(w > widest)
            widest = w;
        s += next;
    }

    return (widest + CN_SCALE - 1) / CN_SCALE;
}

int CN_WrappedLines(const char *s, cnstyle_t style, int maxwidth)
{
    int lines = 0;

    while(*s)
    {
        int next;

        s = CN_SkipSpaces(s);
        CN_LineBreak(s, style, maxwidth, &next);
        s += next;
        lines++;
    }

    return lines ? lines : 1;
}

//=============================================================================
//
// 文字层
//

static byte CN_Gamma(int c)
{
    return gammatable[usegamma >= 0 && usegamma < 5 ? usegamma : 0][c];
}

static void CN_Blend(unsigned int *dst, const byte *rgb, int a)
{
    unsigned int d = *dst;
    int ia = 255 - a;
    unsigned int r = (rgb[0] * a + (d & 0xff) * ia) / 255;
    unsigned int g = (rgb[1] * a + ((d >> 8) & 0xff) * ia) / 255;
    unsigned int b = (rgb[2] * a + ((d >> 16) & 0xff) * ia) / 255;
    unsigned int al = a + ((d >> 24) * ia) / 255;

    *dst = r | (g << 8) | (b << 16) | (al << 24);
}

static void CN_Shade(byte *out, const byte *top, const byte *bottom, int pos, int range)
{
    int i;

    if(pos < 0)
        pos = 0;
    if(pos > range)
        pos = range;
    for(i = 0; i < 3; i++)
        out[i] = CN_Gamma(top[i] + (bottom[i] - top[i]) * pos / range);
}

// 取第 plane 层在 pos 行（相对字身顶端）的颜色
static void CN_RowColor(byte *out, const cnstyledef_t *def, int plane, int pos, int em)
{
    if(def->steps)
    {
        const byte (*ramp)[3] = plane == 0 ? def->fill : plane == 1 ? def->edge : NULL;
        int i = pos < 0 ? 0 : pos * def->steps / em;

        if(i >= def->steps)
            i = def->steps - 1;
        CN_Shade(out, ramp ? ramp[i] : def->outer, def->outer, 0, 1);
    }
    else if(plane == 0)
        CN_Shade(out, def->top, def->bottom, pos, em);
    else if(plane == 1)
        CN_Shade(out, def->edgetop, def->edgebottom, pos, em);
    else
        CN_Shade(out, def->outer, def->outer, 0, 1);
}

// 按层序号画一行：先画完整行的描边，再画笔画，相邻的字不会互相压住
static void CN_DrawSpan(int lx, int ly, const char *s, int len,
                        const cnstyledef_t *def)
{
    cnfont_t   *font = cn_fonts[def->font];
    const char *end = s + len;
    int         plane;

    for(plane = def->noedge ? 0 : font->planes - 1; plane >= 0; plane--)
    {
        const char *p = s;
        int         x = lx;

        while(p < end)
        {
            unsigned int code = CN_NextChar(&p);
            cnglyph_t   *g = CN_Glyph(font, code == '_' ? ' ' : code);
            const byte  *src;
            int          i, j;

            if(!g)
                continue;

            src = (const byte *)font + g->data + plane * g->w * g->h;
            for(j = 0; j < g->h; j++, src += g->w)
            {
                int  y = ly + g->yoff + j;
                byte rgb[3];

                if(y < 0 || y >= CN_LAYER_H)
                    continue;

                CN_RowColor(rgb, def, plane, y - ly, font->em);

                if(y < cn_dirty1)
                    cn_dirty1 = y;
                if(y >= cn_dirty2)
                    cn_dirty2 = y + 1;

                for(i = 0; i < g->w; i++)
                {
                    int px = x + g->xoff + i;

                    if(src[i] && px >= 0 && px < CN_LAYER_W)
                        CN_Blend(&cn_layer[y * CN_LAYER_W + px], rgb, src[i]);
                }
            }
            x += g->advance;
        }
    }
}

static int CN_DrawAligned(int x, int y, const char *s, cnstyle_t style,
                          int maxwidth, boolean centered)
{
    const cnstyledef_t *def = &styles[style];
    cnfont_t *font = cn_fonts[def->font];
    // 让中文字身的中线与原版字符的中线重合
    int ofs = (def->origheight * CN_SCALE - font->em) / 2;
    int lasty = y;

    while(*s)
    {
        int next, len, lx = x * CN_SCALE;

        s   = CN_SkipSpaces(s);
        len = CN_LineBreak(s, style, maxwidth, &next);
        if(centered)
            lx -= CN_SpanWidth(s, len, font) / (2 * CN_SCALE) * CN_SCALE; // 对齐原版像素
        CN_DrawSpan(lx, y * CN_SCALE + ofs, s, len, def);
        s += next;
        lasty = y;
        y += def->lineheight;
    }

    return lasty;
}

int CN_Draw(int x, int y, const char *s, cnstyle_t style, int maxwidth)
{
    return CN_DrawAligned(x, y, s, style, maxwidth, false);
}

void CN_DrawCentered(int cx, int y, const char *s, cnstyle_t style, int maxwidth)
{
    CN_DrawAligned(cx, y, s, style, maxwidth, true);
}

void CN_Fill(int x, int y, int w, int h, int r, int g, int b)
{
    unsigned int color = CN_Gamma(r) | (CN_Gamma(g) << 8) | (CN_Gamma(b) << 16) | 0xff000000u;
    int x1 = x * CN_SCALE, x2 = (x + w) * CN_SCALE;
    int y1 = y * CN_SCALE, y2 = (y + h) * CN_SCALE;

    if(x1 < 0 || y1 < 0 || x2 > CN_LAYER_W || y2 > CN_LAYER_H || x1 >= x2 || y1 >= y2)
        return;
    if(y1 < cn_dirty1)
        cn_dirty1 = y1;
    if(y2 > cn_dirty2)
        cn_dirty2 = y2;

    for(; y1 < y2; y1++)
    {
        for(x = x1; x < x2; x++)
            cn_layer[y1 * CN_LAYER_W + x] = color;
    }
}

void CN_CoverBlock(int x, int y, int w, int h)
{
    int x1 = x * CN_SCALE, x2 = (x + w) * CN_SCALE;
    int y1 = y * CN_SCALE, y2 = (y + h) * CN_SCALE;

    if(x1 < 0)
        x1 = 0;
    if(x2 > CN_LAYER_W)
        x2 = CN_LAYER_W;
    if(y1 < cn_dirty1)
        y1 = cn_dirty1;
    if(y2 > cn_dirty2)
        y2 = cn_dirty2;
    if(x1 >= x2)
        return;

    for(; y1 < y2; y1++)
        memset(&cn_layer[y1 * CN_LAYER_W + x1], 0, (x2 - x1) * sizeof(*cn_layer));
}

void CN_CoverPatch(int x, int y, patch_t *patch)
{
    int col, w = SHORT(patch->width);

    // 绝大多数时候文字层是空的，或者图块不在文字附近
    if(cn_dirty1 >= cn_dirty2 || y * CN_SCALE >= cn_dirty2 ||
       (y + SHORT(patch->height)) * CN_SCALE <= cn_dirty1)
        return;

    for(col = 0; col < w; col++)
    {
        column_t *column;

        if(x + col < 0 || x + col >= 320)
            continue;

        column = (column_t *)((byte *)patch + LONG(patch->columnofs[col]));
        while(column->topdelta != 0xff)
        {
            CN_CoverBlock(x + col, y + column->topdelta, 1, column->length);
            column = (column_t *)((byte *)column + column->length + 4);
        }
    }
}

unsigned int *CN_LayerPixels(int *y1, int *y2)
{
    if(cn_dirty1 >= cn_dirty2)
        return NULL;

    *y1 = cn_dirty1;
    *y2 = cn_dirty2;
    return cn_layer;
}

void CN_LayerClear(void)
{
    if(cn_dirty1 < cn_dirty2)
    {
        memset(&cn_layer[cn_dirty1 * CN_LAYER_W], 0,
               (cn_dirty2 - cn_dirty1) * CN_LAYER_W * sizeof(*cn_layer));
    }
    cn_dirty1 = CN_LAYER_H;
    cn_dirty2 = 0;
}
