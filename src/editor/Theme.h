#pragma once
// Visual language shared with the MARBLS suite: dark panels with accent bars,
// arc dials and quiet cloud contour artwork. Drawing only; no audio state.
#include "vstgui/lib/cview.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/controls/cbuttons.h"
#include <string>

namespace cumulus::theme {
using VSTGUI::CColor;
constexpr CColor ground{18,26,41,255}, panel{24,32,51,255}, edge{39,50,74,255},
    well{29,42,63,255}, ink{231,238,249,255}, soft{199,211,230,255}, muted{154,168,192,255},
    mint{126,233,205,255}, lavender{182,164,255,255}, gold{255,191,115,255},
    coral{255,157,138,255}, button{34,43,64,255}, buttonEdge{44,56,82,255}, knob{15,22,37,255};

VSTGUI::SharedPointer<VSTGUI::CFontDesc> font(double size,bool bold=false);
void style(VSTGUI::CTextButton*,CColor text=ink,bool accent=false);

// Rounded panel with a coloured accent bar, a spaced title and a tagline.
class Panel final : public VSTGUI::CView {
    std::string title,tagline;
    CColor accent;
public:
    Panel(const VSTGUI::CRect&,const char* title,const char* tagline,CColor accent);
    void draw(VSTGUI::CDrawContext*) override;
};

// Arc dial: track, value arc, ticks and a pointer. Double-click restores the default.
class Dial final : public VSTGUI::CKnobBase {
    CColor accent;
    bool bipolar;
public:
    Dial(const VSTGUI::CRect&,VSTGUI::IControlListener*,int32_t tag,CColor accent,bool bipolar=false);
    void draw(VSTGUI::CDrawContext*) override;
    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint&,const VSTGUI::CButtonState&) override;
    CLASS_METHODS(Dial,CKnobBase)
};

// Overlapping circle outlines forming a cumulus, used for the logo and the Memory panel.
class Cloud final : public VSTGUI::CView {
    CColor stroke;
    bool logo;
public:
    Cloud(const VSTGUI::CRect&,CColor stroke,bool logo);
    void draw(VSTGUI::CDrawContext*) override;
};

// Faint isobar-like contours behind the header.
class Contours final : public VSTGUI::CView {
public:
    explicit Contours(const VSTGUI::CRect&);
    void draw(VSTGUI::CDrawContext*) override;
};
}
