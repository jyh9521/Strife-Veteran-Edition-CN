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
//    场景贴图上的中文招牌（OpenGL 渲染）。strife-cn.wad 的 CNSIGNS 只存新画的字，
//    上传贴图时把原图放大，擦掉英文，再叠上中文。格式见 tools/signs.py。
//

#include <stdlib.h>
#include <string.h>

#include "cn_text.h"
#include "opengl/rb_main.h"
#include "opengl/rb_data.h"
#include "opengl/rb_texture.h"

typedef struct
{
    char           name[8];
    unsigned short x, y, w, h;  // 叠加图的位置和大小，单位是原版像素
    int            numerase;
    int            eraseofs;
    int            pixelofs;
} cnsign_t;

typedef struct
{
    char     magic[4];
    int      numsigns;
    int      scale;
    cnsign_t signs[1];
} cnsigns_t;

// 填补方式，对应 tools/signs.py 的 UPDOWN 和 BELOW
#define ERASE_UPDOWN    1
#define ERASE_CLONE     256     // 起，低字节是 dx + 128，高字节是 dy + 128

static const cnsign_t *CN_FindSign(const cnsigns_t *file, const char *name)
{
    int i;

    for(i = 0; i < file->numsigns; i++)
    {
        if(!strncmp(file->signs[i].name, name, 8))
            return &file->signs[i];
    }

    return NULL;
}

//
// 代替 RB_UploadTexture。data 是原版大小的 RGBA；bright 表示这是亮度图，只保留发光的颜色。
// 贴图坐标按 rbTexture 记录的尺寸计算，所以上传放大的图之后要把尺寸改回来。
//
void CN_UploadSign(const char *name, rbTexture_t *rbTexture, byte *data, byte *paldata,
                   const int translation, boolean bright)
{
    const cnsigns_t *file = CN_Enabled() ? CN_GetLump("CNSIGNS") : NULL;
    const cnsign_t  *sign = file ? CN_FindSign(file, name) : NULL;
    const unsigned short *rect;
    const byte *overlay;
    unsigned int *src = (unsigned int *)data, *out;
    int w = rbTexture->width, h = rbTexture->height;
    int k, x, y, i;

    if(!sign || sign->x + sign->w > w || sign->y + sign->h > h ||
       !(out = malloc(w * h * file->scale * file->scale * 4)))
    {
        RB_UploadTexture(rbTexture, data, TC_REPEAT, TF_NEAREST);
        return;
    }

    k = file->scale;
    rect = (const unsigned short *)((const byte *)file + sign->eraseofs);
    overlay = (const byte *)file + sign->pixelofs;

    for(y = 0; y < h * k; y++)
    {
        for(x = 0; x < w * k; x++)
            out[y * w * k + x] = src[y / k * w + x / k];
    }

    // 用同一列上方或下方的像素，或别处的一块像素盖住英文
    for(i = 0; i < sign->numerase; i++, rect += 5)
    {
        for(y = 0; y < rect[3] * k; y++)
        {
            boolean up = rect[4] == ERASE_UPDOWN && y / k < rect[3] / 2;
            int     from = up ? rect[1] - 1 : rect[1] + rect[3];

            int     dx = 0;

            if(rect[4] >= ERASE_CLONE)
            {
                from = rect[1] + y / k + (rect[4] >> 8) - 128;
                dx = (rect[4] & 255) - 128;
            }

            for(x = rect[0] * k; x < (rect[0] + rect[2]) * k; x++)
                out[(rect[1] * k + y) * w * k + x] = src[from * w + x / k + dx];
        }
    }

    for(y = 0; y < sign->h * k; y++)
    {
        for(x = 0; x < sign->w * k; x++)
        {
            byte  p = *overlay++;
            byte *dest = (byte *)&out[(sign->y * k + y) * w * k + sign->x * k + x];

            if(!p)
                continue;
            if(bright && p < 224)
            {
                memset(dest, 0, 4);
                continue;
            }
            RB_GetPaletteRGB(dest, paldata, p, translation);
            dest[3] = 0xff;
        }
    }

    rbTexture->width = w * k;
    rbTexture->height = h * k;
    RB_UploadTexture(rbTexture, (byte *)out, TC_REPEAT, TF_NEAREST);
    rbTexture->width = w;
    rbTexture->height = h;
    free(out);
}
