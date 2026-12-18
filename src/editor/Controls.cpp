#include "Controls.h"
namespace cumulus {
using namespace VSTGUI;
Trigger::Trigger(const CRect& box,IControlListener* listener):
    CTextButton(box,listener,110,"Trigger") {}
CMouseEventResult Trigger::onMouseDown(CPoint&,const CButtonState& buttons) {
    if(!(buttons&kLButton) || getValueNormalized()>0 || isEditing()) return kMouseEventNotHandled;
    beginEdit();
    setValueNormalized(1);
    valueChanged();
    invalid();
    return kMouseEventHandled;
}
void Trigger::releaseGate() {
    if(!isEditing()) return;
    setValueNormalized(0);
    valueChanged();
    endEdit();
    invalid();
}
CMouseEventResult Trigger::onMouseMoved(CPoint& point,const CButtonState& buttons) {
    if(!(buttons&kLButton) || !getViewSize().pointInside(point)) releaseGate();
    return kMouseEventHandled;
}
CMouseEventResult Trigger::onMouseUp(CPoint&,const CButtonState&) {
    return onMouseCancel();
}
CMouseEventResult Trigger::onMouseCancel() {releaseGate();return kMouseEventHandled;}
void Trigger::looseFocus() {releaseGate();CTextButton::looseFocus();}
}
namespace cumulus {
const char* listeningHint(int index) {
    constexpr const char* hints[]={"Move from recent audio toward older sounds.",
    "Lengthen each grain.","Transpose individual grains. Double-click for unison.",
    "Regular on the left, manual in the center, random on the right.",
    "Shape grain edges. Above 75% adds diffusion.","Balance the original and granular sound.",
    "Scatter grains across the stereo field.","Feed grains back into the recording.",
    "Increase the space around the grains."};
    return hints[index];
}
}
namespace cumulus {
const char* modeName(int i) {
    static const char* names[]={"Granular","Stretch","Looping Delay","Spectral"};
    return names[i];
}
const char* qualityName(int i) {
    static const char* names[]={"Standard stereo","Standard mono","Reduced stereo","Reduced mono"};
    return names[i];
}
const char* listeningHint(int index,int mode,bool frozen,bool tapped) {
    if(mode==0 || index==5 || index>=7) return listeningHint(index);
    if(index==6) return "Stereo spread is inactive here. Granular restores your setting.";
    if(mode==3) {
        static const char* hints[]={"Move between stored spectra.","Warp the frequency scale.",
            "Transpose the stored spectrum.","Change refresh rate and phase scatter.",
            "Reshape the balance of quiet and loud frequencies."};
        return hints[index];
    }
    if(index==3) return "Smear transients with diffusion.";
    if(index==4) return "Low-pass on the left, neutral in the middle, high-pass on the right.";
    if(mode==1) {
        if(index==0) return "Set the sweep destination. Trigger sets the sweep time.";
        if(index==1) return "Change the length of the stretch windows.";
        return "Tune the sound independently of the sweep.";
    }
    if(index==0) return frozen?"Move the loop start.":tapped?"Taps override the free delay.":"Move the delay read head.";
    if(index==1) return frozen && !tapped?"Lengthen the frozen loop.":"Change the pitch-shifter window.";
    return frozen && !tapped?"Change loop speed and pitch together.":"Shift pitch independently of delay time.";
}
}
