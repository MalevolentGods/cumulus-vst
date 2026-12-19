#pragma once
#include "Session.h"
#include <cmath>
namespace cumulus {
struct Queue {
    void* source{};
    bool (*read)(void*,int,int&,double&){};
    int count{};
};
// Public parameter IDs are 100 through 119, one lane each.
inline constexpr int laneCount=20;
inline constexpr uint32_t lastParameter=100+laneCount-1;
// The nine dials, the three scatter controls, Tape, Feedback boost and
// Envelope ramp between points.
constexpr bool continuous(int lane) {return lane<9 || (lane>=14 && lane<laneCount);}
struct Scheduler {
    struct Lane {
        Queue queue;
        int next{},index{},before{};
        double value{},previous{};
        bool ready{};
    };
    std::array<bool,laneCount> handoff{};
    bool frozen{},gate{},crossing{};
    uint64_t triggers{};
    uint64_t invalid{};
    unsigned presses{};
    int frames{};
    Lane lanes[laneCount]{};
    void begin(int n);
    void bind(uint32_t id, Queue);
    void advance(Session&,int offset);
    static constexpr int order[]={12,11,13,0,1,2,3,4,5,6,7,8,9,10,14,15,16,17,18,19};
    // The value a continuous lane controls.
    static double& level(Sound& s,int id) {
        return id<9?s.values[id]:id==17?s.tape:id==18?s.boost:id==19?s.envelope:s.scatter[id-14];
    }
    void apply(Session& s,int id,double value) {
        handoff[id]=false;
        bool high=value>=.5;
        if(id<9) s.active.values[id]=value;
        else if(id==13) s.active.sync=high;
        else if(id>=14) level(s.active,id)=value;
        else if(id==12) s.bypass=high;
        else if(id==11) {
            auto mode=uint8_t(std::lround(value*3));
            if((s.active.mode==3)!=(mode==3)) {
                frozen=gate=false; crossing=true; presses=0;
            }
            s.active.mode=mode;
        } else if(id==9) frozen=high && !crossing;
        else {
            if(!s.bypass && high && !gate && presses<255) {++presses; ++triggers;}
            gate=high;
        }
    }
private:
    void fetch(Lane&);
};
}
