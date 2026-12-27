// 离线排版测试：直接编译引擎里的 cn_text.c 和 cn_popup.c，不启动游戏。
// 从标准输入逐行读取命令，字段用制表符分隔：
//   W 样式 最大宽度 文本          输出“宽度 行数”
//   T 原文                        输出译文
//   D 样式 x y 最大宽度 文本      画到文字层
//   C 样式 x y 最大宽度 文本      居中画到文字层
//   P                             画状态弹窗标签
//   S 文件名                      保存文字层（RGBA），并清空
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cn_text.h"

int usegamma = 0;

static char line[8192];

static char *Field(char **p)
{
    char *s = *p, *t = strchr(s, '\t');

    if(t)
    {
        *t = '\0';
        *p = t + 1;
    }
    else
        *p = s + strlen(s);
    return s;
}

static void Unescape(char *s)
{
    char *d = s;

    for(; *s; s++)
    {
        if(s[0] == '\\' && s[1] == 'n')
        {
            *d++ = '\n';
            s++;
        }
        else
            *d++ = *s;
    }
    *d = '\0';
}

int main(void)
{
    static unsigned int blank[CN_LAYER_W];

    CN_Init();
    if(!CN_Enabled())
    {
        fprintf(stderr, "strife-cn.wad 读取失败\n");
        return 1;
    }

    while(fgets(line, sizeof(line), stdin))
    {
        char *p = line, *cmd;

        line[strcspn(line, "\r\n")] = '\0';
        cmd = Field(&p);

        if(*cmd == 'W')
        {
            int style = atoi(Field(&p)), width = atoi(Field(&p));
            Unescape(p);
            printf("%d %d\n", CN_Width(p, style), CN_WrappedLines(p, style, width));
        }
        else if(*cmd == 'T')
        {
            const char *s;
            Unescape(p);
            for(s = CN_T(p); *s; s++)
            {
                if(*s == '\n')
                    fputs("\\n", stdout);
                else
                    putchar(*s);
            }
            putchar('\n');
        }
        else if(*cmd == 'D' || *cmd == 'C')
        {
            int style = atoi(Field(&p)), x = atoi(Field(&p)), y = atoi(Field(&p));
            int width = atoi(Field(&p));
            Unescape(p);
            if(*cmd == 'D')
                CN_Draw(x, y, CN_T(p), style, width);
            else
                CN_DrawCentered(x, y, CN_T(p), style, width);
        }
        else if(*cmd == 'P')
            CN_DrawPopupLabels();
        else if(*cmd == 'S')
        {
            FILE *f = fopen(p, "wb");
            int   y, y1, y2;
            unsigned int *px = CN_LayerPixels(&y1, &y2);

            if(!f)
                return 1;
            for(y = 0; y < CN_LAYER_H; y++)
                fwrite(px && y >= y1 && y < y2 ? px + y * CN_LAYER_W : blank, 4, CN_LAYER_W, f);
            fclose(f);
            CN_LayerClear();
        }
    }

    return 0;
}
