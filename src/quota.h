#pragma once
#include "cJSON.h"
#include <wchar.h>
#include <time.h>
struct Window {
    int used=-1, minutes=0;
    time_t reset=0;
};
inline cJSON* field(const cJSON* p,const char* k) {
    return cJSON_GetObjectItemCaseSensitive(p,k);
}
inline Window decode(const cJSON* p) {
    Window w;
    auto u=field(p,"usedPercent"), m=field(p,"windowDurationMins"), r=field(p,"resetsAt");
    if(cJSON_IsNumber(u) && u->valuedouble>=0 && u->valuedouble<=100)
        w.used=(int)(u->valuedouble+0.5);
    if(cJSON_IsNumber(m) && m->valueint>0 && m->valuedouble==m->valueint) w.minutes=m->valueint;
    if(cJSON_IsNumber(r) && r->valuedouble>0 && r->valuedouble<32503680000.) w.reset=(time_t)r->valuedouble;
    return w;
}
inline bool parseLimits(const cJSON* result,Window& weekly) {
    weekly=Window{};
    auto p=field(field(result,"rateLimitsByLimitId"),"codex");
    if(!cJSON_IsObject(p)) p=field(result,"rateLimits");
    const char* keys[]={"primary","secondary"};
    for(auto key:keys) {
        auto w=decode(field(p,key));
        if(w.minutes==10080 && w.used>=0) {
            weekly=w;
            return true;
        }
    }
    return false;
}
inline void formatWindow(Window w,wchar_t* value,wchar_t* tip,const wchar_t* fallback,time_t now) {
    if(w.used<0 || (w.reset && w.reset<=now)) {
        wcscpy(value,L"--");
        swprintf(tip,128,L"%ls  %ls",fallback,w.used<0?L"unavailable":L"awaiting refresh");
        return;
    }
    wchar_t label[32]={}, reset[64]={};
    int m=w.minutes;
    if(!m) wcscpy(label,fallback);
    else if(m==10080) wcscpy(label,L"7d");
    else if(m%1440==0) swprintf(label,32,L"%dd",m/1440);
    else if(m%60==0) swprintf(label,32,L"%dh",m/60);
    else swprintf(label,32,L"%dm",m);
    if(w.reset) {
        struct tm t={};
#ifdef _WIN32
        if(localtime_s(&t,&w.reset)==0)
#else
        if(localtime_r(&w.reset,&t))
#endif
            wcsftime(reset,64,L", resets %m-%d %H:%M",&t);
    }
    swprintf(value,40,L"%ls %d%%",label,w.used);
    swprintf(tip,128,L"%ls used%ls",value,reset);
}
