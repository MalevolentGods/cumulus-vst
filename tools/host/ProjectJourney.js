// Executed inside a private OpenStudio copy. The app itself owns the lane
// recorder. Never seed its point arrays from expected automation.
async function runProject({host, folder, id, other, phase, wait, requireOK, result}) {
    const store=(await import("./index-DnKlv27O.js")).Gn;
    const get=()=>store.getState();
    const track=key=>get().tracks.find(t=>t.id===key);
    const effect=key=>[key,0,false];
    const state=key=>host.getPluginState(...effect(key));
    const edit=async(key,lane,value)=>requireOK(host.setPluginParameter(...effect(key),lane,value));
    const close=async()=>{await host.closeAllPluginWindows();await wait(100);};
    let serial=200;
    const action=async(action,x,y,delay=170)=>{
        await requireOK(host.saveJsonDocumentToFile(folder+"/action.json",
            JSON.stringify({action,serial:++serial,x,y})));
        await wait(delay);
    };
    const click=(x,y)=>action("click",x,y);
    const open=async key=>{await requireOK(host.openPluginEditor(...effect(key)));await wait(225);};
    const playing=async()=>{
        await get().goToStart();
        await get().play();
        await wait(450);
        if(!get().transport.isPlaying) throw Error("Transport failed to roll");
    };
    const save=async(name,data)=>requireOK(host.saveJsonDocumentToFile(folder+"/"+name+".json",JSON.stringify(data)));
    if(!track(id)||!track(other)) throw Error("Missing second track");
    if(phase==="record") {
        for(const key of [id,other]) {
            await edit(key,12,0);
            await edit(key,5,1);
        }
        await edit(other,0,.31);
        await playing();
        await wait(880);
        for(const key of [other,id]) {
            await open(key);
            await click(642,42);
            await click(643,582);
            await close();
        }
        await get().stop();
        await open(id);
        await wait(200);
        for(let i=0;i<12;++i) {
            const param="plugin_track_0_"+i;
            const laneId=get().addAutomationLane(id,param,result.params[i].name);
            if(!laneId) throw Error("No lane for "+param);
            get().setAutomationLaneMode(id,laneId,"touch");
        }
        get().setTrackAutomationWrite(id,true);
        await playing();
        await click(642,42);
        await action("diagonal",0,0,330);
        // Pitch, Density, Texture, Dry/Wet, Spread, Feedback and Reverb dials
        // (Grain also holds Envelope and Atmosphere Boost and Tape, left
        // untouched here).
        // Dry/Wet starts fully wet, so it is lowered; the others are raised.
        for(const [x,y,how] of [[381,418,"drag"],[519,418,"drag"],[656,418,"drag"],[72,620,"lower"],
                                [156,620,"drag"],[240,620,"drag"],[408,620,"drag"]])
            await action(how,x,y);
        await action("press",745,42);
        await action("release",745,42);
        await click(176,98);
        await click(642,42);
        // Touch mode returns the Freeze lane to its old value on release, so
        // the capture resumes for a moment. Keep playing past one capture
        // length (1.02 s) so the held audio is contiguous, not spliced.
        await wait(1250);
        await get().stop();
        await wait(450);
        await close();
        get().setTrackAutomationWrite(id,false);
        for(const lane of track(id).automationLanes) get().setAutomationLaneMode(id,lane.id,"read");
        await wait(250);
        result.lanes=track(id).automationLanes;
        await save("recorded-lanes",result.lanes);
        await edit(other,12,1);
        const projectTracks=[];
        for(const key of [other,id]) {
            const encoded=await state(key);
            await save("saved-"+key,{data:encoded});
            const t=track(key);
            const fx=(await host.getTrackFX(key))[0];
            projectTracks.push({id:key,name:t.name,type:"audio",volumeDB:0,pan:0,muted:false,
                inputType:"stereo",trackChannelCount:2,masterSendEnabled:true,
                trackFXPaths:[fx.pluginPath],trackFXTypes:["vst3"],trackFXStates:[encoded],
                inputFXPaths:[],midiClips:[],sends:[],
                clips:[{id:"silent-"+key,name:"Silent",filePath:folder+(key===id?"/material.wav":"/silence.wav"),
                    startTime:0,duration:8,offset:0,volumeDB:0,sampleRate:44100,sourceLength:8}],
                automationLanes:t.automationLanes,
                automationEnabled:true,automationReadEnabled:true,automationWriteEnabled:false});
        }
        const project={version:"1.2.0",projectName:"Held",projectSampleRate:44100,tempo:120,
            timeSignature:{numerator:4,denominator:4},tracks:projectTracks,masterFXPaths:[],
            masterFXStates:[],markers:[],regions:[],masterVolume:1};
        await requireOK(host.saveProjectToFile(folder+"/Held.osproj",JSON.stringify(project),false,0,""));
    } else {
        for(const key of [id,other]) await save(phase+"-"+key,{data:await state(key)});
        result.lanes=track(id).automationLanes;
        if(phase==="held") {
            await playing();
            await wait(6800);
            await get().stop();
        } else await requireOK(host.renderProject("master",0,6,folder+(phase==="candidate"?"/candidate.wav":"/held.wav"),"wav",44100,24,2,false,true,1000,false,[]));
        result.afterLanes=track(id).automationLanes;
    }
}
