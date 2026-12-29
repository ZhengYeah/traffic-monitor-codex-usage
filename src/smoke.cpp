#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include <string.h>
#include "PluginInterface.h"
int main(int argc,char** argv){
    if(argc==2 && !strcmp(argv[1],"app-server")){
        char line[4096];
        while(fgets(line,sizeof line,stdin)){
            if(strstr(line,"\"initialize\"")) puts("{\"id\":1,\"result\":{}}");
            if(strstr(line,"account/rateLimits/read"))
                puts(R"({"id":2,"result":{"rateLimits":{"primary":{"usedPercent":28,"windowDurationMins":300},"secondary":{"usedPercent":62,"windowDurationMins":10080}}}})");
            fflush(stdout);
        }
        return 0;
    }
    // Only expose the test app-server that build.cmd stages as mock\codex.exe.
    wchar_t path[MAX_PATH]={};
    DWORD n=GetFullPathNameW(L"mock",MAX_PATH,path,nullptr);
    if(!n || n>=MAX_PATH || !SetEnvironmentVariableW(L"PATH",path)) return 1;
    auto dll=LoadLibraryW(L".\\CodexMonitor.dll");
    if(!dll) return 2;
    auto get=(ITMPlugin*(*)())GetProcAddress(dll,"TMPluginGetInstance");
    if(!get) return 3;
    auto plugin=get();
    if(!plugin || !plugin->GetItem(0) || plugin->GetItem(-1) || plugin->GetItem(1) || plugin->GetItem(2)) return 4;
    auto item=plugin->GetItem(0);
    if(wcscmp(item->GetItemName(),L"Codex 7d usage") ||
       wcscmp(item->GetItemId(),L"CDXU0001") ||
       wcscmp(item->GetItemValueSampleText(),L"7d 100%")) return 6;
    for(int i=0;i<100;i++){
        plugin->DataRequired();
        if(!wcscmp(item->GetItemValueText(),L"7d 62%") &&
           !wcscmp(plugin->GetTooltipInfo(),L"Codex: 7d 62% used")){
            wprintf(L"PASS\n%ls\n",plugin->GetTooltipInfo());
            return 0;
        }
        Sleep(100);
    }
    wprintf(L"FAIL\n%ls\n",plugin->GetTooltipInfo());
    return 5;
}
