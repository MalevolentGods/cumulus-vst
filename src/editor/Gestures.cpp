#include "History.h"
#include "vstgui/lib/cframe.h"
namespace cumulus {
using namespace VSTGUI;
void History::edit(int id,double value) {
    value=std::clamp(value,0.,1.);
    owner.setParamNormalized(id,value);
    owner.performEdit(id,value);
}
void History::move(CPoint point) {
    const auto& bounds=getViewSize();
    double size=std::clamp(initialSize+(initialY-point.y)/bounds.getHeight(),0.,1.);
    auto limits=region(0,size,owner.getParamNormalized(102),data.quality);
    double x=(point.x-bounds.left)/bounds.getWidth();
    double position=(1.-limits.width*.5-x)/limits.travel;
    if(data.mode==3) position=(x-data.width*.5)/(1.-data.width);
    if(data.mode==1) position=1.-x;
    if(data.mode==2) {
        if(data.tap && !data.frozen) position=owner.getParamNormalized(100);
        else if(data.frozen) position=((1.-x-data.width*.5)*data.capacity-64.)/((data.capacity-64)*.9375);
        else position=(1.-x)*data.capacity/(data.capacity-64);
    }
    // One timestamp per pair, including when the host samples a long drag.
    bool grouped=owner.startGroupEdit()==kResultOk;
    edit(100,position);
    edit(101,size);
    if(grouped) owner.finishGroupEdit();
}
CMouseEventResult History::onMouseDown(CPoint& p,const CButtonState& buttons) {
    if(!(buttons&kLButton) || dragging) return kMouseEventNotHandled;
    getFrame()->setFocusView(this);
    dragging=true;
    initialY=p.y;
    initialSize=owner.getParamNormalized(101);
    bool grouped=owner.startGroupEdit()==kResultOk;
    owner.beginEdit(100);
    owner.beginEdit(101);
    if(grouped) owner.finishGroupEdit();
    move(p);
    return kMouseEventHandled;
}
CMouseEventResult History::onMouseMoved(CPoint& p,const CButtonState& buttons) {
    if(!dragging) return kMouseEventNotHandled;
    if(buttons&kLButton) move(p);
    else finish();
    return kMouseEventHandled;
}
void History::finish() {
    if(!dragging) return;
    dragging=false;
    bool grouped=owner.startGroupEdit()==kResultOk;
    owner.endEdit(100);
    owner.endEdit(101);
    if(grouped) owner.finishGroupEdit();
}
CMouseEventResult History::onMouseUp(CPoint&,const CButtonState&) {return onMouseCancel();}
CMouseEventResult History::onMouseCancel() {finish(); return kMouseEventHandled;}
void History::looseFocus() {finish(); CView::looseFocus();}
void History::onKeyboardEvent(KeyboardEvent& e) {
    if(e.type!=EventType::KeyDown || dragging) return;
    int id;
    double delta;
    switch(e.virt) {
        case VirtualKey::Left: id=100; delta=.01; break;
        case VirtualKey::Right: id=100; delta=-.01; break;
        case VirtualKey::Up: id=101; delta=.01; break;
        case VirtualKey::Down: id=101; delta=-.01; break;
        default: return;
    }
    if(id==100 && data.mode==3) delta=-delta;
    owner.beginEdit(id);
    edit(id,owner.getParamNormalized(id)+delta);
    owner.endEdit(id);
    e.consumed=true;
}
}
