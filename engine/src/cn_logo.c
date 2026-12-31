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
//    标题画面和主菜单的中文 LOGO。strife-cn.wad 的 CNLOGO 只存新画的像素，
//    第一次读原图时在内存里擦掉英文 LOGO，再放上中文。格式见 tools/logo.py。
//

#include <stdlib.h>
#include <string.h>

#include "cn_text.h"
#include "deh_str.h"
#include "i_swap.h"
#include "i_system.h"
#include "w_wad.h"
#include "z_zone.h"

typedef struct
{
    char  name[8];
    short x, y, w, h;       // x 从图中线算起，单位是原版像素
    short mode, numareas;
    int   areaofs;
    int   pixelofs;
} cnlogo_t;

typedef struct
{
    char     magic[4];
    int      numlogos;
    cnlogo_t logos[1];
} cnlogos_t;

#define MODE_CLEAR  1
#define MAXLOGOS    8       // SVE.wad 和 strife1.wad 里有几张同名的图

static int CN_NearestColor(const byte *pal, const byte *rgb)
{
    int i, best = 0, bestdist = 0x7fffffff;

    for(i = 0; i < 256; i++)
    {
        int r = pal[i * 3] - rgb[0], g = pal[i * 3 + 1] - rgb[1], b = pal[i * 3 + 2] - rgb[2];
        int dist = 30 * r * r + 59 * g * g + 11 * b * b;

        if(dist < bestdist)
        {
            bestdist = dist;
            best = i;
        }
    }

    return best;
}

// 把图块展开成每像素一个 short，-1 是透明
static void CN_ReadPatch(const byte *patch, short *px, int w, int h)
{
    int x, i;

    for(i = 0; i < w * h; i++)
        px[i] = -1;

    for(x = 0; x < w; x++)
    {
        const byte *p = patch + LONG(((const patch_t *)patch)->columnofs[x]);

        for(; *p != 0xff; p += p[1] + 4)
        {
            for(i = 0; i < p[1] && p[0] + i < h; i++)
                px[(p[0] + i) * w + x] = p[3 + i];
        }
    }
}

static byte *CN_WritePatch(const patch_t *src, const short *px, int w, int h)
{
    // 最坏情况是每隔一个像素断开一次
    byte    *out = malloc(8 + w * 4 + w * (h * 5 + 8));
    patch_t *head = (patch_t *)out;
    byte    *p;
    int      x, y;

    if(!out)
        return NULL;

    memcpy(out, src, 8);
    p = out + 8 + w * 4;

    for(x = 0; x < w; x++)
    {
        head->columnofs[x] = LONG((int)(p - out));

        for(y = 0; y < h;)
        {
            byte *post = p;
            int   n = 0;

            if(px[y * w + x] < 0)
            {
                y++;
                continue;
            }

            post[0] = y;
            post[2] = 0;
            for(; y < h && n < 128 && px[y * w + x] >= 0; y++, n++)
                post[3 + n] = px[y * w + x];
            post[1] = n;
            post[3 + n] = 0;
            p += n + 4;
        }
        *p++ = 0xff;
    }

    return out;
}

static void *CN_MakeLogo(const cnlogos_t *file, const cnlogo_t *logo, int lumpnum)
{
    const short *area = (const short *)((const byte *)file + logo->areaofs);
    const byte  *rgba = (const byte *)file + logo->pixelofs;
    byte  *src = malloc(W_LumpLength(lumpnum)), *pal, *out = NULL;
    short *px = NULL;
    int    w, h, x, y, i;

    if(!src)
        return NULL;

    W_ReadLump(lumpnum, src);
    w = SHORT(((patch_t *)src)->width);
    h = SHORT(((patch_t *)src)->height);

    if(w / 2 + logo->x >= 0 && w / 2 + logo->x + logo->w <= w && logo->y + logo->h <= h && h < 255 &&
       (px = malloc(w * h * sizeof(*px))) != NULL)
    {
        CN_ReadPatch(src, px, w, h);

        if(logo->mode == MODE_CLEAR)
        {
            for(i = 0; i < w * h; i++)
                px[i] = -1;
        }

        for(i = 0; i < logo->numareas; i++, area += 4)
        {
            short bg = px[2 * w + w / 2];

            for(y = area[1]; y < area[1] + area[3] && y < h; y++)
            {
                for(x = w / 2 + area[0]; x < w / 2 + area[0] + area[2]; x++)
                {
                    if(x >= 0 && x < w)
                        px[y * w + x] = bg;
                }
            }
        }

        pal = W_CacheLumpName(DEH_String("PLAYPAL"), PU_CACHE);
        for(y = 0; y < logo->h; y++)
        {
            for(x = 0; x < logo->w; x++, rgba += 4)
            {
                if(rgba[3])
                    px[(logo->y + y) * w + w / 2 + logo->x + x] = CN_NearestColor(pal, rgba);
            }
        }

        out = CN_WritePatch((patch_t *)src, px, w, h);
        free(px);
    }

    free(src);
    return out;
}

//
// 由 W_CacheLumpNum 调用。返回 NULL 表示照常读原图。
//
void *CN_LogoLump(int lumpnum)
{
    static struct { int lump; void *data; } made[MAXLOGOS];
    static int nummade;
    const char      *name = lumpinfo[lumpnum].name;
    const cnlogos_t *file;
    int i;

    if((name[0] != 'T' && name[0] != 'M') || !CN_Enabled())
        return NULL;
    if(strncasecmp(name, "TITLEPIC", 8) && strncasecmp(name, "M_STRIFE", 8))
        return NULL;

    for(i = 0; i < nummade; i++)
    {
        if(made[i].lump == lumpnum)
            return made[i].data;
    }

    if(nummade == MAXLOGOS || !(file = CN_GetLump("CNLOGO")))
        return NULL;

    made[nummade].lump = lumpnum;
    for(i = 0; i < file->numlogos; i++)
    {
        if(!strncasecmp(file->logos[i].name, name, 8))
            made[nummade].data = CN_MakeLogo(file, &file->logos[i], lumpnum);
    }

    return made[nummade++].data;
}
