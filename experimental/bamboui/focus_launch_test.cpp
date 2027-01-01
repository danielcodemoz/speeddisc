#include "focus_launch.hpp"
#include <cassert>
#include <iostream>
using namespace focus_launch;
int main(){
    for(int id=-2;id<=21;++id){
        const auto action=autoAction(id,true);
        if(id==3||id==15||id==17)assert(action==AutoAction::Inspection);
        else if(id==14)assert(action==AutoAction::StartupList);
        else if(id==1||id==2||id==4||id==5||id==6||id==7||id==8||id==10||id==18)assert(action==AutoAction::Estimate&&mutates(id));
        else assert(action==AutoAction::None);
        assert(autoAction(id,false)==AutoAction::None); // argv/preselection
    }
    for(int id=1;id<=19;++id){
        if(inspection(id)) {
            assert(review(id,false,false,true,false,false,true)==ReviewAction::Inspection);
            continue;
        }
        if(startup(id)){
            assert(review(id,false,false,true,false,false,true)==ReviewAction::StartupList);
            assert(review(id,true,false,true,false,true,false)==ReviewAction::NeedConfirmation);
            assert(review(id,true,true,true,false,false,false)==ReviewAction::NeedAdministrator);
            assert(review(id,true,true,true,false,true,false)==ReviewAction::ConfirmedChange);
            assert(review(id,true,true,true,false,true,true)==ReviewAction::DeniedQA);
            continue;
        }
        assert(review(id,false,false,true,false,true,false)==ReviewAction::NeedConfirmation);
        assert(review(id,false,true,true,false,true,true)==ReviewAction::DeniedQA);
        const auto expected=(id==7||id==18)?ReviewAction::ConfirmedChange:ReviewAction::NeedAdministrator;
        assert(review(id,false,true,true,false,false,false)==expected);
        assert(review(id,false,true,true,false,true,false)==ReviewAction::ConfirmedChange);
        assert(review(id,false,true,false,false,true,false)==ReviewAction::Wait);
    }
    PendingReadOnly q;
    q.request(3,false);assert(!q.pending());
    q.request(5);assert(q.pending());
    assert(q.take(5,true,true,true,false,false)==AutoAction::Estimate&&!q.pending());
    q.request(11);assert(!q.pending());
    q.request(3);assert(q.pending()&&q.tool()==3);
    assert(q.take(3,true,true,false,false,false)==AutoAction::None&&q.pending());
    assert(q.take(3,true,true,true,false,false)==AutoAction::Inspection&&!q.pending());
    assert(q.take(3,true,true,true,false,false)==AutoAction::None);
    q.request(14);assert(q.take(14,true,true,true,true,false)==AutoAction::None&&q.pending());
    assert(q.take(14,true,true,true,false,false)==AutoAction::StartupList&&!q.pending());
    q.request(15);assert(q.take(17,true,true,true,false,false)==AutoAction::None&&!q.pending());
    q.request(17);assert(q.take(17,false,true,true,false,false)==AutoAction::None&&!q.pending());
    q.request(17);assert(q.take(17,true,false,false,false,false)==AutoAction::None&&!q.pending());
    q.request(17);assert(q.take(17,true,true,true,false,true)==AutoAction::None&&!q.pending());
    q.request(3);q.cancel();assert(!q.pending());
    assert(review(99,false,true,true,false,true,false)==ReviewAction::Invalid);
    std::cout<<"SpeedDisc launch policy passed: 19 tools, safe auto-selection only, consent/admin/QA gates, stale-request cancellation\n";
}
