#include "Theme.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cgradient.h"
#include "vstgui/lib/cframe.h"
#include <cmath>

namespace cumulus::theme {
using namespace VSTGUI;
namespace {
constexpr double pi=3.14159265358979323846;
CPoint polar(CPoint c,double degrees,double radius) {
    double a=degrees*pi/180;
    return {c.x+radius*std::cos(a),c.y+radius*std::sin(a)};
}
void stroke(CDrawContext* ctx,CGraphicsPath* path,CColor color,double width) {
    ctx->setFrameColor(color);
    ctx->setLineWidth(width);
    ctx->setLineStyle(CLineStyle(CLineStyle::kLineCapRound,CLineStyle::kLineJoinRound));
    ctx->drawGraphicsPath(path,CDrawContext::kPathStroked);
}
}

SharedPointer<CFontDesc> font(double size,bool bold) {
    return makeOwned<CFontDesc>(kSystemFont->getName(),size,bold?kBoldFace:kNormalFace);
}

void style(CTextButton* b,CColor text,bool accent) {
    auto fill=accent?mint:button;
    b->setGradient(CGradient::create(0,1,fill,fill));
    b->setGradientHighlighted(CGradient::create(0,1,mint,mint));
    b->setFrameColor(accent?mint:buttonEdge);
    b->setFrameColorHighlighted(mint);
    b->setTextColor(accent?CColor{15,23,38,255}:text);
    b->setTextColorHighlighted({15,23,38,255});
    b->setRoundRadius(7);
    b->setFrameWidth(1);
    b->setFont(font(13,true));
}

Panel::Panel(const CRect& r,const char* t,const char* tag,CColor a):CView(r),title(t),tagline(tag),accent(a) {
    setMouseEnabled(false);
}
void Panel::draw(CDrawContext* ctx) {
    auto box=getViewSize();
    box.inset(.5,.5);
    if(auto path=owned(ctx->createGraphicsPath())) {
        path->addRoundRect(box,12);
        ctx->setFillColor(panel);
        ctx->drawGraphicsPath(path,CDrawContext::kPathFilled);
        stroke(ctx,path,edge,1);
    }
    if(!title.empty()) {
        ctx->setFillColor(accent);
        ctx->drawRect({box.left+16,box.top+15,box.left+19,box.top+29},kDrawFilled);
        std::string spaced;
        for(char c:title) {spaced+=c; spaced+=' ';}
        ctx->setFont(font(13,true));
        ctx->setFontColor(ink);
        ctx->drawString(spaced.c_str(),CRect(box.left+26,box.top+12,box.right-16,box.top+32),kLeftText);
        ctx->setFont(font(12));
        ctx->setFontColor(muted);
        ctx->drawString(tagline.c_str(),CRect(box.left+28,box.top+32,box.right-16,box.top+50),kLeftText);
    }
    setDirty(false);
}

Dial::Dial(const CRect& r,IControlListener* l,int32_t tag,CColor a,bool b):
    CKnobBase(r,l,tag,nullptr),accent(a),bipolar(b) {
    setStartAngle(float(3*pi/4));
    setRangeAngle(float(3*pi/2));
    setWantsFocus(true);
}
void Dial::draw(CDrawContext* ctx) {
    auto box=getViewSize();
    CPoint c=box.getCenter();
    double r=box.getWidth()*.5-8;
    auto arc=[&](double from,double to,CColor color,double width) {
        if(std::abs(to-from)<.3) return;
        if(auto path=owned(ctx->createGraphicsPath())) {
            CRect ring(c.x-r,c.y-r,c.x+r,c.y+r);
            path->addArc(ring,std::min(from,to),std::max(from,to),true);
            stroke(ctx,path,color,width);
        }
    };
    double v=getValueNormalized(),start=135,end=135+270*v;
    ctx->setDrawMode(kAntiAliasing);
    if(auto path=owned(ctx->createGraphicsPath())) {
        for(int i=0;i<=10;++i) {
            double a=135+27*i;
            path->beginSubpath(polar(c,a,r+5));
            path->addLine(polar(c,a,r+7.5));
        }
        stroke(ctx,path,{58,71,102,255},1.5);
    }
    arc(135,405,{42,53,80,255},5);
    arc(bipolar?270:start,end,accent,5);
    if(auto path=owned(ctx->createGraphicsPath())) {
        double k=r-11;
        path->addEllipse(CRect(c.x-k,c.y-k,c.x+k,c.y+k));
        ctx->setFillColor(knob);
        ctx->drawGraphicsPath(path,CDrawContext::kPathFilled);
        stroke(ctx,path,getFrame() && getFrame()->getFocusView()==this?accent:buttonEdge,1);
    }
    if(auto path=owned(ctx->createGraphicsPath())) {
        path->beginSubpath(polar(c,end,(r-11)*.35));
        path->addLine(polar(c,end,(r-11)*.85));
        stroke(ctx,path,accent,3);
    }
    setDirty(false);
}
CMouseEventResult Dial::onMouseDown(CPoint& where,const CButtonState& buttons) {
    if(buttons.isLeftButton() && buttons.isDoubleClick()) {
        beginEdit();
        setValue(getDefaultValue());
        valueChanged();
        endEdit();
        invalid();
        return kMouseEventHandled;
    }
    return CKnobBase::onMouseDown(where,buttons);
}

Cloud::Cloud(const CRect& r,CColor s,bool l):CView(r),stroke(s),logo(l) {setMouseEnabled(false);}
void Cloud::draw(CDrawContext* ctx) {
    auto box=getViewSize();
    double s=box.getWidth()/52,x=box.left,y=box.top;
    auto circle=[&](double cx,double cy,double r,CColor color) {
        if(auto path=owned(ctx->createGraphicsPath())) {
            path->addEllipse(CRect(x+(cx-r)*s,y+(cy-r)*s,x+(cx+r)*s,y+(cy+r)*s));
            theme::stroke(ctx,path,color,logo?1.2:1);
        }
    };
    ctx->setDrawMode(kAntiAliasing);
    CColor faint=stroke;
    faint.alpha=logo?255:110;
    if(logo) circle(26,26,24.5,{58,71,102,255});
    for(auto [cx,cy,r]:{std::tuple{18.,30.,8.},{26.,22.,10.},{35.,29.,8.}}) circle(cx,cy,r,faint);
    faint.alpha=logo?255:70;
    for(auto [cx,cy,r]:{std::tuple{26.,31.,7.},{20.,22.,6.},{33.,21.,6.}}) circle(cx,cy,r,faint);
    if(logo) {
        ctx->setFrameColor(mint);
        ctx->setLineWidth(1.2);
        ctx->drawLine(CPoint(x+10*s,y+36*s),CPoint(x+42*s,y+36*s));
    }
    setDirty(false);
}

Contours::Contours(const CRect& r):CView(r) {setMouseEnabled(false);}
void Contours::draw(CDrawContext* ctx) {
    auto box=getViewSize();
    double x=box.left,y=box.top;
    ctx->setDrawMode(kAntiAliasing);
    CColor line=mint;
    line.alpha=30;
    for(int i=0;i<3;++i) {
        double d=30.*i;
        if(auto path=owned(ctx->createGraphicsPath())) {
            path->beginSubpath(x+300+d,y+122);
            path->addBezierCurve(x+340+d,y+60+i*18,x+400+d*.5,y+70+i*16,x+430+d*.2,y+90+i*12);
            path->addBezierCurve(x+450+d*.2,y+40+i*22,x+530-d*.3,y+30+i*24,x+560-d*.4,y+80+i*14);
            path->addBezierCurve(x+590-d*.4,y+50+i*20,x+650-d*.6,y+60+i*18,x+660-d*.7,y+112+i*4);
            stroke(ctx,path,line,1);
        }
    }
    for(int i=0;i<2;++i) {
        double d=24.*i;
        if(auto path=owned(ctx->createGraphicsPath())) {
            path->beginSubpath(x+600+d,y+60+i*2);
            path->addBezierCurve(x+640+d,y+20+i*14,x+700,y+24+i*14,x+720-d*.2,y+50+i*8);
            path->addBezierCurve(x+750-d*.2,y+14+i*18,x+820-d,y+18+i*18,x+840-d,y+60+i*2);
            stroke(ctx,path,line,1);
        }
    }
    setDirty(false);
}
}
