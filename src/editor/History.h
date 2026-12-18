#pragma once
#include "Controls.h"
namespace cumulus {
class History final : public VSTGUI::CView {
    Controller& owner;
    Display data;
    bool dragging=false;
    double initialY{},initialSize{};
    void move(VSTGUI::CPoint);
    void edit(int,double);
public:
    History(VSTGUI::CRect,Controller&);
    void update(const Display&);
    void draw(VSTGUI::CDrawContext*) override;
    void finish();
    void looseFocus() override;
    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseMoved(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseUp(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseCancel() override;
    void onKeyboardEvent(VSTGUI::KeyboardEvent&) override;
};
}
