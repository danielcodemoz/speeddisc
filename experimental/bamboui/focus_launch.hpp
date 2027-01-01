#pragma once
// SpeedDisc local launch policy. An implicit activation can ONLY start the
// listed inspection, size estimate or read-only startup enumeration. Privileged actions are
// reviewed explicitly, never authorized by a command-line selection.
namespace focus_launch {
enum class AutoAction { None, Inspection, StartupList, Estimate };
enum class ReviewAction { Invalid, Wait, NeedConfirmation, NeedAdministrator,
                          Inspection, StartupList, ConfirmedChange, DeniedQA };
constexpr bool valid(int id) { return id>=1 && id<=19; }
constexpr bool inspection(int id) { return id==3 || id==15 || id==17; }
constexpr bool estimate(int id) {
    switch(id){
        case 1: case 2: case 4: case 5: case 6: case 7: case 8: case 10: case 18: return true;
        default:return false;
    }
}
constexpr bool startup(int id) { return id==14; }
constexpr bool mutates(int id,bool selectedStartup=false) {
    return valid(id) && !inspection(id) && (!startup(id)||selectedStartup);
}
constexpr bool requiresAdmin(int id,bool selectedStartup=false) {
    return mutates(id,selectedStartup) && id!=7 && id!=18;
}
constexpr AutoAction autoAction(int id,bool userGesture) {
    if(!userGesture) return AutoAction::None;
    if(estimate(id))return AutoAction::Estimate;
    if(inspection(id))return AutoAction::Inspection;
    if(startup(id))return AutoAction::StartupList;
    return AutoAction::None;
}
constexpr ReviewAction review(int id,bool selectedStartup,bool explicitConfirmation,
                              bool workerReady,bool busy,bool admin,bool qa){
    if(!valid(id))return ReviewAction::Invalid;
    if(!workerReady||busy)return ReviewAction::Wait;
    if(startup(id)&&!selectedStartup)return ReviewAction::StartupList;
    if(inspection(id))return ReviewAction::Inspection;
    if(qa)return ReviewAction::DeniedQA;
    if(!explicitConfirmation)return ReviewAction::NeedConfirmation;
    // A caller uses this for UAC + another review in the elevated session.
    // It is not authorization to auto-execute on entry into that session.
    if(requiresAdmin(id,selectedStartup)&&!admin)return ReviewAction::NeedAdministrator;
    return ReviewAction::ConfirmedChange;
}

// UI-thread state only. Selecting a card while the worker starts can queue
// one safe automatic operation; stale selections, navigation, failure, and
// cancellation clear it. A request is consumed once even if launch fails.
class PendingReadOnly {
    int id_=0;
public:
    void request(int id,bool userGesture=true){
        id_=autoAction(id,userGesture)==AutoAction::None?0:id;
    }
    void cancel(){id_=0;}
    bool pending()const{return id_!=0;}
    int tool()const{return id_;}
    AutoAction take(int visibleTool,bool inReview,bool connected,bool ready,bool busy,bool outcomeUnknown){
        if(!id_)return AutoAction::None;
        if(!inReview||visibleTool!=id_||outcomeUnknown||!connected){cancel();return AutoAction::None;}
        if(!ready||busy)return AutoAction::None;
        const auto action=autoAction(id_,true);
        cancel();
        return action;
    }
};
} // namespace focus_launch
