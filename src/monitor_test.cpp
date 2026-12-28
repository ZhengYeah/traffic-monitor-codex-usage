#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

// Exercise the production monitor with real local pipes and a controllable clock.
// No process is launched, and advancing an hour does not make the test wait.
static ULONGLONG clockNow=10000;
static ULONGLONG fakeTick(){return clockNow;}
#define GetTickCount64 fakeTick
#include "plugin.cpp"
#undef GetTickCount64

static const char* queryMessage="{\"id\":2,\"method\":\"account/rateLimits/read\"}\n";

struct MockConnection {
    Monitor subject;
    Handle requests,replies;

    MockConnection(){
        assert(CreatePipe(&requests.h,&subject.server.input.h,nullptr,0));
        assert(CreatePipe(&subject.server.output.h,&replies.h,nullptr,0));
        // tick() needs a live connection marker, but does not inspect this handle.
        subject.server.process.h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        assert(subject.server.process.h);
    }

    void reply(const char* message){
        DWORD written=0;
        DWORD size=(DWORD)strlen(message);
        assert(WriteFile(replies.h,message,size,&written,nullptr) && written==size);
    }

    void expectRequests(const char* expected){
        DWORD available=0;
        assert(PeekNamedPipe(requests.h,nullptr,0,nullptr,&available,nullptr));
        assert(available==strlen(expected));
        if(!available) return;
        char buffer[4096]={};
        DWORD read=0;
        assert(available<sizeof buffer);
        assert(ReadFile(requests.h,buffer,available,&read,nullptr) && read==available);
        assert(!strcmp(buffer,expected));
    }
};

int main(){
    // A regression in retry timing must never fall through to launching a real CLI.
    assert(SetEnvironmentVariableW(L"CODEX_MONITOR_EXE",L"invalid-test-executable"));
    MockConnection connection;
    auto& subject=connection.subject;

    // Completing initialization immediately requests quota, without an hour delay.
    subject.waiting=1;
    subject.deadline=clockNow+30000;
    connection.reply("{\"id\":1,\"result\":{}}\n");
    subject.tick();
    connection.expectRequests("{\"method\":\"initialized\",\"params\":{}}\n"
                              "{\"id\":2,\"method\":\"account/rateLimits/read\"}\n");
    assert(subject.waiting==2);

    clockNow+=5;
    connection.reply("{\"id\":2,\"result\":{\"rateLimits\":{\"secondary\":{\"usedPercent\":62,\"windowDurationMins\":10080}}}}\n");
    subject.tick();
    assert(subject.waiting==0 && subject.status==nullptr && subject.weekly.used==62);
    const ULONGLONG firstReplyAt=clockNow;

    // Normal host callbacks, including the old one-minute interval, must not poll.
    for(ULONGLONG elapsed: {1ULL,60000ULL,3599999ULL}){
        clockNow=firstReplyAt+elapsed;
        subject.tick();
        connection.expectRequests("");
        assert(subject.waiting==0 && subject.weekly.used==62);
    }
    clockNow=firstReplyAt+3600000;
    subject.tick();
    connection.expectRequests(queryMessage);
    assert(subject.waiting==2);
    subject.tick();
    connection.expectRequests("");

    // A pending request is not duplicated, even just before its timeout.
    clockNow+=29999;
    subject.tick();
    connection.expectRequests("");
    assert(subject.waiting==2);
    connection.reply("{\"id\":2,\"result\":{\"rateLimits\":{\"primary\":{\"usedPercent\":64,\"windowDurationMins\":10080}}}}\n");
    subject.tick();
    assert(subject.waiting==0 && subject.status==nullptr && subject.weekly.used==64);
    const ULONGLONG secondReplyAt=clockNow;

    clockNow=secondReplyAt+3599999;
    subject.tick();
    connection.expectRequests("");
    clockNow=secondReplyAt+3600000;
    subject.tick();
    connection.expectRequests(queryMessage);
    assert(subject.waiting==2);

    // An unanswered refresh clears the data at 30 seconds and retries hourly.
    clockNow+=29999;
    subject.tick();
    assert(subject.waiting==2 && subject.weekly.used==64);
    ++clockNow;
    subject.tick();
    assert(subject.waiting==0 && subject.weekly.used==-1);
    assert(!subject.server.process.h && !subject.server.input.h && !subject.server.output.h);
    assert(subject.status && !wcscmp(subject.status,L"Codex timed out"));
    const ULONGLONG failedAt=clockNow;
    assert(subject.next==failedAt+3600000);
    for(ULONGLONG elapsed: {60000ULL,3599999ULL}){
        clockNow=failedAt+elapsed;
        subject.tick();
        assert(!subject.server.process.h && subject.waiting==0 && subject.weekly.used==-1);
        assert(subject.next==failedAt+3600000);
        assert(!wcscmp(subject.status,L"Codex timed out"));
    }

    puts("Monitor timing tests passed");
}
