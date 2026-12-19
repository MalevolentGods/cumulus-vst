#include "History.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include <cmath>
namespace cumulus {
using namespace VSTGUI;
History::History(CRect rect,Controller& controller):CView(rect),owner(controller) {
    setWantsFocus(true);
}
void History::update(const Display& snapshot) {
    data=snapshot;
    invalid();
}
void History::draw(CDrawContext* ctx) {
    auto box=getViewSize();
    double x=box.left,y=box.top,w=box.getWidth(),h=box.getHeight();
    auto fill=[&](double left,double top,double right,double bottom,CColor color){
        ctx->setFillColor(color);
        ctx->drawRect({left,top,right,bottom},kDrawFilled);
    };
    fill(x,y,x+w,y+h,{13,20,30,255});
    // Two faint cloud contours behind the capture, matching the header artwork.
    ctx->setDrawMode(kAntiAliasing);
    ctx->setFrameColor({40,58,84,255});
    ctx->setLineWidth(1);
    for(int i=0;i<2;++i) {
        if(auto path=VSTGUI::owned(ctx->createGraphicsPath())) {
            double base=y+h*(.78+.1*i);
            path->beginSubpath(x,base);
            path->addBezierCurve(x+w*.11,base-h*.2,x+w*.18,base-h*.08,x+w*.25,base-h*.2);
            path->addBezierCurve(x+w*.32,base-h*.45,x+w*.43,base-h*.4,x+w*.49,base-h*.2);
            path->addBezierCurve(x+w*.57,base-h*.5,x+w*.66,base-h*.45,x+w*.74,base-h*.22);
            path->addBezierCurve(x+w*.83,base-h*.38,x+w*.92,base-h*.25,x+w,base-h*.3);
            ctx->drawGraphicsPath(path,CDrawContext::kPathStroked);
        }
    }
    double valid=x+w*(1.-double(data.valid)/data.capacity);
    if(data.mode==3) {
        valid=x;
        for(unsigned i=0;i<data.capacity;++i) {
            double p=x+i*w/data.capacity;
            if(data.mask&(1u<<i)) fill(p,y,p+w/data.capacity-2,y+h,{34,51,67,255});
        }
    } else fill(valid,y,x+w,y+h,{34,51,67,255});
    for(int i=1;i<8;++i)
        fill(x+w*i/8,y,x+w*i/8+1,y+h,{57,70,87,255});
    fill(x,y+h*.5,x+w,y+h*.5+1,{91,112,130,255});
    double left=x+w*data.start,right=std::min(x+w,left+std::max(2.,w*data.width));
    fill(left,y,right,y+h,{53,91,95,255});
    for(size_t i=0;i<data.bins.size();++i) {
        double p=x+w*i/data.bins.size();
        if(p<valid || !data.bins[i]) continue;
        double height=.47*h*std::sqrt(data.bins[i]);
        fill(p,y+h*.5-height,p+1,y+h*.5+height,{150,223,207,255});
    }
    for(unsigned i=0;i<data.count;++i) {
        double p=x+std::clamp(double(data.voices[i]),0.,1.)*(w-2);
        fill(p,y+7,p+2,y+h-7,{255,192,112,235});
    }
    for(double p:{left,right-2}) fill(p,y,p+2,y+h,{225,246,247,255});
    fill(left,y,right,y+2,{225,246,247,255});
    fill(left,y+h-2,right,y+h,{225,246,247,255});
    setDirty(false);
}
}
