// 安装、更新和还原。没有界面，界面和命令行共用。
#pragma once
#include <windows.h>
#include <string>
#include <vector>

enum class State
{
    NotFound,       // 目录里没有游戏
    Original,       // 原版，可以安装
    Installed,      // 已经是这个版本
    Outdated,       // 装过其他版本，可以更新
    NoBackup,       // 已经是这个版本，但原版备份不见了
    Unsupported     // 不认识的程序
};

enum Result
{
    R_OK = 0, R_NOTFOUND, R_UNSUPPORTED, R_RUNNING, R_DENIED, R_DISKFULL, R_IO, R_NOBACKUP, R_PAYLOAD
};

typedef void (*ProgressFn)(int percent, void *user);

std::wstring FindGame();
State        Inspect(const std::wstring &dir);
Result       Install(const std::wstring &dir, ProgressFn progress, void *user);
Result       Restore(const std::wstring &dir, ProgressFn progress, void *user);
bool         Unpack(int id, std::vector<BYTE> &out);
