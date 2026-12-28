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
//    只有配音、没有文字的场合显示中文字幕：开场与结局幻灯片、无线电通话
//

#include <string.h>

#include "cn_text.h"
#include "doomstat.h"
#include "i_timer.h"
#include "i_video.h"
#include "m_misc.h"
#include "p_dialog.h"
#include "w_wad.h"
#include "z_zone.h"

// 译文用 | 分屏，每屏按字数占比分配配音时长
#define SUB_MARGIN  24
#define SUB_TAIL    500     // 配音结束后多停留的毫秒数

static const char *sub_text;
static int         sub_start;
static int         sub_length;

void CN_StartSubtitle(const char *voice)
{
    int lumpnum;
    char name[9];

    CN_StopSubtitle();

    if(!voice || !CN_Enabled())
        return;

    M_StringCopy(name, voice, sizeof(name));
    if(!(sub_text = CN_FindSubtitle(name)))
        return;

    // DMX 音频头：格式、采样率、采样数
    sub_length = 0;
    if((lumpnum = W_CheckNumForName(name)) >= 0 && W_LumpLength(lumpnum) > 8)
    {
        byte *data = W_CacheLumpNum(lumpnum, PU_CACHE);
        int rate   = data[2] | (data[3] << 8);
        int count  = data[4] | (data[5] << 8) | (data[6] << 16) | (data[7] << 24);

        if(rate > 0 && count > 0 && count <= W_LumpLength(lumpnum))
            sub_length = (int)(count * 1000.0 / rate);
    }
    if(sub_length < 1500)
        sub_length = 1500 + 60 * (int)strlen(sub_text);

    sub_start = I_GetTimeMS();
}

void CN_StopSubtitle(void)
{
    sub_text = NULL;
}

void CN_DrawSubtitle(void)
{
    char        page[512];
    const char *p, *end;
    int         elapsed, total, pos, lines, bottom, len, width;

    if(!sub_text || !dialogshowtext || menuactive)
        return;

    elapsed = I_GetTimeMS() - sub_start;
    if(elapsed < 0 || elapsed > sub_length + SUB_TAIL)
    {
        CN_StopSubtitle();
        return;
    }

    total = (int)strlen(sub_text);
    pos   = elapsed >= sub_length ? total : (int)((double)elapsed * total / sub_length);

    for(p = sub_text; (end = strchr(p, '|')) != NULL && end - sub_text < pos; p = end + 1)
        ;

    len = end ? (int)(end - p) : (int)strlen(p);
    if(len >= (int)sizeof(page))
        len = sizeof(page) - 1;
    memcpy(page, p, len);
    page[len] = '\0';

    width  = SCREENWIDTH - 2 * SUB_MARGIN;
    lines  = CN_WrappedLines(page, CN_SUBTITLE, width);

    // 行数不变的前提下收窄，让各行长度接近，避免末行只剩一两个字
    while(lines > 1 && width > 80 && CN_WrappedLines(page, CN_SUBTITLE, width - 4) == lines)
        width -= 4;

    bottom = gamestate == GS_LEVEL ? 160 : 194;
    CN_DrawCentered(SCREENWIDTH / 2, bottom - lines * CN_LineHeight(CN_SUBTITLE),
                    page, CN_SUBTITLE, width);
}
