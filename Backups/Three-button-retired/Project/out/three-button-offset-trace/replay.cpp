#include "core/alignment.hpp"
#include <iostream>
#include <iomanip>
using namespace alignvr;
int main(){
    Points saved;
    for(auto& p:saved) std::cin >> p.x >> p.y >> p.z;
    auto inputPose=[](){Pose p{};auto& q=p.orientation;auto& v=p.position;
        std::cin>>q.x>>q.y>>q.z>>q.w>>v.x>>v.y>>v.z;return p;};
    const Pose seat=inputPose(), finalSeat=inputPose(), nativeBaseline=inputPose();
    if (!std::cin || !goodPoints(saved)) return 1;
    auto transformPoint=[](Pose room,Vec v){return add(rotate(room.orientation,v),room.position);};
    Pose room=compose(finalSeat,inverse(seat));
    Points modeled{};
    for(unsigned i=0;i<3;i++) modeled[i]=transformPoint(room,saved[i]);
    std::cout<<std::fixed<<std::setprecision(6);
    auto report=[&](const char* caseName, const Points& current) {
        auto estimate=fitButtons(saved,current);
        if (!estimate) return false;
        float fitErr=0;
        for(unsigned i=0;i<3;i++) fitErr=std::max(fitErr,length(difference(transformPoint(*estimate,saved[i]),current[i])));
        Pose predicted=compose(*estimate,seat);
        std::cout<<caseName<<": max_button_residual_mm="<<1000*fitErr<<", seat_error_mm="<<1000*length(difference(predicted.position,finalSeat.position))
                 <<", yaw_error_deg="<<angle(predicted.orientation,finalSeat.orientation)*180.f/pi<<"\n";
        return true;
    };
    if(!report("pure_level_room_change",modeled))return 2;
    auto common=modeled;
    for(auto& p:common)p.x+=.005f;
    if(!report("illustrative_5mm_common_shift",common))return 3;
    auto one=modeled;one[2].z+=.005f;
    if(!report("illustrative_5mm_one_touch",one))return 4;
    const Pose corrected=compose(correction(nativeBaseline,finalSeat),finalSeat);
    std::cout<<"native_transform_roundtrip_mm="<<1000*length(difference(corrected.position,nativeBaseline.position))<<"\n";
}
