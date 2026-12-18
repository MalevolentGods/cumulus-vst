// Used only in a disposable OpenStudio profile. The device counters are
// cumulative, so preserve the baseline and every observation through stop.
function c6SaveTime(index) {
    return index*5+1.60;
}

function c6PollDelay(position, nextSave) {
    // Approach the trigger 50 ms early, allowing for bridge and timer latency.
    // Keep yielding to the UI and always recheck the actual transport position.
    const remainingMs = Math.floor((c6SaveTime(nextSave)-position)*1000);
    return Math.max(10, Math.min(200, remainingMs-50));
}

async function c6Journey({host,folder,id,result,report,wait,requireOK,seconds,presets,diagnose,copyControl,expectedOutput}) {
    const store=(await import("./index-DnKlv27O.js")).Gn;
    const tracks=[id,"8140189f-694e-4356-8782-935801a79b68"];
    const monitor="18cc7b70-e0d0-4141-a720-cb60116883fb";
    const tag=(await host.getAvailablePlugins()).find(p=>p.name==="C6Tag");
    if(!tag) throw Error("Missing tag insert");
    if(expectedOutput && result.before.outputDevice!==expectedOutput)
        throw Error("C6 requires Mac Studio Speakers in the private profile");
    await requireOK(host.applyAudioDeviceSetup({...result.before,sampleRate:96000,bufferSize:64}));
    await wait(500);
    result.device=(await host.getAudioDeviceSetup()).current;
    if(result.device.outputDevice!==result.before.outputDevice || result.device.sampleRate!==96000 || result.device.bufferSize!==64) throw Error("Device mismatch");
    result.fx=[];
    const ids=[...tracks,monitor];
    for(const [n,key] of ids.entries()) {
        if(!store.getState().tracks.some(t=>t.id===key)) throw Error("Track missing");
        await requireOK(host.setTrackVolume(key,-60));
        await requireOK(host.addTrackFX(key,n===2?tag.identifier:result.plugins[0].identifier,false));
        const fx=await host.getTrackFX(key);
        if(fx.length!==1 || fx[0].runtimeFault || fx[0].bypassed) throw Error("Insert failed");
        result.fx.push(fx[0]);
    }
    await report();
    for(const [n,key] of tracks.entries()) {
        for(let lane=0;lane<13;++lane) {
            const param="plugin_track_0_"+lane;
            const points=[];
            const add=(time,value)=>points.push({time,value});
            for(let t=0;t<=seconds+4;t++) {
                if(lane===12) {add(t,0);add(t+.2,1);add(t+.22,0);}
                else if(lane===11) add(t,Math.floor(t/5)%4/3);
                else if(lane===10) {
                    for(let j=0;j<8;j++) add(t+j*.005,1-j%2);
                } else if(lane===9) {add(t,0);add(t+.5,1);}
                else {
                    const v=(n+t+lane)%2;
                    add(t,[3,7,8].includes(lane)?.92+.06*v:lane===5?.95+.05*v:.18+.64*v);
                }
            }
            await requireOK(host.setAutomationPoints(key,param,JSON.stringify(points)));
            await requireOK(host.setAutomationMode(key,param,"read"));
        }
    }
    const write=(name,data)=>requireOK(host.saveJsonDocumentToFile(folder+"/"+name+".json",JSON.stringify(data)));
    await store.getState().goToStart();
    await store.getState().play();
    await wait(1000);
    const boundary = () => diagnose ? host.getAudioDebugSnapshot() : host.getRealtimeAudioTelemetry();
    result.start=await boundary();
    if(!result.start.transportPlaying || (diagnose && result.start.playbackClipCount!==3)) throw Error("Transport or clips");
    const start=performance.now();
    let toggle=0,quality=1,save=0;
    result.churn=0;
    result.qualities=0;
    result.saves=0;
    result.stalls=0;
    // Full debug snapshots are intrusive. Keep them out of qualification.
    if(diagnose) result.windows=[];
    async function snapshot() {
        const {lastCallbackCounter,playbackTracks}=await host.getAudioDebugSnapshot();
        return {lastCallbackCounter,playbackTracks:playbackTracks.map(
            ({trackId,pluginBusySkipCount})=>({trackId,pluginBusySkipCount}))};
    }
    async function observe(action,operation) {
        if(!diagnose) return operation();
        const before=await snapshot();
        const value=await operation();
        result.windows.push({action,before,after:await snapshot()});
        return value;
    }
    let serial=0;
    while(true) {
        const elapsed=(performance.now()-start)/1000;
        const sample=await host.getRealtimeAudioTelemetry();
        await write("samples/"+serial++,{elapsed,sample});
        if(!sample.transportPlaying) throw Error("Unexpected stop");
        if(elapsed>=seconds) break;
        if(copyControl && serial<=120) {
            const data=await observe("copy",()=>host.getPluginState(monitor,0,false));
            if(!data) throw Error("Missing copy control state");
            await write("copies/"+(serial-1),{data});
        }
        if(elapsed>=toggle*5) {
            if(toggle%2) await observe("close",()=>host.closeAllPluginWindows());
            else for(const key of tracks) await observe("open",()=>requireOK(host.openPluginEditor(key,0,false)));
            toggle++;
            result.churn++;
        }
        if(elapsed>=quality*20-1) {
            for(const key of tracks) await observe("quality",()=>requireOK(host.setPluginState(key,0,false,presets[quality%4])));
            quality++;
            result.qualities++;
        }
        // Freeze is high from .5 to the next whole transport second.
        if(sample.transportPosition>=c6SaveTime(save)) {
            const data=await observe("save",()=>Promise.all(tracks.map(key=>host.getPluginState(key,0,false))));
            if(data.some(s=>!s)) throw Error("Save failed");
            await write("states/"+save++,{elapsed,transport:sample.transportPosition,data});
            result.saves++;
            if(save%4===1) {
                // Stall web UI telemetry consumption while audio keeps running.
                await wait(250);
                result.stalls++;
            }
        }
        await wait(c6PollDelay(sample.transportPosition,save));
    }
    result.end=await boundary();
    result.samples=serial;
    await host.setTransportPlaying(false);
    if(!diagnose) {
        await wait(100);
        result.stopped=await host.getRealtimeAudioTelemetry();
        if(result.stopped.transportPlaying) throw Error("Transport did not stop");
    }
    await host.closeAllPluginWindows();
}
