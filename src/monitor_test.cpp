#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

// Exercise the production monitor with real local pipes and a controllable clock.
// No process is launched, and advancing 30 minutes does not make the test wait.
static ULONGLONG clockNow=10000;
static ULONGLONG fakeTick(){return clockNow;}
#define GetTickCount64 fakeTick
#include "plugin.cpp"
#undef GetTickCount64

static const char* queryMessage="{\"id\":2,\"method\":\"account/rateLimits/read\"}\n";

struct MockConnection {
    Monitor subject;
    Handle requests,replies;

    MockConnection(){connect();}

    void connect(){
        requests.close();
        replies.close();
        assert(CreatePipe(&requests.h,&subject.server.input.h,nullptr,0));
        assert(CreatePipe(&subject.server.output.h,&replies.h,nullptr,0));
        // tick() needs a live connection marker, but does not inspect this handle.
        subject.server.process.h=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        assert(subject.server.process.h);
        subject.waiting=1;
        subject.deadline=clockNow+30000;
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
    if(!SetEnvironmentVariableW(L"PATH",L"")) return 1;
    MockConnection connection;
    auto& subject=connection.subject;

    // Completing initialization immediately requests quota, without a refresh delay.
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

    // Host callbacks before the 30-minute boundary must not poll.
    for(ULONGLONG elapsed: {1ULL,60000ULL,1799999ULL}){
        clockNow=firstReplyAt+elapsed;
        subject.tick();
        connection.expectRequests("");
        assert(subject.waiting==0 && subject.weekly.used==62);
    }
    clockNow=firstReplyAt+1800000;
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

    clockNow=secondReplyAt+1799999;
    subject.tick();
    connection.expectRequests("");
    clockNow=secondReplyAt+1800000;
    subject.tick();
    connection.expectRequests(queryMessage);
    assert(subject.waiting==2);

    // An unanswered refresh clears the data at 30 seconds and retries after 15 seconds.
    clockNow+=29999;
    subject.tick();
    assert(subject.waiting==2 && subject.weekly.used==64);
    ++clockNow;
    subject.tick();
    assert(subject.waiting==0 && subject.weekly.used==-1);
    assert(!subject.server.process.h && !subject.server.input.h && !subject.server.output.h);
    assert(subject.status && !wcscmp(subject.status,L"Codex timed out"));
    assert(subject.next==clockNow+15000);

    // With an empty PATH, every retry fails during executable lookup.
    for(ULONGLONG delay: {30000ULL,60000ULL,120000ULL,240000ULL,480000ULL,960000ULL,1800000ULL,1800000ULL}){
        const auto due=subject.next;
        clockNow=due-1;
        subject.tick();
        assert(subject.next==due);
        clockNow=due;
        subject.tick();
        assert(!subject.server.process.h && subject.waiting==0 && subject.weekly.used==-1);
        assert(subject.status && wcsstr(subject.status,L"codex.exe not found"));
        assert(subject.next==due+delay);
    }

    // A successful reading restores normal polling and resets the failure delay.
    clockNow=subject.next;
    connection.connect();
    connection.reply("{\"id\":1,\"result\":{}}\n"
                     "{\"id\":2,\"result\":{\"rateLimits\":{\"primary\":{\"usedPercent\":65,\"windowDurationMins\":10080}}}}\n");
    subject.tick();
    assert(subject.weekly.used==65 && !subject.status && subject.next==clockNow+1800000);

    // A CLI exit between polls must trigger recovery even with no request pending.
    connection.replies.close();
    ++clockNow;
    subject.tick();
    assert(!subject.server.process.h && subject.weekly.used==-1 && subject.next==clockNow+15000);
    assert(subject.status && !wcscmp(subject.status,L"Codex disconnected"));

    // A successful handshake alone does not reset backoff if the quota request fails.
    clockNow=subject.next;
    connection.connect();
    connection.reply("{\"id\":1,\"result\":{}}\n");
    subject.tick();
    assert(subject.waiting==2);
    connection.reply("{\"id\":2,\"error\":{\"message\":\"offline\"}}\n");
    subject.tick();
    assert(!subject.server.process.h && subject.waiting==0 && subject.next==clockNow+30000);

    // A reply without a weekly window is still a failed reading.
    clockNow=subject.next;
    connection.connect();
    connection.reply("{\"id\":1,\"result\":{}}\n{\"id\":2,\"result\":{\"rateLimits\":{}}}\n");
    subject.tick();
    assert(!subject.server.process.h && subject.weekly.used==-1 && subject.next==clockNow+60000);

    puts("Monitor timing tests passed");
}
