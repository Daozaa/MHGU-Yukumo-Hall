// Standalone per-user installer. No elevation, command interpreter or network.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <wchar.h>
#include <ctype.h>

static const wchar_t *names[]={L"mod.ini",L"yukumo_hall.dll",L"hall.arc",L"actors.arc",L"actions.arc",L"village.arc",L"clerk502.gmd",L"clerk503.gmd",L"hall.opus",L"towel.arc",L"landing.arc",L"clerk526.gmd",L"visitor.arc",L"clerk323.gmd"};
static int dir(const wchar_t *name){
    if(CreateDirectoryW(name,NULL))return 1;
    DWORD a=GetFileAttributesW(name);
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
static int write_new(const wchar_t *path,const void *bytes,DWORD size){
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    DWORD n=0;
    int ok=WriteFile(f,bytes,size,&n,NULL)&&n==size&&FlushFileBuffers(f);
    CloseHandle(f);
    if(!ok)DeleteFileW(path);
    return ok;
}
static int listed(const char *b,DWORD n){
    for(DWORD i=0;i<n;){
        DWORD j=i;
        while(j<n&&b[j]!='\n'&&b[j]!='\r')j++;
        while(i<j&&isspace((unsigned char)b[i]))i++;
        if(j-i>=11&&!memcmp(b+i,"yukumo-hall",11)){
            i+=11;
            if(i==j)return 1;
            if(isspace((unsigned char)b[i])){
                while(i<j&&isspace((unsigned char)b[i]))i++;
                if(i==j||b[i]=='#'||b[i]==';')return 1;
            }
        }
        i=j+1;
    }
    return 0;
}
static int install(void){
    const wchar_t *target=L"runtime_mods\\yukumo-hall",*list=L"runtime_mods\\enabled.txt";
    if(!dir(L"runtime_mods")||!dir(L"mod-backups"))return 1;
    SYSTEMTIME t;GetLocalTime(&t);
    wchar_t backup[180],stage[200],manifest[200],old[200],path[320],prior[200];
    swprintf(backup,180,L"mod-backups\\yukumo-hall-%04u%02u%02u-%02u%02u%02u-%03u-%lu",
        t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId());
    if(!CreateDirectoryW(backup,NULL))return 2;
    swprintf(stage,200,L"%ls\\new",backup);
    swprintf(manifest,200,L"%ls\\enable.tmp",backup);
    swprintf(prior,200,L"%ls\\enabled.txt",backup);
    swprintf(old,200,L"%ls\\yukumo-hall",backup);
    if(!CreateDirectoryW(stage,NULL))return 2;
    for(int i=0;i<(int)(sizeof names/sizeof names[0]);i++){
        HRSRC r=FindResourceW(NULL,MAKEINTRESOURCEW(i+1),MAKEINTRESOURCEW(10));
        if(!r)return 3;
        DWORD n=SizeofResource(NULL,r);
        void *data=LockResource(LoadResource(NULL,r));
        swprintf(path,320,L"%ls\\%ls",stage,names[i]);
        if(!data||!n||!write_new(path,data,n))return 3;
    }
    DWORD attr=GetFileAttributesW(list);
    if(attr!=INVALID_FILE_ATTRIBUTES&&(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return 4;
    DWORD fileError=GetLastError();
    char *data=calloc(1,1048600);
    if(!data)return 4;
    DWORD n=0;
    if(attr!=INVALID_FILE_ATTRIBUTES){
        HANDLE f=CreateFileW(list,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
        if(f==INVALID_HANDLE_VALUE){free(data);return 4;}
        DWORD size=GetFileSize(f,NULL);
        int ok=size<=1048576&&ReadFile(f,data,size,&n,NULL)&&size==n&&!memchr(data,0,n);
        CloseHandle(f);
        if(!ok||!write_new(prior,data,n)){free(data);return 4;}
    }else if(fileError!=ERROR_FILE_NOT_FOUND){free(data);return 4;}
    int enable=!listed(data,n);
    if(enable){
        if(n&&data[n-1]!='\n'&&data[n-1]!='\r'){data[n++]='\r';data[n++]='\n';}
        memcpy(data+n,"yukumo-hall\r\n",13);n+=13;
        if(!write_new(manifest,data,n)){free(data);return 4;}
    }
    free(data);
    DWORD a=GetFileAttributesW(target);
    int existed=a!=INVALID_FILE_ATTRIBUTES;
    if(existed&&(!(a&FILE_ATTRIBUTE_DIRECTORY)||(a&FILE_ATTRIBUTE_REPARSE_POINT)||!MoveFileW(target,old)))return 5;
    int moved=MoveFileW(stage,target);
    if(!moved||(enable&&!MoveFileExW(manifest,list,MOVEFILE_WRITE_THROUGH|
                                        (attr==INVALID_FILE_ATTRIBUTES?0:MOVEFILE_REPLACE_EXISTING)))){
        if(moved&&!MoveFileW(target,stage))return 7;
        if(existed&&!MoveFileW(old,target))return 7;
        return 6;
    }
    return 0;
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE prev,PWSTR args,int show){
    wchar_t path[1024]={0};
    const wchar_t *title=L"结云村集会浴场 0.9.1";
#ifdef TEST_INSTALL
    return install();
#else
    OPENFILENAMEW pick={0};pick.lStructSize=sizeof pick;
    pick.lpstrFilter=L"MHGUXX-Relink\0mhguxx-relink.exe\0\0";
    pick.lpstrTitle=L"关闭游戏后，选择要安装到的 mhguxx-relink.exe";
    pick.lpstrFile=path;pick.nMaxFile=1024;
    pick.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_EXPLORER;
    if(!GetOpenFileNameW(&pick))return 0;
    wchar_t *sep=wcsrchr(path,L'\\');
    if(!sep||_wcsicmp(sep+1,L"mhguxx-relink.exe"))return 1;
    *sep=0;
    wchar_t text[1400];
    swprintf(text,1400,L"安装并启用结云村集会浴场？\n\n%ls\n\n保留其他模组和存档。旧版将备份至 mod-backups。",path);
    if(MessageBoxW(NULL,text,title,MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK)return 0;
    int rc=(wcslen(path)<158&&SetCurrentDirectoryW(path))?install():1;
    if(rc)swprintf(text,1400,L"安装失败（%d）。请检查游戏是否已退出、路径长度和目录写入权限。若有旧版，请检查 mod-backups。",rc);
    MessageBoxW(NULL,rc?text:L"安装完成。按平时的方式启动 Relink 即可。",title,rc?MB_ICONERROR:MB_ICONINFORMATION);
    return rc;
#endif
}
