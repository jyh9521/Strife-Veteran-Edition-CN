#include "core.h"
#include "payload.h"
#include "resource.h"
#include <bcrypt.h>
#include <compressapi.h>
#include <string.h>
#include <vector>

static const wchar_t *EXE = L"strife-ve.exe", *BACKUP = L"strife-ve-original.exe",
                     *PACK = L"strife-cn.wad", *NOTICE = L"strife-cn-license.txt";

typedef std::vector<BYTE> Bytes;

static std::wstring Join(const std::wstring &dir, const wchar_t *name)
{
    return !dir.empty() && dir.back() == L'\\' ? dir + name : dir + L"\\" + name;
}

static bool Exists(const std::wstring &path)
{
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static Result FromError(DWORD e)
{
    switch(e)
    {
    case ERROR_ACCESS_DENIED: case ERROR_WRITE_PROTECT:             return R_DENIED;
    case ERROR_SHARING_VIOLATION: case ERROR_LOCK_VIOLATION:
    case ERROR_USER_MAPPED_FILE:                                    return R_RUNNING;
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL:              return R_DISKFULL;
    default:                                                        return R_IO;
    }
}

//=============================================================================
//
// 校验
//

class Sha256
{
    BCRYPT_ALG_HANDLE  alg = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
public:
    Sha256()
    {
        if(!BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0))
            BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0);
    }
    ~Sha256()
    {
        if(hash) BCryptDestroyHash(hash);
        if(alg) BCryptCloseAlgorithmProvider(alg, 0);
    }
    void Add(const void *data, DWORD size) { BCryptHashData(hash, (PUCHAR)data, size, 0); }
    std::string Hex()
    {
        BYTE out[32];
        char text[65];
        if(BCryptFinishHash(hash, out, 32, 0))
            return "";
        for(int i = 0; i < 32; i++)
            sprintf_s(text + i * 2, 3, "%02x", out[i]);
        return text;
    }
};

static std::string HashFile(const std::wstring &path)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if(f == INVALID_HANDLE_VALUE)
        return "";

    Sha256 sha;
    Bytes  buf(1 << 20);
    DWORD  got = 0;
    BOOL   ok;
    while((ok = ReadFile(f, buf.data(), (DWORD)buf.size(), &got, NULL)) && got)
        sha.Add(buf.data(), got);
    CloseHandle(f);
    return ok ? sha.Hex() : "";
}

//=============================================================================
//
// 找游戏
//

static std::wstring RegText(HKEY root, const wchar_t *key, const wchar_t *value, DWORD view)
{
    wchar_t buf[1024];
    DWORD   size = sizeof(buf);
    if(RegGetValueW(root, key, value, RRF_RT_REG_SZ | view, NULL, buf, &size))
        return L"";
    return buf;
}

static std::string ReadText(const std::wstring &path)
{
    std::string out;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if(f == INVALID_HANDLE_VALUE)
        return out;
    DWORD size = GetFileSize(f, NULL), got = 0;
    if(size != INVALID_FILE_SIZE && size < (4 << 20))
    {
        out.resize(size);
        if(size && !ReadFile(f, &out[0], size, &got, NULL))
            got = 0;
        out.resize(got);
    }
    CloseHandle(f);
    return out;
}

// 取出 vdf 文本里某个键的所有值
static std::vector<std::wstring> VdfValues(const std::string &text, const char *key)
{
    std::vector<std::wstring> out;
    std::vector<std::string>  line;
    std::string token;
    bool in = false;

    for(size_t i = 0; i <= text.size(); i++)
    {
        char c = i < text.size() ? text[i] : '\n';
        if(in)
        {
            if(c == '\\' && i + 1 < text.size())
                token += text[++i];
            else if(c == '"')
            {
                in = false;
                line.push_back(token);
            }
            else
                token += c;
        }
        else if(c == '"')
        {
            in = true;
            token.clear();
        }
        else if(c == '\n')
        {
            if(line.size() == 2 && !_stricmp(line[0].c_str(), key))
            {
                int n = MultiByteToWideChar(CP_UTF8, 0, line[1].c_str(), -1, NULL, 0);
                std::wstring w(n, 0);
                MultiByteToWideChar(CP_UTF8, 0, line[1].c_str(), -1, &w[0], n);
                w.resize(n ? n - 1 : 0);
                out.push_back(w);
            }
            line.clear();
        }
    }
    return out;
}

// Steam 记录的路径常常全是小写，换成磁盘上的写法
static std::wstring RealPath(const std::wstring &dir)
{
    HANDLE f = CreateFileW(dir.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if(f == INVALID_HANDLE_VALUE)
        return dir;
    wchar_t buf[1024];
    DWORD   n = GetFinalPathNameByHandleW(f, buf, 1024, 0);
    CloseHandle(f);
    // 形如 \\?\C:\...，网络路径不处理
    return n > 6 && n < 1024 && buf[5] == L':' ? buf + 4 : dir;
}

std::wstring FindGame()
{
    // 安装器就放在游戏目录里
    wchar_t self[MAX_PATH];
    DWORD   n = GetModuleFileNameW(NULL, self, MAX_PATH);
    if(n && n < MAX_PATH)
    {
        std::wstring dir(self);
        dir.resize(dir.find_last_of(L'\\'));
        if(Exists(Join(dir, EXE)))
            return dir;
    }

    std::vector<std::wstring> libs;
    const std::wstring steam[] = {
        RegText(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", 0),
        RegText(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", RRF_SUBKEY_WOW6432KEY)
    };
    for(std::wstring root : steam)
    {
        if(root.empty())
            continue;
        for(wchar_t &c : root)
            if(c == L'/') c = L'\\';
        libs.push_back(root);
        for(const wchar_t *vdf : { L"steamapps\\libraryfolders.vdf", L"config\\libraryfolders.vdf" })
            for(const std::wstring &p : VdfValues(ReadText(Join(root, vdf)), "path"))
                libs.push_back(p);
    }
    for(const std::wstring &lib : libs)
    {
        std::wstring apps = Join(lib, L"steamapps");
        std::vector<std::wstring> name = VdfValues(ReadText(Join(apps, L"appmanifest_317040.acf")), "installdir");
        std::wstring dir = Join(apps, (L"common\\" + (name.empty() ? L"Strife" : name[0])).c_str());
        if(Exists(Join(dir, EXE)))
            return RealPath(dir);
    }
    return L"";
}

State Inspect(const std::wstring &dir)
{
    if(dir.empty() || !Exists(Join(dir, EXE)))
        return State::NotFound;

    std::string live = HashFile(Join(dir, EXE));
    if(live == ORIGINAL_SHA256)
        return State::Original;

    bool backup = HashFile(Join(dir, BACKUP)) == ORIGINAL_SHA256;
    if(live == EXE_SHA256 && HashFile(Join(dir, PACK)) == PACK_SHA256)
        return backup ? State::Installed : State::NoBackup;
    return backup || live == EXE_SHA256 ? State::Outdated : State::Unsupported;
}

//=============================================================================
//
// 改动文件
//

bool Unpack(int id, Bytes &out)
{
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    if(!res)
        return false;
    const BYTE *data = (const BYTE *)LockResource(LoadResource(NULL, res));
    DWORD       size = SizeofResource(NULL, res);
    SIZE_T      need = 0, got = 0;
    DECOMPRESSOR_HANDLE d = NULL;
    if(!data || !CreateDecompressor(COMPRESS_ALGORITHM_LZMS, NULL, &d))
        return false;
    Decompress(d, data, size, NULL, 0, &need);
    bool ok = need > 0 && need < (256u << 20);
    if(ok)
    {
        out.resize(need);
        ok = Decompress(d, data, size, out.data(), need, &got) && got == need;
    }
    CloseDecompressor(d);
    return ok;
}

// 先写临时文件，核对后再替换，中途失败不会留下半个文件
static Result Replace(const std::wstring &path, const BYTE *data, size_t size, const char *sha)
{
    std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if(f == INVALID_HANDLE_VALUE)
        return FromError(GetLastError());

    DWORD wrote = 0, err = 0;
    if(!WriteFile(f, data, (DWORD)size, &wrote, NULL) || wrote != size || !FlushFileBuffers(f))
        err = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
    CloseHandle(f);
    if(!err && sha && HashFile(tmp) != sha)
        err = ERROR_CRC;
    if(!err && !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        err = GetLastError();
    if(err)
        DeleteFileW(tmp.c_str());
    return err ? FromError(err) : R_OK;
}

static Result CopyChecked(const std::wstring &from, const std::wstring &to, const char *sha)
{
    std::wstring tmp = to + L".tmp";
    DWORD err = 0;
    if(!CopyFileW(from.c_str(), tmp.c_str(), FALSE))
        err = GetLastError();
    else if(HashFile(tmp) != sha)
        err = ERROR_CRC;
    else if(!MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        err = GetLastError();
    if(err)
        DeleteFileW(tmp.c_str());
    return err ? FromError(err) : R_OK;
}

// 动手之前确认程序没有在运行，目录也能写
static Result Probe(const std::wstring &dir)
{
    for(const wchar_t *name : { EXE, PACK })
    {
        std::wstring path = Join(dir, name);
        if(!Exists(path))
            continue;
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if(f == INVALID_HANDLE_VALUE)
            return FromError(GetLastError());
        CloseHandle(f);
    }
    std::wstring test = Join(dir, L"strife-cn.tmp");
    HANDLE f = CreateFileW(test.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if(f == INVALID_HANDLE_VALUE)
        return FromError(GetLastError());
    CloseHandle(f);
    return R_OK;
}

Result Install(const std::wstring &dir, ProgressFn progress, void *user)
{
    State  state = Inspect(dir);
    Result r;
    Bytes  exe, pack, notice;

    progress(10, user);
    if(state == State::NotFound)
        return R_NOTFOUND;
    if(state == State::Unsupported)
        return R_UNSUPPORTED;
    if((r = Probe(dir)) != R_OK)
        return r;
    if(!Unpack(IDR_EXE, exe) || !Unpack(IDR_PACK, pack) || !Unpack(IDR_NOTICE, notice))
        return R_PAYLOAD;
    progress(35, user);

    if(state == State::Original && (r = CopyChecked(Join(dir, EXE), Join(dir, BACKUP), ORIGINAL_SHA256)) != R_OK)
        return r;
    progress(50, user);
    if((r = Replace(Join(dir, PACK), pack.data(), pack.size(), PACK_SHA256)) != R_OK)
        return r;
    progress(80, user);
    if((r = Replace(Join(dir, NOTICE), notice.data(), notice.size(), NULL)) != R_OK)
        return r;
    // 程序最后换：前面失败时原版仍然能用
    if((r = Replace(Join(dir, EXE), exe.data(), exe.size(), EXE_SHA256)) != R_OK)
        return r;
    progress(100, user);
    return R_OK;
}

Result Restore(const std::wstring &dir, ProgressFn progress, void *user)
{
    Result r;

    if(dir.empty() || !Exists(Join(dir, EXE)))
        return R_NOTFOUND;
    if((r = Probe(dir)) != R_OK)
        return r;
    progress(20, user);
    if(HashFile(Join(dir, EXE)) != ORIGINAL_SHA256)
    {
        if(HashFile(Join(dir, BACKUP)) != ORIGINAL_SHA256)
            return R_NOBACKUP;
        if((r = CopyChecked(Join(dir, BACKUP), Join(dir, EXE), ORIGINAL_SHA256)) != R_OK)
            return r;
    }
    progress(70, user);
    for(const wchar_t *name : { PACK, NOTICE, BACKUP })
    {
        if(!DeleteFileW(Join(dir, name).c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
            return FromError(GetLastError());
    }
    progress(100, user);
    return R_OK;
}
