#include "framework/translation_worker.hpp"
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace std::chrono_literals;
struct FakeEngine{
    inline static std::atomic<int> loads{0},closes{0},calls{0};
    inline static std::atomic<bool> blocked{false},entered{false};
    bool open(const std::string&,const std::string&,const std::string&,std::string&){++loads;return true;}
    void close(){++closes;}
    bool translate(const std::string& text,const std::string&,const std::string&,std::string& out,std::string&){
        ++calls;entered=true;
        while(blocked)std::this_thread::sleep_for(1ms);
        out="translated "+text;return true;
    }
};
#define CHECK(x) do{if(!(x)){std::cerr<<"FAIL "<<#x<<"\n";return 1;}}while(false)
int main(){
 using namespace sound_translation;
 Worker<FakeEngine> w(2,50ms);
 FakeEngine::blocked=true;
 auto first=w.submit({"model","cuda","en","es","first"});CHECK(first);
 for(int i=0;i<100&&!FakeEngine::entered;++i)std::this_thread::sleep_for(1ms);
 CHECK(FakeEngine::entered);
 auto second=w.submit({"model","cuda","en","fr","second"});
 auto third=w.submit({"model","cuda","en","ja","third"});
 auto overflow=w.submit({"model","cuda","en","es","overflow"});
 CHECK(second&&third&&!overflow);
 first->cancel();second->cancel();FakeEngine::blocked=false;
 CHECK(first->result.get().status=="cancelled");
 CHECK(second->result.get().status=="cancelled");
 auto r=third->result.get();CHECK(r.status=="ready"&&r.text=="translated third");
 CHECK(FakeEngine::loads==1&&FakeEngine::calls==2);
 auto again=w.submit({"model","cuda","en","es","again"});
 CHECK(again&&again->result.get().status=="ready"&&FakeEngine::loads==1);
 for(int i=0;i<200&&FakeEngine::closes==0;++i)std::this_thread::sleep_for(1ms);
 CHECK(FakeEngine::closes>=1);
 auto fresh=w.submit({"model","cuda","en","es","fresh"});
 CHECK(fresh&&fresh->result.get().status=="ready"&&FakeEngine::loads==2);
 auto alternate=w.submit({"model","cuda","en","es","backend","hymt"});
 CHECK(alternate&&alternate->result.get().status=="ready"&&FakeEngine::loads==3);
 CHECK(!w.submit({"model","cuda","en","es",std::string(8193,'a')}));
 std::cout<<"SOUND_TRANSLATION_WORKER_PASS=1\n";
}
