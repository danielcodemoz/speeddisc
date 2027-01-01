// SpeedDisc Focus health tests. No repairs, no output of machine details.
#include "health.hpp"
#include <cassert>
#include <iostream>
using namespace focus_health;
using Clock=std::chrono::steady_clock;
const Finding& pick(const std::vector<Finding>& f,const char* key){
    for(const auto& x:f) if(x.key==key) return x;
    assert(false);return f.front();
}
int main(){
    auto unknown=evaluate({});
    assert(unknown.size()==4);
    for(const auto& x:unknown) assert(x.severity==3);
    Sample s;
    s.ram_known=true;s.ram_total=32*GiB;s.ram_available=14*GiB;s.memory_load=56;
    s.disk_known=true;s.disk_total=512*GiB;s.disk_available=120*GiB;
    s.uptime_known=true;s.uptime_ms=100ULL*24*60*60*1000;
    s.restart=Sample::Restart::NoIndicator;
    auto f=evaluate(s);
    for(const auto& x:f) assert(x.severity==0);
    s.ram_available=0;s.memory_load=96;s.disk_available=GiB/2;
    s.restart=Sample::Restart::Pending;
    f=evaluate(s);
    assert(pick(f,"memory").severity==2 && pick(f,"memory").tool==15);
    assert(pick(f,"disk").severity==2 && pick(f,"disk").tool==17);
    assert(pick(f,"uptime").severity==0);
    assert(pick(f,"restart").severity==1 && pick(f,"restart").tool==0);
    s.ram_available=33*GiB;s.disk_available=513*GiB;
    f=evaluate(s);
    assert(pick(f,"memory").severity==3 && pick(f,"disk").severity==3);
    // Huge drive: low percentage alone is not enough to imply too little space.
    s.disk_total=4000*GiB;s.disk_available=70*GiB;
    assert(pick(evaluate(s),"disk").severity==0);
    s.ram_total=32*GiB;s.ram_available=2*GiB;s.memory_load=90;
    s.disk_total=512*GiB;s.disk_available=7*GiB;s.restart=Sample::Restart::Pending;
    f=evaluate(s);
    assert(pick(f,"memory").severity==1 && pick(f,"disk").severity==1);
    AlertPolicy policy;
    auto now=Clock::now();
    assert(policy.observe(f,now).empty());
    auto a=policy.observe(f,now+std::chrono::seconds(90));
    assert(a.size()==3);policy.mark_delivered(a,now+std::chrono::seconds(90));
    assert(policy.observe(f,now+std::chrono::seconds(165)).empty());
    s.ram_available=GiB/4;s.memory_load=97;
    auto critical=evaluate(s);
    assert(policy.observe(critical,now+std::chrono::seconds(180)).empty());
    a=policy.observe(critical,now+std::chrono::seconds(270));
    assert(a.size()==1 && a.front().key=="memory" && a.front().severity==2);
    policy.mark_delivered(a,now+std::chrono::seconds(270));
    // Read failure doesn't resolve active alerts.
    assert(policy.observe(unknown,now+std::chrono::seconds(360)).empty());
    assert(policy.observe(critical,now+std::chrono::seconds(450)).empty());
    assert(policy.observe(critical,now+std::chrono::seconds(540)).empty());
    // Actual recovery permits recurrence only after cooldown.
    auto healthy=s;healthy.ram_available=12*GiB;healthy.memory_load=60;
    healthy.disk_available=100*GiB;healthy.restart=Sample::Restart::NoIndicator;
    assert(policy.observe(evaluate(healthy),now+std::chrono::seconds(630)).empty());
    assert(policy.observe(critical,now+std::chrono::seconds(720)).empty());
    assert(policy.observe(critical,now+std::chrono::seconds(810)).empty());
    a=policy.observe(critical,now+std::chrono::hours(2));
    assert(a.size()==3);
    auto live=scan();assert(live.size()==4);
#ifndef _WIN32
    for(const auto& x:live) assert(x.severity==3);
#endif
    Monitor monitor;monitor.start(true);assert(monitor.enabled());
    const auto deadline=Clock::now()+std::chrono::seconds(5);
    while(monitor.latest().empty() && Clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    assert(monitor.latest().size()==4);
    const auto before=Clock::now();monitor.stop();
    assert(!monitor.enabled() && Clock::now()-before<std::chrono::seconds(2));
    monitor.start(false);assert(monitor.enabled());monitor.stop();
    std::cout<<"health policy, read-only scan, and monitor start/stop passed\n";
}
