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

#ifndef __CN_TEXT_H__
#define __CN_TEXT_H__

#include "doomtype.h"
#include "v_patch.h"

// 文字层相对 320x200 的放大倍数
#define CN_SCALE    5
#define CN_LAYER_W  (320 * CN_SCALE)
#define CN_LAYER_H  (200 * CN_SCALE)

typedef enum
{
    CN_WHITE,       // hu_font（对话、菜单小字）
    CN_YELLOW,      // yfont
    CN_YELLOWDARK,  // ffont（带深色描边）
    CN_BIG,         // bigfont
    CN_SUBTITLE,    // 过场字幕
    CN_LABEL,       // 状态弹窗：有弹药图标的条目
    CN_LABELDIM,    // 状态弹窗：次级条目
    CN_LABELHEAD,   // 状态弹窗：绿色标题
    CN_HELPHEAD,    // 帮助页：红色分类名
    CN_HELPKEY,     // 帮助页：正文和“键盘”
    CN_HELPMOUSE,   // 帮助页：“鼠标”
    CN_HELPPAD,     // 帮助页：“手柄”
    CN_NUMSTYLES
} cnstyle_t;

// 读取 strife-cn.wad；文件不存在时一切保持英文原样
void CN_Init(void);
boolean CN_Enabled(void);

// strife-cn.wad 里的数据块，没有就返回 NULL
const void *CN_GetLump(const char *name);

// 按原文查译文，查不到就返回传入的指针
const char *CN_T(const char *s);

// 字符串里有没有非 ASCII 字符
boolean CN_Has(const char *s);

// 尺寸都以 320x200 坐标为单位
int  CN_LineHeight(cnstyle_t style);
int  CN_Width(const char *s, cnstyle_t style);
int  CN_WrappedLines(const char *s, cnstyle_t style, int maxwidth);

// 取出一行能放下的字节数；maxwidth <= 0 表示只在 \n 处换行
int  CN_LineBreak(const char *s, cnstyle_t style, int maxwidth, int *next);

// 返回最后一行的 y
int  CN_Draw(int x, int y, const char *s, cnstyle_t style, int maxwidth);
void CN_DrawCentered(int cx, int y, const char *s, cnstyle_t style, int maxwidth);

// 在文字层上画一个色块
void CN_Fill(int x, int y, int w, int h, int r, int g, int b);

// 后画的原版图块要盖住先画的文字
void CN_CoverPatch(int x, int y, patch_t *patch);
void CN_CoverBlock(int x, int y, int w, int h);

// 文字层（预乘 alpha 的 RGBA）。没有内容时返回 NULL
unsigned int *CN_LayerPixels(int *y1, int *y2);
void CN_LayerClear(void);

// 标题和主菜单的中文 LOGO，没有替换时返回 NULL
void *CN_LogoLump(int lumpnum);

// 状态弹窗
patch_t *CN_ErasePopupLabels(patch_t *src, boolean fill);
void CN_DrawPopupLabels(void);

// 过场字幕
const char *CN_FindSubtitle(const char *voice);
void CN_StartSubtitle(const char *voice);
void CN_StopSubtitle(void);
void CN_DrawSubtitle(void);

#endif
