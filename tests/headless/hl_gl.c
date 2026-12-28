// 无头测试：读取 OpenGL 画面。单独成文件，避免 windows.h 与引擎的类型冲突。
#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>

void HL_ReadGL(unsigned char *rgb, int w, int h)
{
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
}

// 崩溃时记下出错位置和栈上的返回地址，换算成 strife-ve.map 里的地址
static LONG WINAPI Crashed(EXCEPTION_POINTERS *e)
{
    BYTE  *base = (BYTE *)GetModuleHandle(NULL);
    DWORD  size = ((IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfCode;
    DWORD *sp = (DWORD *)e->ContextRecord->Esp;
    FILE  *f = fopen("error.txt", "a");
    int    i, n;

    if(f)
    {
        fprintf(f, "CRASH %08lx 读写 %08lx\n%08lx\n", e->ExceptionRecord->ExceptionCode,
                e->ExceptionRecord->ExceptionInformation[1],
                (DWORD)e->ExceptionRecord->ExceptionAddress - (DWORD)base + 0x400000);
        for(i = n = 0; i < 1024 && n < 40; i++)
            if(sp[i] > (DWORD)base + 0x1000 && sp[i] < (DWORD)base + 0x1000 + size)
            {
                fprintf(f, "%08lx\n", sp[i] - (DWORD)base + 0x400000);
                n++;
            }
        fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void HL_NoCrashDialog(void)
{
    SetUnhandledExceptionFilter(Crashed);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
}
