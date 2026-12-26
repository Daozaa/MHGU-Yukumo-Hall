// Optional GUI launcher for a portable Relink with the game data kept
// separately. Its settings apply to this child process only. No shell.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#ifndef DATA_DIRECTORY
#define DATA_DIRECTORY L"data"
#endif
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR args,int show){
    wchar_t home[2048],save[2100],data[2048],exe[2100];
    DWORD n=GetModuleFileNameW(NULL,home,2048);
    if(!n||n>=2048)return 1;
    wchar_t *tail=wcsrchr(home,L'\\');
    if(!tail)return 1;
    *tail=0;
    if(!SetCurrentDirectoryW(home))return 1;
    n=GetFullPathNameW(DATA_DIRECTORY,2048,data,NULL);
    if(!n||n>=2048||GetFileAttributesW(data)==INVALID_FILE_ATTRIBUTES){
        MessageBoxW(0,L"找不到游戏数据目录。请检查原有 Relink 安装。",L"MHGUXX-Relink",MB_ICONERROR);return 2;
    }
    swprintf(save,2100,L"%ls\\save",home);
    swprintf(exe,2100,L"%ls\\mhguxx-relink.exe",home);
    if(!SetEnvironmentVariableW(L"MHGU_HOME",home)||!SetEnvironmentVariableW(L"MHGU_SAVE_DIR",save)
        ||!SetEnvironmentVariableW(L"MHGU_DATA_DIR",data))return 3;
    STARTUPINFOW si={0};si.cb=sizeof si;
    PROCESS_INFORMATION pi={0};
    if(!CreateProcessW(exe,NULL,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,home,&si,&pi)){
        MessageBoxW(0,L"无法启动同目录的 mhguxx-relink.exe。",L"MHGUXX-Relink",MB_ICONERROR);return 4;
    }
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    return 0;
}
