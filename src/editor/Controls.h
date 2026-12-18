#pragma once
#include "vst3/Plugin.h"
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/cslider.h"
namespace cumulus {
class Trigger final : public VSTGUI::CTextButton {
public:
    Trigger(const VSTGUI::CRect&,VSTGUI::IControlListener*);
    void releaseGate();
    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseUp(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseMoved(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    VSTGUI::CMouseEventResult onMouseCancel() override;
    void looseFocus() override;
};
}
namespace cumulus {
const char* listeningHint(int index);
}
namespace cumulus {
const char* modeName(int);
const char* qualityName(int);
const char* listeningHint(int index,int mode,bool frozen,bool tapped);
}
