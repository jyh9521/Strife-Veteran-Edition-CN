// 安装器界面。画面按 1920x1200 的画布设计，窗口默认是一半大小，随系统缩放比例放大。
#include "core.h"
#include "payload.h"
#include "resource.h"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <map>

using namespace Gdiplus;

static const int CANVAS_W = 1920, CANVAS_H = 1200;
static const UINT WM_PROGRESS = WM_APP + 1, WM_FINISHED = WM_APP + 2;

enum { B_MAIN, B_RESTORE, B_FOLDER, B_QUIT, B_BLOG, B_BILI, B_MIN, B_CLOSE, NUM_BUTTONS };
static const int NUM_MENU = 4;

struct Button
{
    const wchar_t *image;
    Rect           rect;
    bool           enabled;
};

static HINSTANCE g_inst;
static HWND      g_wnd;
static Button    g_buttons[NUM_BUTTONS];
static std::map<std::wstring, Image *> g_images;
static Bitmap   *g_back;            // 缩放到窗口大小的背景
static PrivateFontCollection *g_fonts;
static HFONT     g_probefont;       // 只用来查字库里有没有某个字
static float     g_scale = .5f;
static int       g_sel = B_MAIN, g_hot = -1, g_down = -1, g_frame, g_percent;
static bool      g_busy, g_removing;
static State     g_state;
static std::wstring g_dir, g_status;

//=============================================================================
//
// 资源和文字
//

static Image *LoadPng(const wchar_t *name)
{
    Image *&im = g_images[name];
    if(im)
        return im;
    HRSRC res = FindResourceW(g_inst, name, L"PNG");
    if(!res)
        return NULL;
    IStream *s = SHCreateMemStream((const BYTE *)LockResource(LoadResource(g_inst, res)), SizeofResource(g_inst, res));
    if(s)
    {
        im = Image::FromStream(s);  // GDI+ 用到时才解码，流要一直留着
    }
    return im;
}

static void LoadFont()
{
    static std::vector<BYTE> data;
    if(!Unpack(IDR_FONT, data))
        return;
    DWORD n = 0;
    AddFontMemResourceEx(data.data(), (DWORD)data.size(), NULL, &n);
    g_fonts = new PrivateFontCollection;
    g_fonts->AddMemoryFont(data.data(), (INT)data.size());
    g_probefont = CreateFontW(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, FONT_NAME);
}

static bool HasGlyphs(const std::wstring &text)
{
    if(!g_probefont || !g_fonts->GetFamilyCount())
        return false;
    HDC dc = GetDC(NULL);
    HGDIOBJ old = SelectObject(dc, g_probefont);
    std::vector<WORD> glyphs(text.size() + 1);
    bool ok = GetGlyphIndicesW(dc, text.c_str(), (int)text.size(), glyphs.data(), GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR;
    for(size_t i = 0; ok && i < text.size(); i++)
        ok = glyphs[i] != 0xffff;
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return ok;
}

static void DrawLine(Graphics &g, const std::wstring &text, RectF box, float size, Color color, StringTrimming trim)
{
    FontFamily fam, *use = NULL;
    INT found = 0;
    if(HasGlyphs(text) && g_fonts->GetFamilies(1, &fam, &found) == Ok && found)
        use = &fam;
    Font *font = use ? new Font(use, size, FontStyleRegular, UnitPixel)
                     : new Font(L"Microsoft YaHei UI", size, FontStyleBold, UnitPixel);
    StringFormat fmt(StringFormatFlagsNoWrap);
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetTrimming(trim);
    SolidBrush dark(Color(230, 10, 14, 8)), brush(color);
    RectF shadow = box;
    shadow.Offset(3, 3);
    g.DrawString(text.c_str(), -1, font, shadow, &fmt, &dark);
    g.DrawString(text.c_str(), -1, font, box, &fmt, &brush);
    delete font;
}

//=============================================================================
//
// 状态
//

static void Redraw() { InvalidateRect(g_wnd, NULL, FALSE); }

static const wchar_t *StateText()
{
    switch(g_state)
    {
    case State::Original:    return L"已找到游戏，可以安装。安装时会备份原版程序。";
    case State::Installed:   return L"已经安装汉化 " VERSION_TEXT L"。";
    case State::Outdated:    return L"已安装其他版本的汉化，可以更新到 " VERSION_TEXT L"。";
    case State::NoBackup:    return L"已经安装汉化 " VERSION_TEXT L"，但没有原版备份。还原请用 Steam 验证文件。";
    case State::Unsupported: return L"游戏程序不是支持的 Steam 版本，不能安装。";
    default:                 return g_dir.empty() ? L"没有自动找到游戏，请更改目录，选择游戏所在的文件夹。"
                                                  : L"这个文件夹里没有 strife-ve.exe，请重新选择。";
    }
}

static const wchar_t *ResultText(Result r)
{
    switch(r)
    {
    case R_OK:          return g_removing ? L"已还原成原版游戏。" : L"安装完成，祝你玩得开心！";
    case R_NOTFOUND:    return L"没有找到游戏程序，请重新选择目录。";
    case R_UNSUPPORTED: return L"游戏程序不是支持的 Steam 版本，没有改动任何文件。";
    case R_RUNNING:     return L"游戏正在运行。请退出游戏，再试一次。";
    case R_DENIED:      return L"没有权限修改游戏目录。请重试，并在系统提示时选择“是”。";
    case R_DISKFULL:    return L"磁盘空间不够，需要大约 40 MB。";
    case R_NOBACKUP:    return L"没有可用的原版备份。请在 Steam 里验证游戏文件的完整性。";
    case R_PAYLOAD:     return L"安装器文件已损坏，请重新下载。";
    default:            return L"读写文件时出错，请检查磁盘和杀毒软件后重试。";
    }
}

static void Refresh(const wchar_t *text)
{
    g_state = Inspect(g_dir);
    g_status = text ? text : StateText();

    bool installed = g_state == State::Installed || g_state == State::NoBackup;
    g_buttons[B_MAIN].image = installed ? L"PLAY" : g_state == State::Outdated ? L"UPDATE" : L"INSTALL";
    g_buttons[B_MAIN].enabled = g_state != State::NotFound && g_state != State::Unsupported;
    g_buttons[B_RESTORE].enabled = g_state == State::Installed || g_state == State::Outdated;
    g_buttons[g_sel].enabled ? 0 : g_sel = g_buttons[B_MAIN].enabled ? B_MAIN : B_FOLDER;
    Redraw();
}

static void OnProgress(int percent, void *)
{
    PostMessageW(g_wnd, WM_PROGRESS, percent, 0);
}

// 目录需要管理员权限时，用提升权限的自己做同样的事
static Result RunElevated()
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    // 末尾加一个点，免得路径里最后的反斜杠把引号转义掉
    std::wstring args = std::wstring(g_removing ? L"/restore" : L"/install") + L" \"" + g_dir + L"\\.\"";

    SHELLEXECUTEINFOW e = { sizeof(e) };
    e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    e.hwnd = g_wnd;
    e.lpVerb = L"runas";
    e.lpFile = self;
    e.lpParameters = args.c_str();
    e.nShow = SW_HIDE;
    if(!ShellExecuteExW(&e) || !e.hProcess)
        return R_DENIED;
    DWORD code = R_IO;
    WaitForSingleObject(e.hProcess, INFINITE);
    GetExitCodeProcess(e.hProcess, &code);
    CloseHandle(e.hProcess);
    return code <= R_PAYLOAD ? (Result)code : R_IO;
}

static DWORD WINAPI Worker(void *)
{
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    Result r = g_removing ? Restore(g_dir, OnProgress, NULL) : Install(g_dir, OnProgress, NULL);
    if(r == R_DENIED && !IsUserAnAdmin())
        r = RunElevated();
    PostMessageW(g_wnd, WM_FINISHED, r, 0);
    CoUninitialize();
    return 0;
}

static void Start(bool removing)
{
    g_busy = true;
    g_removing = removing;
    g_percent = 0;
    g_status = removing ? L"正在还原……" : L"正在安装……";
    Redraw();
    HANDLE t = CreateThread(NULL, 0, Worker, NULL, 0, NULL);
    if(t)
        CloseHandle(t);
    else
        PostMessageW(g_wnd, WM_FINISHED, R_IO, 0);
}

static void ChooseFolder()
{
    IFileOpenDialog *dlg;
    if(FAILED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
        return;
    dlg->SetTitle(L"选择 strife-ve.exe 所在的文件夹");
    dlg->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    IShellItem *item;
    if(!g_dir.empty() && SUCCEEDED(SHCreateItemFromParsingName(g_dir.c_str(), NULL, IID_PPV_ARGS(&item))))
    {
        dlg->SetFolder(item);
        item->Release();
    }
    if(SUCCEEDED(dlg->Show(g_wnd)) && SUCCEEDED(dlg->GetResult(&item)))
    {
        PWSTR path;
        if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
        {
            g_dir = path;
            CoTaskMemFree(path);
            Refresh(NULL);
        }
        item->Release();
    }
    dlg->Release();
}

static void OpenLink(const wchar_t *url)
{
    if(*url)
        ShellExecuteW(g_wnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}

static void Press(int b)
{
    if(g_busy || !g_buttons[b].enabled)
        return;
    switch(b)
    {
    case B_MAIN:
        if(g_state == State::Installed || g_state == State::NoBackup)
        {
            if((INT_PTR)ShellExecuteW(g_wnd, L"open", L"steam://rungameid/317040", NULL, NULL, SW_SHOWNORMAL) > 32)
                DestroyWindow(g_wnd);
            else
            {
                g_status = L"没有启动成功，请从 Steam 启动游戏。";
                Redraw();
            }
        }
        else
            Start(false);
        break;
    case B_RESTORE: Start(true); break;
    case B_FOLDER:  ChooseFolder(); break;
    case B_BLOG:    OpenLink(BLOG_URL); break;
    case B_BILI:    OpenLink(BILI_URL); break;
    case B_MIN:     ShowWindow(g_wnd, SW_MINIMIZE); break;
    case B_QUIT:
    case B_CLOSE:   DestroyWindow(g_wnd); break;
    }
}

//=============================================================================
//
// 画面
//

static void DrawPart(Graphics &g, const std::wstring &name, int x, int y)
{
    if(Image *im = LoadPng(name.c_str()))
        g.DrawImage(im, Rect(x, y, im->GetWidth(), im->GetHeight()));
}

static void Layout()
{
    static const wchar_t *names[NUM_BUTTONS] =
        { L"INSTALL", L"RESTORE", L"FOLDER", L"QUIT", L"BLOG", L"BILI", L"MIN", L"CLOSE" };
    for(int i = 0; i < NUM_BUTTONS; i++)
    {
        Button &b = g_buttons[i];
        b.image = names[i];
        b.enabled = true;
        if(i < NUM_MENU)
            b.rect = Rect(780, 850 + i * 82, 360, 78);
    }
    g_buttons[B_BLOG].rect = Rect(50, 1090, 300, 76);
    g_buttons[B_BILI].rect = Rect(1570, 1090, 300, 76);
    g_buttons[B_MIN].rect = Rect(1776, 24, 56, 56);
    g_buttons[B_CLOSE].rect = Rect(1840, 24, 56, 56);
}

static void Paint(HDC dc, int w, int h)
{
    if(!g_back || (int)g_back->GetWidth() != w || (int)g_back->GetHeight() != h)
    {
        delete g_back;
        g_back = new Bitmap(w, h, PixelFormat32bppRGB);
        Graphics g(g_back);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        ImageAttributes wrap;
        wrap.SetWrapMode(WrapModeTileFlipXY);   // 免得边缘掺进黑色
        if(Image *bg = LoadPng(L"BG"))
            g.DrawImage(bg, Rect(0, 0, w, h), 0, 0, bg->GetWidth(), bg->GetHeight(), UnitPixel, &wrap);
    }

    Bitmap   frame(w, h, PixelFormat32bppRGB);
    Graphics g(&frame);
    g.DrawImage(g_back, Rect(0, 0, w, h), 0, 0, w, h, UnitPixel);
    g.ScaleTransform(g_scale, g_scale);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);

    DrawLine(g, g_dir.empty() ? L"还没有选择游戏目录" : L"游戏目录：" + g_dir, RectF(280, 620, 1360, 56), 32,
             Color(255, 178, 200, 140), StringTrimmingEllipsisPath);
    DrawLine(g, g_status, RectF(280, 684, 1360, 60), 38, Color(255, 248, 214, 84), StringTrimmingEllipsisCharacter);
    if(g_busy)
    {
        DrawPart(g, L"BAR", 310, 764);
        if(Image *fill = LoadPng(L"BAR_F"))
        {
            int n = (int)(fill->GetWidth() - 8) * g_percent / 100;
            g.DrawImage(fill, Rect(314, 767, n, 22), 0, 3, n, 22, UnitPixel);
        }
    }

    for(int i = 0; i < NUM_BUTTONS; i++)
    {
        const Button &b = g_buttons[i];
        bool on = b.enabled && !g_busy;
        if(i < NUM_MENU)
        {
            bool sel = on && i == g_sel;
            std::wstring name = std::wstring(sel ? L"H_" : on ? L"M_" : L"D_") + b.image;
            if(Image *im = LoadPng(name.c_str()))
                DrawPart(g, name, b.rect.X + (b.rect.Width - (int)im->GetWidth()) / 2, b.rect.Y + 4);
            if(sel)
                DrawPart(g, L"FLAME" + std::to_wstring(g_frame), 712, b.rect.Y - 16);
        }
        else
            DrawPart(g, std::wstring(b.image) + (i == g_hot && !g_busy ? L"_H" : L""), b.rect.X, b.rect.Y);
    }

    Graphics screen(dc);
    screen.DrawImage(&frame, 0, 0);
}

//=============================================================================
//
// 窗口
//

static int HitTest(POINT p)
{
    int x = (int)(p.x / g_scale), y = (int)(p.y / g_scale);
    for(int i = 0; i < NUM_BUTTONS; i++)
        if(g_buttons[i].enabled && g_buttons[i].rect.Contains(x, y))
            return i;
    return -1;
}

static SIZE WindowSize(UINT dpi, const RECT &work)
{
    float scale = .5f * dpi / 96;
    scale = min(scale, min((work.right - work.left) * .96f / CANVAS_W, (work.bottom - work.top) * .96f / CANVAS_H));
    return { (LONG)(CANVAS_W * scale + .5f), (LONG)(CANVAS_H * scale + .5f) };
}

static void MoveSelection(int step)
{
    for(int i = 0; i < NUM_MENU; i++)
    {
        g_sel = (g_sel + step + NUM_MENU) % NUM_MENU;
        if(g_buttons[g_sel].enabled)
            break;
    }
    Redraw();
}

static LRESULT CALLBACK WndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch(msg)
    {
    case WM_SIZE:
        if(LOWORD(lp))
            g_scale = (float)LOWORD(lp) / CANVAS_W;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
    case WM_PAINT:
    {
        RECT rc;
        PAINTSTRUCT ps;
        GetClientRect(wnd, &rc);
        HDC dc = msg == WM_PAINT ? BeginPaint(wnd, &ps) : (HDC)wp;
        if(rc.right > 0 && rc.bottom > 0)
            Paint(dc, rc.right, rc.bottom);
        if(msg == WM_PAINT)
            EndPaint(wnd, &ps);
        return 0;
    }
    case WM_TIMER:
        g_frame = (g_frame + 1) % 4;
        if(!g_busy && !IsIconic(wnd))
        {
            Rect r = g_buttons[g_sel].rect;
            RECT area = { (LONG)(700 * g_scale), (LONG)((r.Y - 20) * g_scale), (LONG)(800 * g_scale), (LONG)((r.Y + 100) * g_scale) };
            InvalidateRect(wnd, &area, FALSE);
        }
        return 0;
    case WM_NCHITTEST:
    {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(wnd, &p);
        return HitTest(p) >= 0 ? HTCLIENT : HTCAPTION;     // 空白处可以拖动窗口
    }
    case WM_MOUSEMOVE:
    {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int   b = HitTest(p);
        if(b != g_hot)
        {
            g_hot = b;
            if(b >= 0 && b < NUM_MENU)
                g_sel = b;
            Redraw();
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, wnd };
            TrackMouseEvent(&t);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_hot = -1;
        Redraw();
        return 0;
    case WM_LBUTTONDOWN:
    {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        g_down = HitTest(p);
        return 0;
    }
    case WM_LBUTTONUP:
    {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        int   b = HitTest(p), down = g_down;
        g_down = -1;
        if(b >= 0 && b == down)
            Press(b);
        return 0;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, LOWORD(lp) == HTCLIENT && !g_busy ? IDC_HAND : IDC_ARROW));
        return TRUE;
    case WM_KEYDOWN:
        if(g_busy)
            return 0;
        switch(wp)
        {
        case VK_UP:     MoveSelection(-1); break;
        case VK_DOWN:
        case VK_TAB:    MoveSelection(1); break;
        case VK_RETURN:
        case VK_SPACE:
            if(!(lp & (1 << 30)))   // 按住不放不重复触发
                Press(g_sel);
            break;
        case VK_ESCAPE: Press(B_QUIT); break;
        }
        return 0;
    case WM_PROGRESS:
        g_percent = (int)wp;
        Redraw();
        return 0;
    case WM_FINISHED:
        g_busy = false;
        if(wp == R_OK)
            g_sel = B_MAIN;
        Refresh(ResultText((Result)wp));
        return 0;
    case WM_DPICHANGED:
    {
        const RECT *r = (const RECT *)lp;
        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(MonitorFromRect(r, MONITOR_DEFAULTTONEAREST), &mi);
        SIZE s = WindowSize(HIWORD(wp), mi.rcWork);
        SetWindowPos(wnd, NULL, r->left, r->top, s.cx, s.cy, SWP_NOZORDER | SWP_NOACTIVATE);
        Redraw();
        return 0;
    }
    case WM_CLOSE:
        if(!g_busy)     // 正在改文件时不能关
            DestroyWindow(wnd);
        return 0;
    case WM_QUERYENDSESSION:
        return !g_busy;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

static void Quiet(int, void *) {}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
    g_inst = inst;

    // 不带界面的用法：/install "目录"，/restore "目录"，返回值见 core.h 的 Result
    int     argc;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if(argv && argc == 3 && !lstrcmpiW(argv[1], L"/install"))
        return Install(argv[2], Quiet, NULL);
    if(argv && argc == 3 && !lstrcmpiW(argv[1], L"/restore"))
        return Restore(argv[2], Quiet, NULL);

    CreateMutexW(NULL, FALSE, L"strife-cn-setup");
    if(GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if(HWND other = FindWindowW(L"StrifeCnSetup", NULL))
        {
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }

    ULONG_PTR token;
    GdiplusStartupInput input;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if(GdiplusStartup(&token, &input, NULL) != Ok)
        return 1;
    LoadFont();
    Layout();

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_SETUP));
    wc.lpszClassName = L"StrifeCnSetup";
    RegisterClassExW(&wc);

    POINT cursor;
    MONITORINFO mi = { sizeof(mi) };
    GetCursorPos(&cursor);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &mi);
    const RECT &w = mi.rcWork;
    // 先放到目标显示器上，才能知道它的缩放比例
    g_wnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, TITLE_TEXT, WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                            w.left, w.top, 960, 600, NULL, NULL, inst, NULL);
    if(!g_wnd)
        return 1;
    SIZE s = WindowSize(GetDpiForWindow(g_wnd), w);
    SetWindowPos(g_wnd, NULL, (w.left + w.right - s.cx) / 2, (w.top + w.bottom - s.cy) / 2, s.cx, s.cy, SWP_NOZORDER);
    g_dir = FindGame();
    Refresh(NULL);
    SetTimer(g_wnd, 1, 140, NULL);
    ShowWindow(g_wnd, show);

    MSG m;
    while(GetMessageW(&m, NULL, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
