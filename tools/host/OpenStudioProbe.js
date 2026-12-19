// T018 and T031. Runs beside the normal UI in a disposable copy of OpenStudio.
async function probe({folder, phase, audio, id, other, seconds, presets, diagnose, copyControl, expectedOutput}) {
    const wait = ms => new Promise(done => setTimeout(done, ms));
    await wait(3500);
    const host = window.__JUCE__.backend;
    const result = {phase};
    const report = () => host.saveJsonDocumentToFile(folder + "/" + phase + ".json", JSON.stringify(result));
    const project = folder + "/CumulusProbe.osproj";
    const fx = [id, 0, false];
    const requireOK = async promise => {
        const ok = await promise;
        if (!ok || ok.success === false) throw Error(JSON.stringify(ok));
    };
    const current = async () => (await host.getAudioDeviceSetup()).current;
    const play = async ms => {
        await host.setTransportPosition(0);
        await host.setTransportPlaying(true);
        await wait(ms);
    };
    let restore = false;
    try {
        result.before = await current();
        await report();
        result.plugins = (await host.getAvailablePlugins()).filter(p => p.name === "Cumulus");
        if (result.plugins.length !== 1) throw Error("Expected one candidate");
        if (phase === "c6") {
            restore=true;
            await c6Journey({host,folder,id,result,report,wait,requireOK,seconds,presets,diagnose,copyControl,expectedOutput});
            result.done=true;
            return;
        }
        if (phase === "c6restore") {
            result.original=await current();
            result.before=originalDevice;
            restore=true;
            return;
        }
        if (phase === "c6probe") {
            result.setup=await host.getAudioDeviceSetup();
            restore=true;
            result.request=await host.applyAudioDeviceSetup({...result.before,sampleRate:96000,bufferSize:64});
            await wait(500);
            result.device=await current();
            result.start=await host.getRealtimeAudioTelemetry();
            await wait(2000);
            result.end=await host.getRealtimeAudioTelemetry();
            result.debug=await host.getAudioDebugSnapshot();
            result.done=true;
            return;
        }
        if (phase === "insert") {
            result.track = await host.addTrack(id, "Cumulus probe");
            await requireOK(host.addPlaybackClip(id,audio,0,8,0,0,0,0,"pulse",0,0,0,0));
            await requireOK(host.addTrackFX(id, result.plugins[0].identifier, false));
        } else {
            for (let i=0; i<70 && !(await host.getTrackFX(id)).length; ++i) await wait(150);
        }
        result.fx = await host.getTrackFX(id);
        result.params = await host.getPluginParameters(...fx);
        if (result.fx.length !== 1 || result.params.length !== 20) throw Error("Missing effect");
        await report();
        restore = true;
        await requireOK(host.applyAudioDeviceSetup({...result.before, sampleRate:44100, bufferSize:256}));
        result.device = await current();
        if (!["held","print","candidate"].includes(phase)) {
            await requireOK(host.openPluginEditor(...fx));
            await wait(350);
            await host.closeAllPluginWindows();
        }
        if (phase === "insert") {
            await requireOK(host.setPluginParameter(...fx,0,.625));
            await requireOK(host.setPluginParameter(...fx,12,1));
            await play(450);
            await host.setTransportPlaying(false);
            const track = {id, name:"Probe", type:"audio", volumeDB:0, pan:0, muted:false,
                inputType:"stereo", trackChannelCount:2, masterSendEnabled:true,
                trackFXPaths:[result.fx[0].pluginPath], trackFXTypes:["vst3"],
                trackFXStates:[await host.getPluginState(...fx)], inputFXPaths:[],
                midiClips:[], sends:[], clips:[{id:"pulse",name:"pulse",filePath:audio,
                    startTime:0,duration:8,offset:0,volumeDB:0,sampleRate:44100,sourceLength:8}]};
            const data = {version:"1.2.0",projectName:"Probe",projectSampleRate:44100,
                tempo:120, timeSignature:{numerator:4,denominator:4}, tracks:[track],
                masterFXPaths:[],masterFXStates:[],markers:[],regions:[],masterVolume:1};
            if(other) data.tracks.push({...track,id:other,name:"Second",
                clips:[{...track.clips[0],id:"second",filePath:folder+"/second.wav"}]});
            await requireOK(host.saveProjectToFile(project,JSON.stringify(data),false,0,""));
        } else if (["record","held","print","candidate"].includes(phase)) {
            await runProject({host,folder,id,other,phase,wait,requireOK,result});
        } else if (phase === "journey") {
            const edit = async (lane, v) => requireOK(host.setPluginParameter(...fx,lane,v));
            await edit(12,0);
            await edit(0,.2);
            await play(1500);
            await edit(5,1);
            await edit(9,1);
            await wait(420);
            await edit(0,.72);
            await wait(300);
            await edit(1,.65);
            await wait(350);
            await edit(2,.625);
            await wait(400);
            await edit(3,.5);
            await wait(1100);
            await edit(10,1);
            await wait(180);
            await edit(10,0);
            await wait(260);
            await edit(9,0);
            await edit(3,.2);
            await edit(4,.86);
            await edit(6,.9);
            await edit(7,.45);
            await edit(8,.5);
            await wait(950);
            await edit(12,1);
            await wait(360);
            await edit(12,0);
            await wait(850);
            await edit(5,.35);
            await wait(300);
            await host.setTransportPlaying(false);
        } else if (phase === "history") {
            // Pinned 0.1.09 UI project store. Read the lanes back from the
            // editor independently of the VST3's input parameter queues.
            const store = (await import("./index-DnKlv27O.js")).Gn;
            const lanes = () => JSON.parse(JSON.stringify(
                store.getState().tracks.find(t => t.id === id).automationLanes || []));
            let serial = 0;
            const action = async (action, x=0, y=0, delay=220) => {
                await requireOK(host.saveJsonDocumentToFile(folder+"/action.json",
                    JSON.stringify({serial:++serial,action,x,y})));
                await wait(delay);
            };
            const edit = async (lane,v) => requireOK(host.setPluginParameter(...fx,lane,v));
            const state = async label => {
                const data = await host.getPluginState(...fx);
                await requireOK(host.saveJsonDocumentToFile(folder+"/"+label+".json",JSON.stringify({data})));
            };
            await edit(12,0);
            await edit(5,1);
            result.pilot = [];
            const start = performance.now();
            const stamp = event => result.pilot.push([Math.round(performance.now()-start),event]);
            await requireOK(host.openPluginEditor(...fx));
            stamp("first-view");
            await action("click",643,662);
            stamp("reset");
            await edit(5,1);
            await play(1420);
            await action("click",642,42);
            stamp("hold");
            await action("horizontal",0,0,510);
            await action("vertical",0,0,340);
            stamp("reshape");
            await action("click",643,582);
            stamp("mark");
            await state("marked");
            await action("snapshot");
            await host.closeAllPluginWindows();
            await wait(180);
            await requireOK(host.openPluginEditor(...fx));
            await wait(230);
            await action("snapshot");
            for(let i=0;i<2;++i) {
                await edit(0,.91); await edit(2,.625);
                await wait(160);
                stamp("vary");
                await action("click",643,622);
                stamp("recover");
                await state("recalled"+i);
            }
            await action("click",643,662);
            await action("click",795,662);
            await state("canceled");
            await action("click",643,662);
            await action("click",643,662);
            await state("reset");
            stamp("live");
            await host.setTransportPlaying(false);
            await host.setTransportPosition(0);
            for (const [lane,from,to,time] of [[0,.82,.33,1.2],[2,.375,.625,2.2]]) {
                const param = "plugin_track_0_"+lane;
                const laneId = store.getState().addAutomationLane(id,param,result.params[lane].name);
                if(!laneId) throw Error("Could not add "+param);
                store.getState().setAutomationLanePoints(id,laneId,
                    [{time:0,value:from},{time:time-.01,value:from},{time,value:to},{time:3.4,value:to}]);
            }
            await wait(180);
            result.beforeLanes=lanes();
            await report();
            await play(500);
            await action("click",643,622,2600);
            await host.setTransportPlaying(false);
            result.afterLanes=lanes();
            await host.closeAllPluginWindows();
        } else if (phase === "voices") {
            let serial=100;
            const action = async (action,x=0,y=0,delay=155) => {
                await requireOK(host.saveJsonDocumentToFile(folder+"/action.json",
                    JSON.stringify({serial:++serial,action,x,y})));
                await wait(delay);
                return serial;
            };
            const edit = async (lane,v) => requireOK(host.setPluginParameter(...fx,lane,v));
            const save = async name => requireOK(host.saveJsonDocumentToFile(folder+"/"+name+".json",
                JSON.stringify({data:await host.getPluginState(...fx)})));
            result.cases=[];
            await edit(12,0);
            await edit(5,1);
            await requireOK(host.openPluginEditor(...fx));
            await play(1260);
            await action("click",642,42);
            await action("click",643,582);
            await save("original");
            await action("click",412,98);
            await action("click",795,662);
            await save("cancelMode");
            await action("click",642,42);
            for(let q=0;q<4;++q) {
                if(q) {
                    await play(120);
                    await action("click",640,98);
                    await action("click",640,132+33*q);
                }
                for(let m=0;m<4;++m) {
                    await play(100);
                    await action("click",[72,176,293,412][m],98,385);
                    if(m===0 && q!==0) {
                        // Fill the newly cleared ring before selecting a hit.
                        await wait([0,1700,3900,7210][q]);
                        await play(120);
                    }
                    await action("horizontal",0,0,100);
                    await edit(10,1);
                    await wait(105);
                    await edit(10,0);
                    await wait(155);
                    await edit(10,1);
                    await wait(105);
                    await edit(10,0);
                    await action("click",642,42,360);
                    await host.closeAllPluginWindows();
                    await requireOK(host.openPluginEditor(...fx));
                    await wait(200);
                    const snap=await action("snapshot");
                    result.cases.push({q,m,snap});
                    await save("v"+q+"-"+m);
                    await action("click",642,42);
                }
                await report();
            }
            await action("click",643,622,260);
            await save("restored");
            await host.setTransportPlaying(false);
            await host.closeAllPluginWindows();
        } else if (phase === "trace") {
            await host.setPluginParameter(...fx,0,.5); await host.setPluginParameter(...fx,0,.625);
            await host.setPluginParameter(...fx,12,0); await host.setPluginParameter(...fx,12,1);
            await play(400);
            await requireOK(host.setPluginParameter(...fx,12,0));
            await wait(400);
            result.start = await host.getTransportPosition();
            await requireOK(host.bypassTrackFX(id,0,true));
            await wait(750);
            await requireOK(host.bypassTrackFX(id,0,false));
            result.end = await host.getTransportPosition();
            await wait(400);
            await host.setTransportPlaying(false);
        } else {
            for (const bypass of [true,false]) {
                await requireOK(host.setPluginParameter(...fx,12,Number(bypass)));
                await play(300);
                await host.setTransportPlaying(false);
                const file = folder + (bypass ? "/bypass.wav" : "/active.wav");
                await requireOK(host.renderProject("master",0,8,file,"wav",44100,24,2,false,true,1000,false,[]));
            }
        }
        result.done = true;
    } catch (e) {
        result.error = String(e) + " " + e.stack;
    } finally {
        try {
            if (restore) {
                await host.setTransportPlaying(false);
                if (phase.startsWith("c6")) {
                    await host.applyAudioDeviceSetup({...result.before,bufferSize:64});
                    await wait(500);
                }
                const restored=await host.applyAudioDeviceSetup(result.before);
                if(phase.startsWith("c6")) {
                    result.restore=restored;
                    await wait(300);
                }
                result.after = await current();
            }
        } finally {
            await report();
            await host.quitApplication(true);
        }
    }
}
