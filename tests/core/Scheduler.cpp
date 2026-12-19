#include "engine/Scheduler.h"
#include <vector>
#include <utility>
#include <cmath>

using namespace cumulus;
using Points=std::vector<std::pair<int,double>>;
static Queue lane(Points& p) {
    return {&p,[](void* source,int i,int& offset,double& value) {
        auto& v=static_cast<Points*>(source)->at(i);
        offset=v.first; value=v.second;
        return true;
    },int(p.size())};
}
int main() {
    Session s;
    Scheduler q;
    Points triggers={{0,1},{0,0},{0,1},{1,1},{2,0},{2,1}};
    Points bypass={{2,1},{3,0}}, ramp={{3,1.}};
    q.begin(4);
    q.bind(110,lane(triggers)); q.bind(112,lane(bypass)); q.bind(100,lane(ramp));
    for(int j=0;j<4;++j) {
        q.advance(s,j);
        if(q.presses!=2 || s.bypass!=(j==2) || std::abs(s.active.values[0]-(.4+.2*j))>1e-9) return 1;
    }
    q.begin(0);
    Points low={{0,0}};
    q.bind(110,lane(low)); q.advance(s,0);
    if(q.gate || q.presses!=2) return 2;
    q.begin(1);
    Points bad={{0,1},{0,0},{0,1}};
    q.bind(110,lane(bad)); q.advance(s,0);
    if(q.gate || q.invalid!=1 || q.presses!=2) return 3;
    q.begin(4);
    Points broken={{0,1},{2,NAN}};
    q.bind(110,lane(broken)); q.advance(s,0);
    if(q.gate || q.invalid!=2 || q.presses!=3) return 4;
    q.handoff.fill(true);
    s.active.values[0]=.7;
    s.active.values[1]=.5;
    Points position={{2,.4},{4,.8}},size={{4,.9}};
    q.begin(5);
    q.bind(100,lane(position)); q.bind(101,lane(size));
    constexpr double expected[]={.7,.7,.4,.6,.8};
    for(int i=0;i<5;++i) {
        q.advance(s,i);
        if(std::abs(s.active.values[0]-expected[i])>1e-9 || s.active.values[1]!=(i==4?.9:.5)) return 5;
    }
    // Beads additions: Sync switches at its offset, scatter, Tape and
    // Feedback boost ramp like the nine dials, Envelope too, and 120 is
    // outside the public range.
    Points sync={{1,1},{3,.2}},scatter={{0,.5},{4,1}},tape={{0,0},{4,.8}},boost={{2,.6}},outside={{0,1}};
    Points shape={{4,.1}};
    auto before=q.invalid;
    q.begin(5);
    q.bind(113,lane(sync)); q.bind(116,lane(scatter)); q.bind(117,lane(tape)); q.bind(118,lane(boost));
    q.bind(119,lane(shape));
    q.bind(120,lane(outside));
    if(q.invalid!=before+1) return 6;
    for(int i=0;i<5;++i) {
        q.advance(s,i);
        if(s.active.sync!=(i==1 || i==2) || std::abs(s.active.scatter[2]-(.5+.125*i))>1e-9) return 7;
        if(std::abs(s.active.tape-.2*i)>1e-9 || s.active.boost!=(i>=2?.6:0)) return 8;
        if(s.active.envelope!=(i>=4?.1:.5)) return 9;
    }
}
