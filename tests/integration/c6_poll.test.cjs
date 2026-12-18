const {test} = require("node:test");
const assert = require("node:assert/strict");
const {readFileSync} = require("node:fs");
const {join} = require("node:path");
const {runInNewContext} = require("node:vm");
const driver = readFileSync(join(__dirname, "../../tools/host/C6Journey.js"), "utf8");
const {c6PollDelay, c6SaveTime} = runInNewContext(driver + "\n({c6PollDelay, c6SaveTime})");

test("save 128 stays inside Freeze with the observed poll and bridge delay", () => {
    const position = 641.5953333333333;
    const bridge = 641.9933333333333 - position - .2;
    const request = position + c6PollDelay(position,128)/1000 + bridge;
    assert.equal(c6SaveTime(128), 641.6);
    assert.ok(request >= c6SaveTime(128) && request + .01 < 642);
    assert.equal(c6PollDelay(position,129), 200);
});

test("polling advances with margin at different offsets and bridge latencies", () => {
    for (const lag of [0, 20, 100, 200]) {
        for (let ms = 0; ms < 600; ms++) {
            let position = 1 + ms/1000;
            while (position < c6SaveTime(0)) {
                const delay = c6PollDelay(position,0);
                assert.ok(delay > 0 && delay <= 200);
                position += (delay + lag)/1000;
            }
            assert.ok(position >= 1.6 && position < 1.9);
        }
    }
});

test("Release reads only compact telemetry at both boundaries and after stop", async () => {
    const ids = ["first","8140189f-694e-4356-8782-935801a79b68","18cc7b70-e0d0-4141-a720-cb60116883fb"];
    const store = {getState:()=>({tracks:ids.map(id=>({id})),goToStart(){},play(){}})};
    const journey = runInNewContext(driver.replace(/const store=.*;/, "const store=fixture;") +
        "\nc6Journey", {fixture:store,performance:{now:()=>0}});
    let playing = true, calls = 0;
    const ok = async()=>true;
    const host = {
        getAvailablePlugins:async()=>[{name:"C6Tag"}],
        applyAudioDeviceSetup:ok,
        getAudioDeviceSetup:async()=>({current:{sampleRate:96000,bufferSize:64}}),
        setTrackVolume:ok, addTrackFX:ok, getTrackFX:async()=>[{}],
        setAutomationPoints:ok, setAutomationMode:ok, saveJsonDocumentToFile:ok,
        getAudioDebugSnapshot:()=>assert.fail("unexpected debug snapshot"),
        getRealtimeAudioTelemetry:async()=>({transportPlaying:playing, call:++calls}),
        setTransportPlaying:async v=>{playing=v;},closeAllPluginWindows:ok
    };
    const result = {before:{},plugins:[{}]};
    await journey({host,id:ids[0],result,report:ok,wait:ok,requireOK:async p=>await p,
                   seconds:0,diagnose:false});
    assert.deepEqual([result.start.call,result.end.call,result.stopped.call],[1,3,4]);
    assert.equal(result.windows,undefined);
});
