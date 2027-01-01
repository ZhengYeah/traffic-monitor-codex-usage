#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include "PluginInterface.h"
#include "quota.h"

// Resolve a native executable codex.exe file.
static bool executable(wchar_t* path) {
    static wchar_t dirs[32768];
    DWORD n=GetEnvironmentVariableW(L"PATH",dirs,32768);
    if(!n || n>=32768) return false;
    for(auto dir=dirs;dir && *dir;) {
        auto next=wcschr(dir,L';');
        if(next) *next++=0;
        if(*dir==L'"') ++dir;
        auto end=wcschr(dir,L'"');
        if(end) *end=0;
        if(wcslen(dir)>2 && dir[1]==L':' && dir[2]==L'\\') {
            const wchar_t* tails[]={
                L"\\codex.exe",
                L"\\node_modules\\@openai\\codex\\node_modules\\@openai\\codex-win32-x64\\vendor\\x86_64-pc-windows-msvc\\codex\\codex.exe",
                L"\\node_modules\\@openai\\codex\\vendor\\x86_64-pc-windows-msvc\\codex\\codex.exe"};
            for(auto tail:tails) {
                if(wcslen(dir)+wcslen(tail)>=MAX_PATH) continue;
                wcscpy(path,dir); wcscat(path,tail);
                DWORD attrs=GetFileAttributesW(path);
                if(attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_DIRECTORY)) return true;
            }
        }
        dir=next;
    }
    return false;
}

// Owns a Windows handle and closes it automatically on destruction.
struct Handle {
    HANDLE h=nullptr;
    void close(){ if(h && h!=INVALID_HANDLE_VALUE) CloseHandle(h); h=nullptr; }
    ~Handle(){close();}
};

// Starts and stops the Codex app-server process and manages its input and output pipes.
struct Server {
    Handle input,output,process,job;
    char line[262144];
    unsigned length=0;
    bool start(const wchar_t* path) {
        SECURITY_ATTRIBUTES sa={sizeof(sa),nullptr,TRUE};
        Handle in,out,err;
        if(!CreatePipe(&in.h,&input.h,&sa,0) || !CreatePipe(&output.h,&out.h,&sa,0) ||
           !SetHandleInformation(input.h,HANDLE_FLAG_INHERIT,0) ||
           !SetHandleInformation(output.h,HANDLE_FLAG_INHERIT,0)) return false;
        err.h=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
        if(err.h==INVALID_HANDLE_VALUE) return false;
        job.h=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits={};
        limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if(!job.h || !SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&limits,sizeof limits)) return false;
        STARTUPINFOEXW si={};
        si.StartupInfo.cb=sizeof si;
        si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput=in.h; si.StartupInfo.hStdOutput=out.h; si.StartupInfo.hStdError=err.h;
        HANDLE handles[]={in.h,out.h,err.h};
        SIZE_T size=0;
        InitializeProcThreadAttributeList(nullptr,1,0,&size);
        alignas(void*) BYTE buf[2048];
        si.lpAttributeList=(LPPROC_THREAD_ATTRIBUTE_LIST)buf;
        if(size>sizeof buf || !InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&size)) return false;
        wchar_t cmd[MAX_PATH+32],home[MAX_PATH];
        swprintf(cmd,MAX_PATH+32,L"\"%ls\" app-server",path);
        DWORD n=GetEnvironmentVariableW(L"USERPROFILE",home,MAX_PATH);
        PROCESS_INFORMATION pi={};
        bool ok=n && n<MAX_PATH && UpdateProcThreadAttribute(si.lpAttributeList,0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof handles,nullptr,nullptr) &&
            CreateProcessW(path,cmd,nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,
                           nullptr,home,&si.StartupInfo,&pi);
        DeleteProcThreadAttributeList(si.lpAttributeList);
        if(!ok) return false;
        process.h=pi.hProcess;
        ok=AssignProcessToJobObject(job.h,process.h) && ResumeThread(pi.hThread)!=(DWORD)-1;
        CloseHandle(pi.hThread);
        if(!ok) TerminateProcess(process.h,1);
        return ok;
    }
    bool send(const char* msg) {
        DWORD n=0,len=(DWORD)strlen(msg);
        return WriteFile(input.h,msg,len,&n,nullptr) && n==len;
    }
    void stop(){input.close();output.close();job.close();process.close();length=0;}
};
static constexpr ULONGLONG refreshIntervalMs=30ULL*60*1000;
static constexpr ULONGLONG firstRetryMs=15ULL*1000;
static Window weekly;
static const wchar_t* status=L"Connecting...";
static SRWLOCK lock=SRWLOCK_INIT;

// Initializes the Codex session and polls for seven-day quota usage.
// Each tick processes available replies, checks timeouts and schedules retries.
struct Monitor {
    Server server;
    Window weekly;
    const wchar_t* status=L"Connecting...";
    ULONGLONG next=0,deadline=0,retryDelayMs=firstRetryMs;
    int waiting=0;
    void fail(const wchar_t* why) {
        server.stop(); waiting=0; next=GetTickCount64()+retryDelayMs;
        // Retry transient startup errors and lost CLI connections without polling on every tick.
        retryDelayMs*=2;
        if(retryDelayMs>refreshIntervalMs) retryDelayMs=refreshIntervalMs;
        status=why; weekly=Window{};
    }
    bool query(){
        waiting=2; deadline=GetTickCount64()+30000;
        return server.send("{\"id\":2,\"method\":\"account/rateLimits/read\"}\n");
    }
    void receive(cJSON* msg){
        auto id=field(msg,"id");
        if(!waiting || !cJSON_IsNumber(id) || id->valueint!=waiting) return;
        auto result=field(msg,"result");
        if(!result) return fail(L"Quota request failed. Check codex login and network.");
        if(waiting==1) {
            if(!server.send("{\"method\":\"initialized\",\"params\":{}}\n") || !query()) fail(L"Handshake failed");
        } else {
            if(!parseLimits(result,weekly)) return fail(L"No 7d quota reported. Check ChatGPT sign-in.");
            status=nullptr; retryDelayMs=firstRetryMs;
            waiting=0; next=GetTickCount64()+refreshIntervalMs;
        }
    }
    void tick(){
        auto now=GetTickCount64();
        if(!server.process.h) {
            if(now<next) return;
            wchar_t path[MAX_PATH]={};
            if(!executable(path)) return fail(L"codex.exe not found. Add its folder to PATH and restart TrafficMonitor.");
            if(!server.start(path)) return fail(L"Could not launch codex.exe app-server");
            waiting=1; deadline=now+30000; status=L"Connecting...";
            if(!server.send("{\"id\":1,\"method\":\"initialize\",\"params\":{\"clientInfo\":{\"name\":\"traffic_monitor_codex\",\"title\":\"Codex Monitor\",\"version\":\"1.1.1\"}}}\n"))
                return fail(L"Initialization failed");
            return;
        }
        // Consume only buffered output. Never wait for a network response inside TrafficMonitor.
        for(int batch=0;batch<64;batch++) {
            DWORD n=0;
            if(!PeekNamedPipe(server.output.h,nullptr,0,nullptr,&n,nullptr)) return fail(L"Codex disconnected");
            if(!n) break;
            char data[4096];
            if(!ReadFile(server.output.h,data,n>4096?4096:n,&n,nullptr)) return fail(L"Read failed");
            for(DWORD i=0;i<n;i++) {
                if(data[i]=='\n'){
                    server.line[server.length]=0; server.length=0;
                    auto msg=cJSON_Parse(server.line);
                    if(msg){receive(msg);cJSON_Delete(msg);}
                    if(!server.process.h) return;
                } else if(server.length<sizeof(server.line)-1) server.line[server.length++]=data[i];
                else return fail(L"Oversize Codex reply");
            }
        }
        if(waiting && now>=deadline) return fail(L"Codex timed out");
        if(!waiting && now>=next && !query()) fail(L"Request failed");
    }
};
static Monitor monitor;

// Defines the TrafficMonitor taskbar item and formats the latest seven-day usage percentage.
struct Item final: IPluginItem {
    const wchar_t* GetItemName() const override {return L"Codex 7d usage";}
    const wchar_t* GetItemId() const override {return L"CDXU0001";}
    const wchar_t* GetItemLableText() const override {return L"Codex: ";}
    const wchar_t* GetItemValueSampleText() const override {return L"7d 100%";}
    int OnMouseEvent(MouseEventType type,int,int,void* hWnd,int) override {
        if(type!=MT_DBCLICKED) return 0;
        ShellExecuteW(static_cast<HWND>(hWnd),L"open",L"https://chatgpt.com/",nullptr,nullptr,SW_SHOWNORMAL);
        // Consume the double-click so TrafficMonitor does not also run its default action.
        return 1;
    }
    const wchar_t* GetItemValueText() const override {
        static thread_local wchar_t value[40];
        wchar_t tip[128];
        AcquireSRWLockShared(&lock);
        formatWindow(weekly,value,tip,L"7d",time(nullptr));
        ReleaseSRWLockShared(&lock);
        return value;
    }
};

// Handles TrafficMonitor callbacks, updates the shared quota and status,
// and provides the display item, tooltip and plugin metadata.
struct Plugin final: ITMPlugin {
    Item item;
    IPluginItem* GetItem(int i) override {return i==0?&item:nullptr;}
    void DataRequired() override {
        static SRWLOCK polling=SRWLOCK_INIT;
        if(!TryAcquireSRWLockExclusive(&polling)) return;
        monitor.tick();
        AcquireSRWLockExclusive(&lock);
        weekly=monitor.weekly;
        status=monitor.status;
        ReleaseSRWLockExclusive(&lock);
        ReleaseSRWLockExclusive(&polling);
    }
    const wchar_t* GetInfo(PluginInfoIndex i) override {
        switch(i){
        case TMI_NAME:return L"Codex Monitor";
        case TMI_VERSION:return L"1.1.1";
        case TMI_DESCRIPTION:return L"ChatGPT Codex 7-day quota usage (every 30 minutes)";
        case TMI_AUTHOR:return L"Codex Monitor contributors";
        default:return L"";
        }
    }
    const wchar_t* GetTooltipInfo() override {
        static thread_local wchar_t text[320];
        AcquireSRWLockShared(&lock);
        if(status) swprintf(text,320,L"Codex: %ls",status);
        else {
            wchar_t v[40],tip[128];
            formatWindow(weekly,v,tip,L"7d",time(nullptr));
            swprintf(text,320,L"Codex: %ls",tip);
        }
        ReleaseSRWLockShared(&lock);
        return text;
    }
};
static Plugin plugin;
extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance(){return &plugin;}
