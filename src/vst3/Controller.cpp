#include "Plugin.h"
namespace cumulus {
tresult Controller::initialize(FUnknown* host) {
    auto status=EditController::initialize(host);
    if(status!=kResultOk) return status;
    const TChar* names[]={STR16("Position"),STR16("Size"),STR16("Pitch"),STR16("Density"),
        STR16("Texture"),STR16("Dry/Wet"),STR16("Stereo Spread"),STR16("Feedback"),STR16("Reverb")};
    Sound defaults;
    for(int i=0;i<9;++i) {
        auto param=i==2 ? new RangeParameter(names[i],102,STR16("st"),-48,48,0) :
            new RangeParameter(names[i],100+i,STR16("%"),0,100,100*defaults.values[i]);
        param->setPrecision(2);
        parameters.addParameter(param);
    }
    parameters.addParameter(STR16("Freeze"),nullptr,1,0,ParameterInfo::kCanAutomate,109);
    parameters.addParameter(STR16("Trigger"),nullptr,1,0,ParameterInfo::kCanAutomate,110);
    auto mode=new StringListParameter(STR16("Mode"),111);
    for(auto label:{STR16("Granular"),STR16("Stretch"),STR16("Looping Delay"),STR16("Spectral")})
        mode->appendString(label);
    parameters.addParameter(mode);
    parameters.addParameter(STR16("Bypass"),nullptr,1,0,
        ParameterInfo::kCanAutomate|ParameterInfo::kIsBypass,112);
    // Beads additions (BEADS_UPDATE.md): tempo sync and per-grain scatter.
    parameters.addParameter(STR16("Sync"),nullptr,1,0,ParameterInfo::kCanAutomate,113);
    const TChar* scatter[]={STR16("Position Scatter"),STR16("Size Scatter"),STR16("Pitch Scatter")};
    for(int i=0;i<3;++i) {
        // Left of center drifts, right of center scatters each grain.
        auto param=new RangeParameter(scatter[i],114+i,STR16("%"),-100,100,0);
        param->setPrecision(1);
        parameters.addParameter(param);
    }
    // Tape character and Feedback boost, off at zero.
    for(auto [name,id]:{std::pair{STR16("Tape"),117},std::pair{STR16("Feedback Boost"),118}}) {
        auto param=new RangeParameter(name,ParamID(id),STR16("%"),0,100,0);
        param->setPrecision(1);
        parameters.addParameter(param);
    }
    // Grain Envelope: left percussive, right reverse, center the Texture shape.
    auto envelope=new RangeParameter(STR16("Envelope"),119,STR16("%"),-100,100,0);
    envelope->setPrecision(1);
    parameters.addParameter(envelope);
    return kResultOk;
}
}
namespace cumulus {
void Controller::synchronize(const Display& d) {
    for(int i=0;i<9;++i) setParamNormalized(100+i,d.values[i]);
    setParamNormalized(109,d.frozen);
    setParamNormalized(110,0);
    setParamNormalized(111,d.mode/3.);
    setParamNormalized(112,d.bypass);
    setParamNormalized(113,d.sync);
    for(int i=0;i<3;++i) setParamNormalized(114+i,d.scatter[i]);
    setParamNormalized(117,d.tape);
    setParamNormalized(118,d.boost);
    setParamNormalized(119,d.envelope);
    setDirty(true);
    if(componentHandler) componentHandler->restartComponent(kParamValuesChanged);
}
}
