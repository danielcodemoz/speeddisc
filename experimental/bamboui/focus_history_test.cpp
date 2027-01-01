// Pure synthetic checks. Never enables persistence or touches the registry.
#include "focus_history.hpp"
#include <cassert>
#include <atomic>
#include <iostream>
#include <thread>
using namespace focus_history;

int main() {
    Store s(false);
    constexpr Seconds start = 1700000000;
    assert(s.load());
    assert(!s.due(start));
    assert(!s.append({start, 0, Completed, 10}));
    assert(!s.append({start, 1, Completed, -1}));
    assert(!s.append({start, 1, Completed, 10, -2}));
    for (int i=0; i<110; ++i)
        assert(s.append({start+i, 1, Completed, i, i == 109 ? 1234 : -1}));
    auto snap = s.snapshot();
    assert(snap.records.size() == maxRecords);
    assert(snap.records.front().timestamp == start+109);
    assert(snap.records.front().bytesFreed == 1234);
    assert(snap.records.back().timestamp == start+10);
    auto text = encode(snap);
    Snapshot decoded;
    assert(decode(text, decoded));
    assert(encode(decoded) == text);
    assert(!decode(text+"invalid", decoded));
    assert(!decode(text+" ", decoded));
    assert(!decode(text+std::string(1,'\0'), decoded));
    assert(!decode("SDH1 0 0 101\n", decoded));
    assert(!decode("SDH1 0 1 0\n", decoded));
    assert(!decode("SDH1 0 0 1\n1700000000 1 999 1 -1\n", decoded));
    assert(!decode(std::string(maxEncodedBytes+1, '0'), decoded));
    assert(encode(decoded) == text);
    assert(s.setSchedule(Daily,start));
    assert(s.setSchedule(Daily,start+10));
    assert(s.snapshot().nextDue == start+86400);
    assert(!s.claimDue(start+86399));
    assert(s.due(start+86400));
    std::atomic<int> claims{0};
    std::thread a([&](){if(s.claimDue(start+86400)) ++claims;});
    std::thread b([&](){if(s.claimDue(start+86400)) ++claims;});
    a.join(); b.join();
    assert(claims == 1);
    assert(!s.due(start+86400));
    assert(s.claimDue(start+1000000));
    assert(!s.claimDue(start+1000000));
    assert(s.snapshot().nextDue == start+1000000+86400);
    assert(s.setSchedule(Weekly,start+1000000));
    assert(s.snapshot().nextDue == start+1000000+604800);
    assert(!s.setSchedule(3,start));
    assert(s.setSchedule(Off,start+1000000));
    assert(!s.claimDue(start+9999999));
    assert(s.snapshot().nextDue == 0);
    assert(!displayTime(start).empty());
    assert(std::string(statusLabel(Completed,true)) == "Completed");
    std::thread c([&](){for(int i=0;i<20;++i) assert(s.append({start+i,2,Issues,1}));});
    std::thread d([&](){for(int i=0;i<20;++i) assert(s.append({start+i,3,Failed,1}));});
    c.join(); d.join();
    assert(s.snapshot().records.size() == maxRecords);
    int count=0;
    for(auto& r : s.snapshot().records) if(r.tool==2 || r.tool==3) ++count;
    assert(count == 40);
    std::cout << "History synthetic checks passed\n";
}
