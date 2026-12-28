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
//    状态弹窗。英文标签画在 INVPOP/INVPBAK 等图块里，这里在内存中擦掉它们，
//    再用文字层写上中文；发布包不含任何改过的原版图片。
//

#include <stdlib.h>
#include <string.h>

#include "cn_text.h"
#include "i_swap.h"

#define POP_Y   56      // 弹窗在屏幕上的 y
#define POP_X   3       // 前景图块的 leftoffset，加上标签区域左侧 1 像素的空白
#define BAK_X   15      // 背景图块相对前景图块的偏移

static const struct
{
    int x, y, w, h;     // 前景图块里的标签区域
    const char *key;
    cnstyle_t style;
} labels[] =
{
    {  21,  8, 53, 10, "STATUS:WEAPONS",   CN_LABELHEAD },
    { 103,  8, 35, 10, "STATUS:AMMO",      CN_LABELHEAD },
    { 107, 19, 57,  7, "STATUS:BULLETS",   CN_LABEL },
    { 107, 27, 40,  7, "STATUS:BOLTS",     CN_LABEL },
    { 108, 35, 56,  7, "STATUS:POISON",    CN_LABELDIM },
    { 108, 43, 56,  7, "STATUS:ELECTRIC",  CN_LABELDIM },
    { 107, 51, 58,  7, "STATUS:GRENADES",  CN_LABEL },
    { 108, 59, 60,  7, "STATUS:EXPLOSIVE", CN_LABELDIM },
    { 108, 67, 60,  7, "STATUS:PHOSPHOR",  CN_LABELDIM },
    { 107, 75, 57,  7, "STATUS:MISSILES",  CN_LABEL },
    { 107, 83, 50,  7, "STATUS:CELLS",     CN_LABEL },
    { 242,  8, 34, 10, "STATUS:STATS",     CN_LABELHEAD },
    { 242, 19, 56,  7, "STATUS:ACCURACY",  CN_LABEL },
    { 242, 43, 47,  7, "STATUS:STAMINA",   CN_LABEL },
    { 242, 64, 29, 10, "STATUS:KEYS",      CN_LABELHEAD },
    { 275, 64, 23, 10, "STATUS:COM",       CN_LABELHEAD },
};

#define NUMLABELS (sizeof(labels) / sizeof(*labels))

//
// 返回去掉英文标签的副本。fill 为真时用标签上方的像素填补（半透明背景），否则改成透明。
//
patch_t *CN_ErasePopupLabels(patch_t *src, boolean fill)
{
    int   w = SHORT(src->width), h = SHORT(src->height);
    int   dx = fill ? BAK_X : 0;
    int   x, y, k;
    size_t i;
    byte *pixels, *mask, *out, *p;

    if(!CN_Enabled() || !CN_Has(CN_T(labels[0].key)) || h > 254)
        return src;

    pixels = calloc(w * h, 2);
    out    = malloc(8 + w * 4 + w * (h * 3 + 8));
    if(!pixels || !out)
    {
        free(pixels);
        free(out);
        return src;
    }
    mask = pixels + w * h;

    for(x = 0; x < w; x++)
    {
        column_t *column = (column_t *)((byte *)src + LONG(src->columnofs[x]));

        while(column->topdelta != 0xff)
        {
            for(k = 0; k < column->length && column->topdelta + k < h; k++)
            {
                pixels[(column->topdelta + k) * w + x] = ((byte *)column)[3 + k];
                mask[(column->topdelta + k) * w + x] = 1;
            }
            column = (column_t *)((byte *)column + column->length + 4);
        }
    }

    for(i = 0; i < NUMLABELS; i++)
    {
        int x1 = labels[i].x - dx - (fill ? 1 : 0);
        int x2 = labels[i].x - dx + labels[i].w + (fill ? 1 : 0);

        for(y = labels[i].y; y < labels[i].y + labels[i].h && y < h; y++)
        {
            for(x = x1; x < x2 && x < w; x++)
            {
                if(x < 0)
                    continue;
                if(!fill)
                    mask[y * w + x] = 0;
                else
                    pixels[y * w + x] = pixels[(labels[i].y - 1) * w + x];
            }
        }
    }

    // 重新编码
    memcpy(out, src, 8);
    p = out + 8 + w * 4;
    for(x = 0; x < w; x++)
    {
        ((patch_t *)out)->columnofs[x] = LONG((int)(p - out));
        for(y = 0; y < h; )
        {
            int len;

            if(!mask[y * w + x])
            {
                y++;
                continue;
            }
            for(len = 1; y + len < h && mask[(y + len) * w + x]; len++)
                ;
            *p++ = y;
            *p++ = len;
            *p++ = pixels[y * w + x];
            for(k = 0; k < len; k++)
                *p++ = pixels[(y + k) * w + x];
            *p++ = pixels[(y + len - 1) * w + x];
            y += len;
        }
        *p++ = 0xff;
    }
    free(pixels);

    return (patch_t *)out;
}

void CN_DrawPopupLabels(void)
{
    size_t i;

    if(!CN_Enabled() || !CN_Has(CN_T(labels[0].key)))
        return;

    for(i = 0; i < NUMLABELS; i++)
    {
        const char *text = CN_T(labels[i].key);
        int x = labels[i].x + POP_X, y = POP_Y + labels[i].y;

        // 标题下面有一条与文字等宽的线
        if(labels[i].style == CN_LABELHEAD)
            CN_Fill(x, y + 8, CN_Width(text, CN_LABELHEAD) - 1, 1, 23, 79, 11);
        CN_Draw(x, y, text, labels[i].style, 0);
    }
}
