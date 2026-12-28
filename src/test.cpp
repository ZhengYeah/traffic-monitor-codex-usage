#include "quota.h"
#include <cassert>
#include <cstdio>
int main(){
    Window w;
    auto check=[&](const char* s){
        auto obj=cJSON_Parse(s);
        bool ok=parseLimits(obj,w);
        cJSON_Delete(obj);
        return ok;
    };
    // Codex-specific limits take precedence; select the weekly duration, not an index.
    assert(check(R"({"rateLimits":{"primary":{"usedPercent":99,"windowDurationMins":10080}},"rateLimitsByLimitId":{"codex":{"primary":{"usedPercent":28,"windowDurationMins":300},"secondary":{"usedPercent":62,"windowDurationMins":10080,"resetsAt":2000000000}}}})"));
    assert(w.used==62 && w.minutes==10080 && w.reset==2000000000);
    wchar_t value[40],tip[128];
    formatWindow(w,value,tip,L"7d",100);
    assert(!wcscmp(value,L"7d 62%") && wcsstr(tip,L"used") && wcsstr(tip,L"resets"));
    assert(!wcsstr(tip,L"left") && !wcsstr(tip,L"5h"));
    formatWindow(w,value,tip,L"7d",2000000000);
    assert(!wcscmp(value,L"--") && wcsstr(tip,L"awaiting refresh"));

    assert(check(R"({"rateLimits":{"primary":{"usedPercent":0,"windowDurationMins":10080},"secondary":{"usedPercent":90,"windowDurationMins":300}}})"));
    formatWindow(w,value,tip,L"7d",0);
    assert(!wcscmp(value,L"7d 0%") && !wcscmp(tip,L"7d 0% used"));
    assert(check(R"({"rateLimits":{"secondary":{"usedPercent":100,"windowDurationMins":10080}}})"));
    formatWindow(w,value,tip,L"7d",0);
    assert(!wcscmp(value,L"7d 100%"));

    assert(check(R"({"rateLimits":{"secondary":{"usedPercent":62.49,"windowDurationMins":10080}}})"));
    assert(w.used==62);
    assert(check(R"({"rateLimits":{"secondary":{"usedPercent":62.5,"windowDurationMins":10080}}})"));
    assert(w.used==63);
    assert(check(R"({"rateLimits":{"primary":{"usedPercent":-1,"windowDurationMins":10080},"secondary":{"usedPercent":25,"windowDurationMins":10080}}})"));
    assert(w.used==25);

    // Missing weekly data clears any previous reading instead of showing five-hour usage.
    assert(!check(R"({"rateLimits":{"primary":{"usedPercent":28,"windowDurationMins":300},"secondary":null}})"));
    assert(w.used==-1 && w.minutes==0 && w.reset==0);
    formatWindow(w,value,tip,L"7d",0);
    assert(!wcscmp(value,L"--") && wcsstr(tip,L"unavailable"));
    assert(!check(R"({"rateLimits":{"secondary":{"usedPercent":62}}})"));
    assert(!check(R"({"rateLimits":{"secondary":{"usedPercent":62,"windowDurationMins":1440}}})"));
    assert(!check(R"({"rateLimits":{"secondary":{"usedPercent":62,"windowDurationMins":10080.5}}})"));
    assert(!check(R"({"rateLimits":{"primary":{"usedPercent":-1,"windowDurationMins":10080},"secondary":{"usedPercent":101,"windowDurationMins":10080}}})"));
    assert(!check(R"({"rateLimits":{"secondary":{"usedPercent":"30","windowDurationMins":10080}}})"));

    // An explicit Codex entry remains authoritative even if its weekly quota is absent.
    assert(!check(R"({"rateLimits":{"secondary":{"usedPercent":70,"windowDurationMins":10080}},"rateLimitsByLimitId":{"codex":{"primary":{"usedPercent":28,"windowDurationMins":300}}}})"));
    assert(w.used==-1);
    assert(check(R"({"rateLimits":{"secondary":{"usedPercent":42,"windowDurationMins":10080}},"rateLimitsByLimitId":{"other":{"secondary":{"usedPercent":95,"windowDurationMins":10080}}}})"));
    assert(w.used==42);
    assert(!check("{}") && !check("bad"));
    puts("Quota tests passed");
}
