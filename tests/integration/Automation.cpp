#include "Rig.h"

void automationModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    // Compare both sides of a split, including wraparound, repeated
    // one-frame calls, delayed bypass and an active wet tail.
    for(int rate:{44100,48000,96000}) for(int mode=0;mode<4;++mode) {
        Rig whole(factory,info,rate),split(factory,info,rate);
        for(int k=0;k<400;++k) {
            for(auto r:{&whole,&split}) {
                if(!k) r->point(111,mode/3.);
                r->point(105,(k%7)/6.);
                if(k%23==0) r->point(112,(k/23)%2);
                if(k%61==0) r->point(109,(k/61)%2);
            }
            whole.run(64,.14f,k*64,true);
            for(int pos=0;pos<64;) {
                constexpr int first[]={1,2,3,4,63};
                int n=k%6==5?1:pos?64-pos:first[k%6];
                split.run(n,.14f,k*64+pos,true);
                for(int i=0;i<n;++i) for(int c=0;c<2;++c)
                    VERIFY(whole.sample(pos+i,c)==split.sample(i,c));
                pos+=n;
            }
        }
    }
    // Cold automation can arrive in any queue order. Switching into
    // Spectral clears Freeze and leaves Position and the gate visible.
    {
        Rig r(factory,info,96000);
        r.point(109,1); r.point(110,1); r.point(100,.15); r.point(105,1);
        r.point(103,.96); r.point(108,.75); r.point(107,.78); r.point(111,1);
        r.run(1);
        VERIFY(r.status("mode")==3 && !r.status("frozen") && r.status("gate"));
        VERIFY(r.status("position")==150000 && !r.status("bins"));
        r.render(30000,.17f,63);
        auto bins=r.status("bins");
        auto selection=r.status("selection");
        VERIFY(bins>0);
        for(int i=0;i<4;++i) {
            r.point(100,i%2?.15:.85); r.run(1);
            VERIFY(r.status("bins")==bins && (r.status("selection")==selection)==bool(i%2));
        }
    }
    // A short edit is immediately visible, even if all audio is queued.
    {
        Rig r(factory,info,96000);
        r.point(109,1); r.point(100,.72); r.point(111,1); r.run(1);
        VERIFY(r.status("mode")==3 && !r.status("frozen") && r.status("position")==720000);
        r.render(6400,.13f,64);
        for(int i=0;i<16;++i) {
            r.point(109,1); r.run(1);
            VERIFY(r.status("frozen"));
            r.point(100,i/16.); r.run(1);
            VERIFY(r.status("position")==62500*i && r.status("frozen"));
            r.point(109,0); r.run(1);
            VERIFY(!r.status("frozen"));
            r.run(61,.09f);
        }
        r.point(100,.9,1); r.run(1);
        VERIFY(r.status("invalid")==1 && r.status("position")==937500);
        r.point(100,.3); r.run(1);
        VERIFY(r.status("position")==300000);
    }
    for(int block:{1,7,64,128}) for(int n:{3,32,40}) {
        Rig a(factory,info,96000),b(factory,info,96000);
        a.point(103,.5); a.run(0);
        for(int pos=0;pos<128;pos+=block) {
            for(int j=0;j<std::min(block,128-pos);++j) {
                int i=pos+j;
                if(i<2*n) a.point(110,!(i%2),j);
                a.point(100,i/127.,j);
            }
            a.run(std::min(block,128-pos));
            b.run(std::min(block,128-pos));
        }
        VERIFY(a.status("starts")==std::min(n,32));
        VERIFY(a.status("drops")==std::max(n-32,0));
        VERIFY(b.status("drops")==0);
        a.render(96000);
        VERIFY(a.status("starts")==std::min(n,32));
        a.point(110,1); a.point(110,1,1); a.run(128);
        VERIFY(a.status("starts")==std::min(n,32)+1);
        a.point(110,0); a.run(0);
        a.point(112,1); a.point(110,1); a.point(110,0,1); a.point(112,0,2);
        a.run(128);
        VERIFY(a.status("starts")==std::min(n,32)+1);
        a.point(103,NAN); a.point(105,1,500); a.run(64);
        VERIFY(a.status("invalid")>=2);
    }
    Rig a(factory,info),b(factory,info);
    a.render(60000,.1); b.render(60000,.1);
    for(int k=0;k<100;++k) {
        a.point(105,k%2,127);
        double prev=k?1-k%2:.45;
        for(int j=0;j<128;++j) b.point(105,prev+(k%2-prev)*(j+1)/128.,j);
        a.run(128,.2); b.run(128,.2);
        for(int j=0;j<128;++j) VERIFY(std::abs(a.sample(j)-b.sample(j))<1e-6);
    }
}

// Short functional stress for fast changes. The paced C6 deadline and
// retention measurements run separately on qualification hardware.
void stressModule(const VST3::Hosting::PluginFactory& factory,const VST3::Hosting::ClassInfo& info) {
    Rig a(factory,info,96000),b(factory,info,96000);
    double energy=0;
    for(int block=0;block<3000;++block) {
        for(Rig* r:{&a,&b}) {
            int frame=block*64;
            for(int j=0;j<64;++j) {
                double ramp=((frame+j)%8192)/8192.;
                for(int i=0;i<9;++i)
                    r->point(100+i,i==3?.98:i>=7?.94:ramp,j);
                if(j<8) r->point(110,!(j%2),j);
            }
            r->point(109,(block/300)%2);
            r->point(112,block%73==3);
            r->run(64,r==&a?.08:.06,frame,true);
            energy+=std::abs(r->sample(31));
        }
    }
    VERIFY(energy>1 && !a.status("invalid") && !b.status("invalid"));
    VERIFY(a.status("starts") && b.status("starts") && a.status("drops") && b.status("drops"));
}
