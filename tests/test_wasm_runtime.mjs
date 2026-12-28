// Actual compiled C++ integration in a local VM realm. This test starts no
// browser or server and supplies every compiler asset before initialization.
import fs from 'node:fs';
import vm from 'node:vm';
import assert from 'node:assert/strict';
import {webcrypto} from 'node:crypto';
import {performance} from 'node:perf_hooks';
import {decodeFrame, encodeAudio, encodeViewport} from '../web/protocol.mjs';

const [factoryPath,wasmPath]=process.argv.slice(2);
assert(factoryPath&&wasmPath,'usage: node test_wasm_runtime.mjs factory.js module.wasm');
const deny=()=>{throw new Error('Test forbids runtime network or secondary asset loading');};
const errors=[];
let phase='factory initialization';
const sandbox={console,WebAssembly,ArrayBuffer,SharedArrayBuffer:undefined,Uint8Array,Int8Array,
    Uint16Array,Int16Array,Uint32Array,Int32Array,Float32Array,Float64Array,BigInt64Array,BigUint64Array,
    TextEncoder,TextDecoder,performance,crypto:webcrypto,setTimeout,clearTimeout,setInterval,clearInterval,
    WorkerGlobalScope:function(){},location:{href:'blob:preloaded-datapump-test'},
    fetch:deny,XMLHttpRequest:deny,WebSocket:deny,WebTransport:deny,EventSource:deny,
    RTCPeerConnection:deny,importScripts:deny};
sandbox.self=sandbox;
vm.createContext(sandbox);vm.runInContext(fs.readFileSync(factoryPath,'utf8'),sandbox,{filename:factoryPath});
assert.equal(typeof sandbox.createDataPump,'function');
const compiled=new WebAssembly.Module(fs.readFileSync(wasmPath));
const imports=WebAssembly.Module.imports(compiled);
assert(!imports.some(item=>/socket|sockaddr|connect|listen|accept4?|websocket|pthread_create|emscripten_proxy/.test(item.name)),'Wasm imports a socket/proxy/thread capability');
const module=await sandbox.createDataPump({noInitialRun:true,wasmBinary:new Uint8Array(fs.readFileSync(wasmPath)),
    instantiateWasm(importObject,receive){const instance=new WebAssembly.Instance(compiled,importObject);receive(instance,compiled);return instance.exports;},
    locateFile:deny,print:()=>{},printErr:line=>errors.push(String(line)),onAbort:reason=>{throw new Error(`${phase}: ${reason}\n${errors.join('\n')}`);}});
const invoke=async(name,args=[])=>{
    phase=name;
    const result=await module.ccall(`datapump_web_${name}`,'number',args.map(()=> 'number'),args,{async:true});
    assert.equal(module._datapump_web_take_mutation_result(),0,`C++ ${name} failed: ${errors.join('\n')}`);
    if(result!==undefined)assert.equal(result,0,`C++ ${name} failed: ${errors.join('\n')}`);
    assert.equal(module._datapump_web_take_mutation_result(),-1,'Native mutation completion was replayed');
};
const text=value=>{const bytes=new TextEncoder().encode(value),result=Buffer.alloc(4+bytes.length);result.writeUInt32LE(bytes.length);result.set(bytes,4);return result;};
const u32=value=>{const result=Buffer.alloc(4);result.writeUInt32LE(value>>>0);return result;};
const u64=value=>{const result=Buffer.alloc(8);result.writeBigUInt64LE(BigInt(value));return result;};
const frame=(type,payload=Buffer.alloc(0))=>Buffer.concat([Buffer.from('DPW1'),u32(type),u32(payload.length),payload]);
const send=async bytes=>{
    const pointer=module._malloc(bytes.length);assert(pointer);
    try{module.HEAPU8.set(bytes,pointer);await invoke('feed',[pointer,bytes.length]);}finally{module._free(pointer);}
};
let snapshot=null;const received=[];
const flush=()=>{
    for(let i=0;i<128;i++){
        const size=module._datapump_web_output_size();if(!size)return;
        assert(size<=8*1024*1024+12);const pointer=module._datapump_web_output();assert(pointer);
        const bytes=Buffer.from(module.HEAPU8.slice(pointer,pointer+size));assert.equal(bytes.subarray(0,4).toString(),'DPW1');
        const type=bytes.readUInt32LE(4),length=bytes.readUInt32LE(8);assert.equal(length+12,size);
        assert.equal(module._datapump_web_consume(size),0);received.push({type,bytes:bytes.subarray(12)});
        if(type===101)snapshot=JSON.parse(bytes.subarray(12).toString());
    }
    throw new Error('Output queue did not stay bounded');
};
const tick=async()=>{await invoke('tick');flush();};
const wait=async (predicate,timeout=10000)=>{
    const deadline=performance.now()+timeout;
    while(!predicate()) {assert(performance.now()<deadline,`C++ application progress deadline: ${errors.join('\n')} ${JSON.stringify(received.filter(m=>m.type===103).map(m=>m.bytes.toString()))} ${JSON.stringify(snapshot?.controls.filter(c=>c.text&&c.kind!=='bitmap').map(c=>({label:c.label,text:c.text,enabled:c.enabled})))}`);await tick();await new Promise(resolve=>setTimeout(resolve,5));}
};
const event=(kind,target,value='',flags=0,amount=0)=>Buffer.concat([u32(1),u64(snapshot.generation),u64(BigInt(snapshot.ack)+1n),u64(target),u32(kind),u32(flags),u32(amount),text(value),text('')]);
await invoke('create');await wait(()=>snapshot!==null);
assert.equal(snapshot.version,1);assert(snapshot.controls.length>0);
const modem=snapshot.controls.find(item=>item.options?.some(option=>option.label==='Matrix Modem'));
assert(modem,'modem selector missing');
assert.deepEqual(modem.options.map(option=>option.label),[
    'Screensaver','Fast Modem','Satellite Tunnel','Matrix Modem','Satellite Matrix','Legacy Modem',
    'Satellite Radiotellegraphy','Legacy Monitor','Satellite Predictions'
]);
assert.equal(modem.selected,modem.options[0].id,'Wasm did not start in Screensaver');
assert(snapshot.controls.some(item=>item.kind==='bitmap'&&/satellite map/i.test(item.label)),'Screensaver map missing');
assert(snapshot.controls.some(item=>item.kind==='list'&&/pass/i.test(item.label)),'Screensaver passes missing');
// Select Fast explicitly before testing its editable composer.
const select_event=Buffer.concat([u32(1),u64(snapshot.generation),u64(BigInt(snapshot.ack)+1n),u64(modem.id),
    u32(2),u32(0),u32(0),text(modem.options.find(option=>option.label==='Fast Modem').id),text('')]);
await send(frame(2,select_event));await tick();
assert(snapshot.tabs.length>0,'Fast tabs missing after selecting Fast');
// A real shared declaration carries editing behavior; the JS test never maps
// a feature enum or reimplements a modem/application operation.
const editor=snapshot.controls.find(control=>control.kind==='text'&&control.enabled&&!control.readOnly&&control.multiline);
assert(editor,'shared application has no editable composer');
const literal='<script>literal data & Unicode α</script>';
await send(frame(2,event(1,editor.id,literal)));await tick();
assert(snapshot.controls.some(control=>control.kind==='text'&&control.text===literal),'Wasm editor failed to preserve literal source text');
assert.equal(snapshot.ack,'2');
// Real frame fragmentation and clock response work inside the compiled module.
const ping=Buffer.alloc(16);ping.writeBigUInt64LE(77n);ping.writeDoubleLE(1234.5,8);const packet=frame(15,ping);
await send(packet.subarray(0,7));await send(packet.subarray(7));flush();
const reply=received.find(message=>message.type===108);assert(reply);assert.equal(reply.bytes.readBigUInt64LE(),77n);assert.equal(reply.bytes.readDoubleLE(8),1234.5);
// Exercise the real Matrix composer and developer navigation before returning
// to Fast for file and key operations.
const control=label=>snapshot.controls.find(item=>item.label===label);
const act=async(kind,id,value='',flags=0,amount=0)=>{
    const sequence=BigInt(snapshot.ack)+1n,start=received.length;
    await send(frame(2,event(kind,id,value,flags,amount)));
    await tick();
    assert.equal(BigInt(snapshot.ack),sequence,'application rejected UI fixture event');
    const uiError=received.slice(start).find(message=>message.type===103);
    assert(!uiError,'application reported UI fixture error: '+(uiError?.bytes.subarray(4).toString()??''));
};
await act(2,modem.id,modem.options.find(option=>option.label==='Matrix Modem').id);
// Active-editor arrows and the encoded bit count are part of the label.
const composer=prefix=>snapshot.controls.find(item=>item.kind==='text' && item.label.startsWith(prefix));
await wait(()=>composer('Transmit bits')?.enabled&&composer('Message text')?.enabled);
await act(1,composer('Transmit bits').id,'0101101011');
assert.equal(composer('Transmit bits').text,'0101101011','Matrix raw bits were lost');
assert(composer('Transmit bits').label.endsWith(' →'));
// The shared dictionary packs the lowercase call into one word and a status into two.
for(const [message,words] of [
    ['ab3pi','1111101100'],
    ['ab3pi 0','1111101100 0000011011'],
    ['ab3pi 1','1111101100 0000011111'],
    ['ab3pi 1 go','1111101100 0000011100 0010010110 1011111111']
]) {
    await act(1,composer('Message text').id,message);
    assert.equal(composer('Transmit bits').text,words,'Matrix dictionary preview changed for '+message);
}
await act(1,composer('Message text').id,literal);
assert.equal(composer('Message text').text,literal,'Matrix literal text was lost');
assert(composer('Message text').label.endsWith(' →'));
await act(1,composer('Message text').id,'');
assert(!snapshot.tabs.some(tab=>tab.label==='Matrix Modem'),'Developer page exposed by default');
await act(3,control('Developer mode').id,'',1);
const setup=snapshot.tabs.find(tab=>tab.label==='Matrix Modem');assert(setup,'Matrix setup missing');
await act(11,setup.id);
assert(control('Link estimate and selected settings'),'Matrix setup controls missing');
const consoleTab=snapshot.tabs.find(tab=>tab.label==='Console');assert(consoleTab);
await act(11,consoleTab.id);
await act(3,control('Developer mode').id,'',0);
assert(!snapshot.tabs.some(tab=>tab.label==='Matrix Modem'),'Developer page remained visible');
const fastOption=modem.options.find(option=>option.label==='Fast Modem');assert(fastOption);
await act(2,modem.id,fastOption.id);
await wait(()=>control('Attach file…')?.enabled);
await act(4,control('Attach file…').id);
await wait(()=>snapshot.service?.kind==='open_file');
const incoming=snapshot.service.id,fixture=Buffer.from([0,1,2,3,255,192,128,68,97,116,97,80,117,109,112,10]);
await send(frame(10,Buffer.concat([event(13,incoming,'a.bin'),u64(fixture.length)])));
for(const [start,end] of [[0,5],[5,fixture.length]])await send(frame(11,Buffer.concat([u64(incoming),u64(start),u32(end-start),fixture.subarray(start,end)])));
await send(frame(12,u64(incoming)));await tick();
await wait(()=>control('Source file')?.text.endsWith('a.bin'));
assert.equal(control('Cancel')?.enabled,false,'File import started a transmission');
assert.equal(control('Files in memory')?.records?.length||0,0,'File import manufactured a reception');
await act(4,control('Use text').id);
assert(snapshot.controls.some(item=>item.kind==='text'&&item.text===literal),'File import lost the saved composer draft');
// The credential pair travels through one authorized staged save. The
// worker must finish both file streams before it completes the service.
await act(2,control('Security').id,'amateur_auth');
await act(4,control('Generate keyfile…').id);
await wait(()=>snapshot.service?.kind==='save_file');
const keyService=BigInt(snapshot.service.id),keyStart=received.length;
await send(frame(13,event(13,keyService,'sender.key')));
const keyFrames=()=>received.slice(keyStart).filter(item=>item.type>=105&&item.type<=107);
await wait(()=>keyFrames().some(item=>item.type===107),25000);
const keys=[];
for(const {type,bytes} of keyFrames()) {
    assert.equal(bytes.readBigUInt64LE(),keyService);
    if(type===105) {
        const length=bytes.readUInt32LE(8);
        keys.push({name:bytes.subarray(12,12+length).toString(),size:Number(bytes.readBigUInt64LE(12+length)),data:Buffer.alloc(0)});
    } else if(type===106) {
        const key=keys.at(-1);
        assert.equal(bytes.readBigUInt64LE(8),BigInt(key.data.length));
        assert.equal(bytes.readUInt32LE(16),bytes.length-20);
        key.data=Buffer.concat([key.data,bytes.subarray(20)]);
    } else assert.equal(bytes.readUInt32LE(8),0,bytes.subarray(12).toString());
}
assert.deepEqual(keys.map(key=>key.name),['sender.key','sender.key.pub']);
assert(keys.every(key=>key.size===key.data.length));
assert.equal(keys[0].data.subarray(0,9).toString(),'DPAMKEY2\x01');
assert.equal(keys[1].data.subarray(0,9).toString(),'DPAMKEY2\x02');
const reloadKey=async(key,loaded)=>{
    await act(4,control('Open keyfile…').id);
    await wait(()=>snapshot.service?.kind==='open_file');
    const target=snapshot.service.id;
    await send(frame(10,Buffer.concat([event(13,target,key.name),u64(key.size)])));
    await send(frame(11,Buffer.concat([u64(target),u64(0),u32(key.size),key.data])));
    await send(frame(12,u64(target)));
    await wait(loaded,25000);
};
// Reception can replace the one-shot load notice. Compare the transmit
// action after the open control is available again and loading has finished.
await wait(()=>control('Transmit text')?.enabled);
await reloadKey(keys[1],()=>control('Open keyfile…')?.enabled&&control('Transmit text')?.enabled===false);
await reloadKey(keys[0],()=>control('Transmit text')?.enabled&&control('Security')?.selected==='amateur_auth');
// Reject an unavailable file capability and complete its error, so a browser
// waiting for an explicit save cannot hang or receive unrelated output bytes.
await send(frame(13,event(13,'999999','received.bin')));flush();
assert(received.some(message=>message.type===107&&message.bytes.readBigUInt64LE()===999999n),'rejected file export omitted completion');

const matrixOption=modem.options.find(option=>option.label==='Matrix Modem');
assert(matrixOption?.enabled,'Matrix is unavailable in the browser runtime');
const matrixConsoleTab=snapshot.tabs.find(tab=>tab.label==='Console');
assert(matrixConsoleTab,'Matrix Console tab missing');
assert(!snapshot.controls.some(item=>item.label==='Receiver decision'),
    'Matrix receiver display leaked into Console before selecting Matrix');
await act(2,modem.id,matrixOption.id);
await act(11,matrixConsoleTab.id);
const matrixAdvancedTabs=['Matrix Modem','Matrix Simulation','Matrix Processing','Matrix Transmission','Test Suites'];
assert(matrixAdvancedTabs.every(label=>!snapshot.tabs.some(tab=>tab.label===label)),
    'Matrix advanced tabs appeared outside Developer mode');
assert(control('Use text  +'),'Matrix did not mark its active text draft');
assert(control('Use bits')&&control('Attach file…'),'Matrix draft controls were hidden');
for(const [label,property,expected] of [
    ['TX power','text','2'],['Unit','selected','mw'],['Loss (dB)','text','130'],
    ['Noise (dBm/Hz)','text','-137'],['Margin (dB)','text','10'],['Baseband osc.','selected','crystal'],
    ['Shift osc.','selected','ic-7100'],['Doppler / delay','selected','ft8-disturbed'],
    ['RF shift (Hz)','text','14,000 kHz'],['Carrier frequency','text','Auto']
])assert.equal(control(label)?.[property],expected,`Matrix started with the wrong ${label}`);
await act(2,control('Operation').id,'simulation');
assert(snapshot.controls.some(item=>item.kind==='bitmap'&&item.label==='Observed IQ trace'),
    'Matrix receiver scope is missing from Console');
assert(snapshot.controls.some(item=>item.kind==='bitmap'&&item.label==='Receive spectrum waterfall'),
    'Matrix receive spectrum is missing from Console');
assert.equal(control('Waterfall plane').selected,'spectrum');
assert(snapshot.controls.some(item=>item.kind==='bitmap'&&item.label==='Phase by tone'),
    'Matrix phase inspector is missing from Console');
assert(snapshot.controls.some(item=>item.kind==='text'&&item.label==='Receiver decision'&&item.readOnly),
    'Matrix decision readout is missing or editable on Console');
assert(snapshot.controls.some(item=>item.kind==='action'&&item.label==='Run simulation'),
    'Matrix simulation action is missing from Console');
assert(!snapshot.controls.some(item=>item.kind==='action'&&item.label==='Transmit'),
    'Matrix Console still has a live transmit action in Simulation');
assert(!control('Transmit noise')?.enabled,
    'Matrix Simulation allowed live noise transmission');
assert.equal(control('Lead-in repeats'),undefined,'Matrix showed lead-in configuration outside Developer mode');
assert.equal(control('Security')?.kind,'choice','Matrix Console has no Security selector');
assert.equal(control('Encryption key entry')?.kind,'choice','Matrix Console has no named key selector');
assert.equal(control('FEC Channels')?.kind,'text');
assert.match(control('FEC Channels').help,/Both stations must use the same channel and nominal frequency\./);
assert.match(control('FEC Channels').help,/Beware this is not Spread-Spectrum, SNR will degrade far more rapidly .*before error correction\.$/);
assert.equal(control('FEC Channels').text,'0');
assert.deepEqual(control('FEC Channels').options.map(option=>option.id),
    [...Array.from({length:11},(_,i)=>String(i)), 'suggest']);
assert.equal(control('FEC Channels').options.at(-1).label,'Suggest');
assert.equal(control('Open keyfile…')?.kind,'action','Matrix Console has no Open keyfile action');
assert.equal(control('Generate keyfile…')?.kind,'action','Matrix Console has no Generate keyfile action');
const matrixObserverRatio=()=>snapshot.controls.find(item=>item.kind==='label'&&
    /^Observer\/RX ≈\d+(?:\.\d+)?(?:e[+-]\d+)?×$/.test(item.label));
assert.equal(control('Security').selected,'amateur','Matrix Console did not default to Public Amateur');
assert(matrixObserverRatio(),'Matrix Console omitted the modeled observer ratio for Public Amateur');
assert.equal(control('TX Volume')?.kind,'choice','Matrix Console has no TX Volume selector');
assert.equal(control('TX Volume').selected,'100','Matrix TX Volume did not default to unchanged output level');
await act(2,control('TX Volume').id,'50');
assert.equal(control('TX Volume').selected,'50','Matrix TX Volume selection did not reach its GUI state');
const matrixScope=()=>snapshot.controls.find(item=>item.kind==='bitmap'&&['Observed IQ trace','TX tone trace'].includes(item.label));
const matrixWaterfall=()=>snapshot.controls.find(item=>item.kind==='bitmap'&&
    ['Receive spectrum waterfall','Detector waterfall','Detector evidence waterfall','Captured FFT waterfall','TX waterfall'].includes(item.label));
const matrixPhase=()=>snapshot.controls.find(item=>item.kind==='bitmap'&&item.label==='Phase by tone');
const matrixDecision=()=>snapshot.controls.find(item=>item.kind==='text'&&item.label==='Receiver decision');
const matrixStatus=()=>snapshot.controls.find(item=>item.kind==='label'&&/^(?:Live - )?FSK /.test(item.text));
const matrixScroll=()=>snapshot.controls.find(item=>item.kind==='scrollbar'&&item.label==='Waterfall history');
const matrixReplayComplete=()=>matrixStatus()?.text.includes(' · Sim 1/1 words · closed')&&
    control('Cancel')?.enabled===false&&control('Received signals')?.records.length===1;
const matrixTransmitBits=()=>snapshot.controls.find(item=>item.kind==='text'&&item.label.startsWith('Transmit bits'));
const matrixMessageText=()=>snapshot.controls.find(item=>item.kind==='text'&&item.label.startsWith('Message text'));
assert.equal(matrixMessageText().byteLimit,4*1024*1024);
assert.equal(control('Attach file…')?.enabled,false,'Public Matrix allowed an attachment');
assert.equal(control('Save file…')?.enabled,false,'Public Matrix exposed a download');
const matrixLayout=()=>{
    const ratio=matrixObserverRatio().geometry.frame,security=control('Security').geometry.frame;
    const warning=control('WARNING - Amateur (public)')?.geometry.frame;
    const keyfile=control('Generate keyfile…').geometry.frame;
    assert(warning&&ratio.x===warning.x&&ratio.y+ratio.h===warning.y&&
        ratio.y>=security.y-8&&warning.y+warning.h<=security.y+security.h&&
        ratio.x>=keyfile.x+keyfile.w&&ratio.w>0&&warning.x+warning.w<=snapshot.layout.width,
        'Matrix observer ratio and Amateur warning do not fit on separate lines of the keyfile row');
    const scope=matrixScope().geometry.frame,waterfall=matrixWaterfall().geometry.frame;
    const phase=matrixPhase().geometry.frame,decision=matrixDecision().geometry;
    const scroll=matrixScroll().geometry.frame;
    const scopeChoice=control('Scope view').geometry;
    const results=control('Received words and closure').geometry.frame;
    const visualization=control('Waterfall plane').geometry;
    const playback=control('Replay speed').geometry;
    const volume=control('TX Volume').geometry;
    const text=matrixMessageText().geometry.frame,history=control('Received signals').geometry.frame;
    const remove=control('Delete message').geometry.frame,clear=control('Clear received').geometry.frame;
    assert(scope.w>=snapshot.layout.width-2*16-32,'Matrix scope is not full width on Console');
    assert(scope.y+scope.h<=waterfall.y,'Matrix scope is not above its waterfall');
    assert(scopeChoice.frame.w<=124&&scopeChoice.frame.h<=22&&scopeChoice.hasLabel&&
        scopeChoice.frame.x>=phase.x&&scopeChoice.frame.x+scopeChoice.frame.w===phase.x+phase.w&&
        scopeChoice.label.y>=scope.y+scope.h&&scopeChoice.frame.y===waterfall.y&&
        scopeChoice.frame.y+scopeChoice.frame.h<=decision.label.y,
        'Matrix scope choice is not compact and at the top of the plot sidebar');
    assert(waterfall.y+waterfall.h<=visualization.label.y&&
        visualization.frame.y+visualization.frame.h<=playback.label.y&&
        playback.frame.y+playback.frame.h===snapshot.layout.height-16,
        'Matrix visualization and replay controls are not in separate rows below the plots');
    assert(volume.hasLabel&&volume.frame.y===playback.frame.y&&
        volume.frame.x+volume.frame.w===snapshot.layout.width-24&&volume.frame.y+volume.frame.h===snapshot.layout.height-16,
        'Matrix TX Volume is not at the lower right of the Console footer');
    assert(text.y+text.h<=history.y&&history.y+history.h<=scope.y,'Matrix editors, received browser and scope are out of order');
    assert(remove.x+remove.w===history.x+history.w&&remove.y+remove.h<=history.y,
        'Matrix Delete message is not in the browser’s upper-right header');
    assert(control('Clear received').persistent&&clear.y===12&&clear.x+clear.w===snapshot.layout.width-16&&
        snapshot.controls.filter(item=>item.kind==='action'&&item.label==='Clear received').length===1,
        'Matrix Clear received is not the sole action in the standard application header slot');
    assert(waterfall.x+waterfall.w<=phase.x,'Matrix phase inspector is not beside the waterfall');
    assert(scroll.w>0&&scroll.h>0&&waterfall.x+waterfall.w<=scroll.x&&scroll.x+scroll.w<=phase.x,
        'Matrix scrollbar is missing or overlaps another control');
    assert(decision.frame.x>=phase.x&&decision.frame.y>waterfall.y&&phase.y>=decision.frame.y+decision.frame.h,
        'Matrix decision and phase inspector are out of order');
    assert(results.y>=phase.y+phase.h&&results.y+results.h<=waterfall.y+waterfall.h,
        'Matrix received-word diagnostics exceed the plot sidebar');
    assert([matrixScope(),matrixWaterfall(),matrixPhase()].every(plot=>plot.wheel&&plot.ctrlWheel),
        'A Matrix timeline plot is missing scroll or Ctrl+scroll');
};
matrixLayout();
const carrierFields=['Helper Carrier Power','Helper Carrier Ratio Limit','Helper Carrier Callsign','Aux only'];
const carrierFrames=carrierFields.map(label=>control(label).geometry.frame);
assert(carrierFrames.every((frame,index)=>frame.y===carrierFrames[0].y&&frame.w>0&&
    (!index||frame.x>=carrierFrames[index-1].x+carrierFrames[index-1].w)),
    'Matrix carrier controls overlap or are not in one row');
assert.equal(control('Aux only').selected,'Off');
await act(2,control('Aux only').id,'40W');
assert(!control('Helper Carrier Power').enabled&&!control('Helper Carrier Ratio Limit').enabled&&
    control('Helper Carrier Callsign').enabled,'Aux only gated the wrong Matrix carrier controls');
await act(2,control('Aux only').id,'Off');
assert.equal(control('Replay speed').selected,'fit3','Matrix did not default to fitting replay into 3 s');
assert.equal(control('Link command'),undefined,'Matrix exposed the diagnostic Link command outside Developer mode');
assert.equal(control('Load'),undefined,'Matrix exposed Link command loading outside Developer mode');
const matrixQr=()=>control('Message QR code');
const matrixBrightness=control('QR brightness');
const matrixPreset=()=>control('Select preset');
const matrixHeader=()=>snapshot.controls.find(item=>item.persistent&&item.kind==='label'&&
    item.geometry.frame.y===12&&item.text.startsWith('Matrix '));
assert.equal(matrixPreset()?.selected,'select','Matrix preset did not start on Select preset');
assert.deepEqual(matrixPreset().options.map(option=>[option.id,option.label]),
    [['select','Select preset'],['acoustic','Acoustic'],['sub9','Sub9'],['eme','EME'],['hf','HF'],['vhf','VHF'],['uhf','UHF']]);
assert(matrixHeader(),'Matrix did not publish its session status in the top row');
assert(matrixQr()?.bitmap?.width>0&&matrixQr()?.bitmap?.height>0&&matrixBrightness,
    'Matrix Console did not show its message QR preview and brightness choice');
assert.equal(matrixBrightness.selected,'dark','Matrix message QR did not default to Dark brightness');
assert.deepEqual(matrixBrightness.options.map(option=>option.label),['Normal','Dim','Dark','Off'],
    'Matrix message QR omitted a brightness level');
const qrFrame=matrixQr().geometry.frame,brightnessFrame=matrixBrightness.geometry.frame;
const presetFrame=matrixPreset().geometry.frame,lastMatrixTab=snapshot.tabs.at(-1).frame;
assert(qrFrame.w>=110&&qrFrame.w===qrFrame.h&&qrFrame.x+qrFrame.w===snapshot.layout.width-24&&
    lastMatrixTab.y===brightnessFrame.y&&brightnessFrame.y===presetFrame.y&&
    lastMatrixTab.x+lastMatrixTab.w<brightnessFrame.x&&brightnessFrame.x+brightnessFrame.w<presetFrame.x&&
    presetFrame.x+presetFrame.w===snapshot.layout.width-24&&presetFrame.y+presetFrame.h<=qrFrame.y,
    'Matrix must fit a larger square QR below its tab-row brightness and preset controls');
const bitmapPixels=()=>matrixQr().bitmap.rgbRuns??matrixQr().bitmap.rgb;
const emptyQr=bitmapPixels();
await act(1,matrixMessageText().id,'Matrix message QR draft');
const textQr=bitmapPixels();
assert.notEqual(textQr,emptyQr,'Matrix QR did not encode the active text draft');
await act(2,matrixBrightness.id,'normal');
const normalQr=bitmapPixels();
assert.notEqual(normalQr,textQr,'Matrix QR brightness change did not repaint its modules');
await act(2,matrixBrightness.id,'dark');
await act(1,matrixTransmitBits().id,'0101101011');
assert.equal(bitmapPixels(),emptyQr,'Raw-bit Matrix draft exposed a stale text QR');
await act(4,control('Use text').id);
assert.equal(matrixMessageText().text,'Matrix message QR draft');
const restoredTextQr=bitmapPixels();
assert.notEqual(restoredTextQr,emptyQr,'Switching back to text did not restore the QR preview');
const encodedTextBits=matrixTransmitBits().text;
assert(encodedTextBits.length>0,'Text draft lost its encoded transmit bits');
await act(4,control('Use bits').id);
assert.equal(matrixTransmitBits().text,'0101101011','Switching drafts lost the raw-bit message');
await act(4,control('Use text').id);
assert.equal(matrixTransmitBits().text,encodedTextBits,'Restoring text changed the encoded editor draft');
await act(8,matrixQr().id);
assert(snapshot.overlay.length>0&&snapshot.overlay[0].overlay&&snapshot.overlay[0].bitmap?.width>0,
    'Clicking the Matrix QR did not expand its bitmap');
await act(12,0,'',0,1);
assert.equal(snapshot.overlay.length,0,'Escape did not dismiss the expanded Matrix QR');
const matrixTiming=['Clock sync','Region','Offset','Audio error'];
assert(matrixTiming.every(label=>control(label)?.text==='Default'&&control(label).options[0].id==='Default'),
    'Matrix timing guidance must be available with Developer mode off');
assert.deepEqual(control('Offset').options.map(option=>option.id),
    ['Default','0ms','1ms','2ms','3ms','4ms','5ms','2564ms']);
await act(3,control('Developer mode').id,'',1);
assert.equal(control('Shellcode mode')?.checked,false,'Public Matrix inherited Shellcode mode');
assert.equal(control('Shellcode mode')?.enabled,false,'Public Matrix can enable Shellcode mode');
assert.equal(matrixQr(),undefined,'Developer mode kept showing the Matrix QR');
assert.equal(control('QR brightness'),undefined,'Developer mode kept showing QR brightness');
assert.equal(control('Lead-in repeats')?.kind,'choice','Developer mode did not reveal the EME lead-in selector');
assert.equal(control('Lead-in repeats').selected,'auto','Matrix does not select the lead-in automatically by default');
assert.equal(control('Lead-in repeats').displayText,'Auto · Off','Ordinary Matrix defaults to a lead-in');
assert.equal(control('Lead-in repeats').enabled,false,'Matrix enabled lead-in configuration for a non-EME waveform');
const leadFrame=control('Lead-in repeats').geometry.frame,workspaceFrame=control('DSP workspace').geometry.frame;
assert(leadFrame.y===workspaceFrame.y&&leadFrame.x+leadFrame.w<workspaceFrame.x&&
    workspaceFrame.x+workspaceFrame.w===snapshot.layout.width-24,
    'Matrix EME lead-in and DSP workspace are not adjacent at the right of the operation row');
assert(snapshot.controls.some(item=>item.kind==='label'&&item.text==='Accepted'),
    'The default Matrix link plan was rejected');
const defaultLink=control('Link command').text;
assert.match(defaultLink,/--modem matrix --tx-power 2mW --path-loss-db 130 --noise-dbm-hz -137 --extra-margin-db 10 /);
assert.match(defaultLink,/--oscillator crystal --rf-oscillator ic-7100 --spread-preset ft8-disturbed --waveform auto /);
assert.equal(Number(defaultLink.match(/--shift (\S+)/)?.[1]),14e6);
assert.match(defaultLink,/--carrier auto(?:\s|$)/);
assert.match(defaultLink,/--oscillator-environment auto(?:\s|$)/);
await act(5,control('FEC Channels').id,'10');
assert.equal(control('FEC Channels').text,'10');
assert.match(control('Link command').text,/--fec-channel 10(?:\s|$)/);
for (const invalid of ['Room','25dog','dog25']) {
    await act(1,control('FEC Channels').id,invalid);
    const warning=snapshot.controls.find(item=>item.kind==='label'&&item.text==='1–5 letters (a–z)\nor 1–5 digits');
    assert(warning&&warning.geometry.widget.h>=36&&warning.geometry.widget.w>=136,
        'The FEC channel warning needs room for both lines');
    assert.equal(control('Run simulation').enabled,false);
    assert.match(control('Link command').text,/--fec-channel 10(?:\s|$)/);
}
for (let i=0;i<2;++i) {
    const previous=control('FEC Channels').text;
    await act(5,control('FEC Channels').id,'suggest');
    const name=control('FEC Channels').text;
    assert.match(name,/^[1-9][0-9]{4}$/);
    assert.notEqual(name,previous);
    assert.equal(control('Link command').text.match(/--fec-channel (\S+)/)?.[1],name);
    assert(control('Run simulation').enabled);
}
await act(1,control('FEC Channels').id,'field');
assert.equal(control('FEC Channels').text,'field');
assert.match(control('Link command').text,/--fec-channel field(?:\s|$)/);
await act(5,control('FEC Channels').id,'0');
assert.equal(control('Link command').text,defaultLink);
assert.equal(control('RF env.')?.selected,'inherit','Matrix did not inherit the automatic oscillator environment');
assert(control('Load')?.enabled,'Developer mode did not expose Link command loading');
assert(!snapshot.tabs.some(tab=>tab.label==='Matrix FHSS'),'Matrix FHSS appeared without a list');
assert(snapshot.tabs.some(tab=>tab.label==='Test Suites'),'Developer mode did not reveal Test Suites');
assert.equal(control('FHSS')?.selected,'off','Matrix FHSS did not default to Off');
assert.equal(control('FHSS dwell')?.selected,'auto','Matrix FHSS dwell did not default to Auto');
assert.deepEqual(control('FHSS').options.map(option=>option.id),['off','fake-fcc','fake-eu','fake-list']);
assert.deepEqual(control('FHSS dwell').options.map(option=>option.id),['auto','0.4','1','2','4','10','20','40']);
await act(2,control('FHSS').id,'fake-eu');
await act(2,control('FHSS dwell').id,'4');
await act(2,control('FHSS').id,'fake-list');
const matrixFhssTab=snapshot.tabs.find(tab=>tab.label==='Matrix FHSS');
const matrixFhssSuite=snapshot.tabs.find(tab=>tab.label==='Test Suites');
assert(matrixFhssTab&&matrixFhssSuite&&matrixFhssTab.frame.x+matrixFhssTab.frame.w<=matrixFhssSuite.frame.x,
    'Matrix FHSS list editor is missing or follows Test Suites');
await act(11,matrixFhssTab.id);
assert(control('RF Shift frequency list')?.multiline&&control('Apply list')?.enabled,
    'Matrix FHSS did not expose its editable list and apply action');
assert(/RF/.test(control('Schedule and validation')?.text??'')&&
    /dwell/i.test(control('Schedule and validation')?.text??''),'Matrix FHSS omitted RF dwell information');
await act(1,control('RF Shift frequency list').id,'14 MHz, 14.01 MHz\n14.02 MHz');
await act(4,control('Apply list').id);
await act(11,matrixConsoleTab.id);
assert.equal(control('FHSS').selected,'fake-list','Matrix FHSS did not activate the edited list');
const matrixFhssCommand=control('Link command').text;
assert.match(matrixFhssCommand,/--fhss fake-list(?:\s|$)/);
assert.match(matrixFhssCommand,/--fhss-dwell 4(?:\s|$)/);
assert.match(matrixFhssCommand,/--fhss-list /);
await act(11,matrixFhssTab.id);
await act(1,control('RF Shift frequency list').id,'14 MHz, 14000 kHz');
await act(4,control('Apply list').id);
await act(11,matrixConsoleTab.id);
assert.equal(control('Link command').text,matrixFhssCommand,'Invalid Matrix FHSS list changed the active link');
await act(2,control('FHSS dwell').id,'1');
await act(2,control('FHSS').id,'off');
await act(1,control('Link command').id,matrixFhssCommand);
await act(4,control('Load').id);
assert.equal(control('FHSS').selected,'fake-list','Loading Matrix FHSS settings did not restore the list');
assert.equal(control('FHSS dwell').selected,'4','Loading Matrix FHSS settings did not restore dwell');
const denseShifts=fs.readFileSync(new URL('../docs/lowfer-62.5hz.txt',import.meta.url),'utf8');
const denseGrid=Array.from({length:448},(_,i)=>159512.5+62.5*i);
await act(1,control('Link command').id,'--modem matrix --tx-power 50mW --path-loss-db 107 --noise-dbm-hz -100 '+
    '--extra-margin-db 3 --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-best '+
    '--waveform auto --shift 175000 --carrier auto --oscillator-environment auto');
await act(4,control('Load').id);
assert(!snapshot.tabs.some(tab=>tab.label==='Matrix FHSS'),'A complete non-list command kept Matrix FHSS open');
await act(2,control('FHSS').id,'fake-list');
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix FHSS').id);
await act(1,control('RF Shift frequency list').id,denseShifts);
await act(4,control('Apply list').id);
assert.match(control('Schedule and validation').text,
    /448 RF channels[\s\S]*Relative to RF shift · 175000–202937\.5 Hz[\s\S]*Nominal RF tone centers 175550–205425 Hz/);
await act(11,matrixConsoleTab.id);
const denseCommand=control('Link command').text;
assert(denseCommand.includes('--fhss-list '+denseGrid.join(',')),
    'Matrix lost a shift from the full 62.5 Hz grid');
// Older commands without offset bounds keep the original dial placement.
assert.match(denseCommand,/--fhss-lower 0 --fhss-upper Auto(?:\s|$)/);
await act(1,control('Link command').id,denseCommand.replace(' --fhss-lower 0 --fhss-upper Auto',''));
await act(4,control('Load').id);
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix FHSS').id);
assert.match(control('Schedule and validation').text,
    /448 RF channels[\s\S]*Original dial placement[\s\S]*Nominal RF tone centers 160062\.5–189937\.5 Hz/);
await act(11,matrixConsoleTab.id);
await act(1,control('Link command').id,defaultLink);
await act(4,control('Load').id);
assert.equal(matrixMessageText().text,'Matrix message QR draft','Developer mode toggle lost the text draft');
assert.equal(matrixTransmitBits().text,encodedTextBits,'Developer mode toggle changed the transmit bits');
const developerPresetFrame=matrixPreset().geometry.frame;
assert(matrixPreset()?.enabled,'Developer mode hid the preset selector');
await act(3,control('Developer mode').id,'',0);
assert(matrixQr()&&control('QR brightness')&&control('Link command')===undefined,
    'Leaving Developer mode did not restore the message QR view');
assert.equal(control('Lead-in repeats'),undefined,'Leaving Developer mode kept the EME lead-in selector');
assert.equal(bitmapPixels(),restoredTextQr,'Developer mode toggle changed the Matrix QR draft');
await act(3,control('Developer mode').id,'',1);
assert.deepEqual(matrixPreset().geometry.frame,developerPresetFrame,
    'Developer mode moved the preset selector away from its tab-row position');
await act(5,control('RF shift (Hz)').id,'13553500');
await wait(()=>Number(control('Link command')?.text.match(/--shift (\S+)/)?.[1])===13553500);
assert.equal(control('RF shift (Hz)').text,'13,553.5 kHz','Matrix truncated a fractional-kHz shift preset');

// Use a fixed link for the subsequent live and replay waveform assertions.
await act(1,control('Link command').id,
    '--modem matrix --tx-power 1mW --path-loss-db 154 --noise-dbm-hz -174 --extra-margin-db 3 '+
    '--oscillator crystal --rf-oscillator baseband-clock --spread-preset hf-midlatitude-moderate '+
    '--waveform auto --shift 0 --carrier auto --oscillator-environment auto');
await act(4,control('Load').id);
await wait(()=>snapshot.controls.some(item=>item.kind==='label'&&item.text==='Accepted')&&
    control('RF shift (Hz)').text==='0 kHz');
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Modem').id);
assert.match(control('Link estimate and selected settings').text,/estimated margin 4\.05 dB · requested 3\.00 dB/,
    'Unexpected modeled margin for the 154 dB link');
await act(11,matrixConsoleTab.id);
await act(3,control('Developer mode').id,'',0);
assert.equal(control('Apply link settings'),undefined);
assert.equal(control('Play'),undefined);
assert.equal(control('Pause'),undefined);

// One second of capture is enough to show progress, and too short to score a
// word with the fixture waveform. Exercise the shared footer through real PCM.
await send(encodeAudio({kind:'configure',generation:1,rate:48000}));
const firstLiveMessage=received.length;
await act(2,control('Operation').id,'live');
const matrixCapture=()=>received.slice(firstLiveMessage).filter(message=>message.type===102)
    .map(message=>decodeFrame(frame(102,message.bytes)).event).find(event=>event.kind===0);
await wait(()=>matrixCapture());
const {generation,stream,rate,requestCaptureUtc}=matrixCapture();
assert.equal(rate,48000);
assert(requestCaptureUtc,'Matrix live audio did not request UTC capture time');
const firstCaptureUtc=Date.now()/1000;
const captureSamples=new Float32Array(4096);
for(let block=0;block<15;block++){
    const position=block*captureSamples.length;
    await send(encodeAudio({kind:'capture',generation,stream,position,samples:captureSamples,
        firstFrameUtc:firstCaptureUtc+position/rate}));
    await tick();
}
await wait(()=>matrixStatus()?.text.includes('0s/1s scored'));
assert.equal(matrixStatus().text,'Live - FSK 15.625Hz/62.5Hz rate/spacing - 0.064 s per keyed tone - 0s/1s scored - +4.1dB');
assert.equal(matrixHeader()?.text,'Matrix receiving','Matrix did not show the ready live receiver in its top row');

await act(3,control('Developer mode').id,'',1);
const matrixSuiteTab=snapshot.tabs.at(-1);
assert.equal(matrixSuiteTab?.label,'Test Suites','Test Suites is not the last Matrix tab in the browser runtime');
assert(snapshot.tabs.slice(0,-1).every(tab=>tab.frame.x+tab.frame.w<=matrixSuiteTab.frame.x),
    'Test Suites is not at the right end of the Matrix tab row');
await act(11,matrixSuiteTab.id);
const {width:suiteWidth,height:suiteHeight}=snapshot.layout;
await send(encodeViewport(1194,800));
// The shared Matrix minimum retains 800 px of content below the 36 px transceiver row.
await wait(()=>snapshot.layout.width===1194&&snapshot.layout.height===836);
assert(matrixHeader(),'Matrix session status disappeared on Test Suites');
assert.equal(matrixPreset(),undefined,'Test Suites showed the Console preset selector');
assert.equal(control('QR brightness'),undefined,'Test Suites showed the Console QR control');
const suiteResults=()=>control('Test suite results')?.text;
assert.equal(control('Test suite results')?.readOnly,true);
const suiteGraphs=['CPU activity','GPU activity'].map(label=>control(label));
assert(suiteGraphs.every(graph=>graph?.kind==='bitmap'&&graph.bitmap?.width>0&&graph.bitmap?.height>0&&
    graph.geometry.widget.h<=32),'Test Suites did not publish two compact activity graphs');
assert.equal(suiteGraphs[0].geometry.widget.y,suiteGraphs[1].geometry.widget.y);
const hfSuiteActions=['HF IC-7100 All Spreads','HF GPSDO - All Spreads','HF Mediocre - All Spreads',
    'HF Free-Running Crystal - All Spreads'];
const sub9SuiteActions=['Sub9kHz GPSDO TCXO - All Spreads','Sub9kHz GPSDO OCXO - All Spreads'];
const emeSuiteActions=['EME GPSDO OCXO - Focused','EME GPSDO hobbyist XO - Focused','EME Wide IF',
    'EME Mediocre Lead-in','EME IC-7100 Lead-in'];
const emeAllAction='EME - All Test Suites';
const acousticSuiteAction='Acoustic - All Spreads';
const acousticAllAction='Acoustic - All Test Suites';
const vhfUhfActions=['VHF Mediocre All-Spreads','VHF IC-7100 All-Spreads','VHF GPSDO All-Spreads',
    'UHF IC-7100 All-Spreads','UHF GPSDO All-Spreads'];
const vhfUhfAllAction='VHF and UHF All Test Suites';
const clockSuiteAction='HF Mediocre - All Spreads (clock sync)';
const suiteActions=[...hfSuiteActions,clockSuiteAction,...sub9SuiteActions,...emeSuiteActions,emeAllAction,acousticSuiteAction,acousticAllAction,
    ...vhfUhfActions,vhfUhfAllAction,'HF - All Test Suites','Sub9kHz - All Test Suites','All Test Suites'];
const suiteHeadings=['HF IC-7100','HF GPSDO','HF Mediocre','HF Free-Running Crystal'];
const sub9SuiteHeadings=['Sub9kHz GPSDO TCXO','Sub9kHz GPSDO OCXO'];
const emeSuiteHeadings=['EME GPSDO OCXO','EME GPSDO hobbyist XO','EME IC-7100 Wide IF',
    'EME Mediocre Lead-in','EME IC-7100 Lead-in'];
const acousticSuiteHeading='Acoustic';
const vhfUhfHeadings=['VHF Mediocre','VHF IC-7100','VHF GPSDO','UHF IC-7100','UHF GPSDO'];
const earlierSuiteHeadings=[...suiteHeadings,...sub9SuiteHeadings,...emeSuiteHeadings,acousticSuiteHeading];
assert(suiteActions.every(label=>control(label)?.enabled),'A Matrix test suite action is unavailable');
assert.equal(control('UHF Mediocre All-Spreads'),undefined,'Matrix still displays the unsupported UHF Mediocre action');
assert.equal(control('Cancel')?.enabled,false);
assert.equal(control('Test to Fail')?.kind,'toggle','Matrix Test Suites omitted the browser toggle');
assert.equal(control('Test to Fail')?.checked,false,'Matrix Test Suites defaulted to continuous mode');
const ssbFilter=()=>control('SSB filter');
assert.equal(ssbFilter()?.selected,'soft-2400','Matrix Test Suites did not default to IC-7100 Soft 2.4 kHz');
assert.deepEqual(ssbFilter().options.map(o=>o.id),
    ['off','wide-sharp-3000','sharp-2400','wide-soft-3000','soft-2400']);
const overlapLabels=[1,2,3].map(n=>`Run ${n} wrong-key overlap`);
const carrierLabels=[1,2,3,4,5,6,7].map(n=>`Run ${n} carrier`);
const carrierOptions=['None','Helper Carrier 2mW','Helper Carrier 100mW','Helper Carrier 4W',
    'Helper Carrier 40W','Helper Carrier 1.5kW','Helper Carrier +3dB','Helper Carrier +13dB',
    'Helper Carrier +16dB','Helper Carrier +17dB','Helper Carrier +26dB','Helper Carrier +42dB',
    'Aux only +3dB','Aux only -3dB','Aux only -10dB'];
const carrierDefaults=['None','None','None','None','None','None','Helper Carrier +13dB'];
assert.deepEqual(carrierLabels.map(label=>control(label)?.selected),carrierDefaults,
    'Matrix Test Suites changed its carrier defaults');
for(const label of carrierLabels) {
    const field=control(label);
    assert(field?.enabled,'A Matrix suite carrier selector is unavailable');
    assert.deepEqual(field.options.map(o=>o.id),carrierOptions);
    assert.deepEqual(field.options.map(o=>o.label),carrierOptions);
}
await act(2,control(carrierLabels[0]).id,'Helper Carrier 2mW');
await act(2,control(carrierLabels[3]).id,'Aux only -10dB');
await act(2,control(carrierLabels[6]).id,'Helper Carrier +42dB');
assert.deepEqual(carrierLabels.map(label=>control(label)?.selected),
    ['Helper Carrier 2mW','None','None','Aux only -10dB','None','None','Helper Carrier +42dB'],
    'Changing one run changed another run’s carrier');
for(let i=0;i<carrierLabels.length;i++)await act(2,control(carrierLabels[i]).id,carrierDefaults[i]);
const fhssLabels=[4,5,6,7].flatMap(n=>[`Run ${n} FHSS`,`Run ${n} FHSS dwell`,`Run ${n} FHSS loss`]);
const fhssDefaults=['fake-fcc','0.4','30','fake-fcc','20','30','fake-fcc','40','30','fake-fcc','0.4','30'];
assert.deepEqual(fhssLabels.map(label=>control(label)?.selected),fhssDefaults,
    'Matrix Test Suites changed its FHSS defaults');
for(const n of [4,5,6,7]) {
    assert.deepEqual(control(`Run ${n} FHSS`).options.map(o=>o.id),['skip','fake-fcc','fake-eu','fake-list']);
    assert.deepEqual(control(`Run ${n} FHSS dwell`).options.map(o=>o.id),['auto','0.4','1','2','4','10','20','40']);
    assert.deepEqual(control(`Run ${n} FHSS loss`).options.map(o=>o.id),
        ['1','5','10','20','30','40','50','60','70','80','90','95','99']);
}
assert.equal(snapshot.layout.scrollPage,'matrix-test-suite','Matrix Test Suites is not a scrollable page');
assert.deepEqual(overlapLabels.map(label=>control(label)?.selected),['-20dB','-3dB','no overlap']);
for(const label of overlapLabels) {
    assert.deepEqual(control(label).options.map(o=>o.label),['skip','no overlap','+3dB','-3dB','-10dB','-20dB']);
}
const groupFrames=snapshot.controls.filter(item=>item.kind==='label'&&!item.label&&item.geometry.border)
    .map(item=>item.geometry.frame);
const suiteSettings='1 mW TX · −174 dBm/Hz noise · 3 dB reserve · 30 MHz shift · Auto waveform · Up to 210 dB path loss';
const sub9SuiteTitle='Sub-9kHz · Directional electric + magnetic antenna';
const sub9SuiteSettings='50 mW · 109 dB loss · −89 dBm/Hz · 8125 Hz · 3 dB reserve · 0 Hz shift · Shared baseband · Auto';
const emeSuiteSettings='25 m TX dish · 3 m RX dish · 1.5 kW · 186 dB loss · −178 dBm/Hz noise · 5.8 GHz shift · 3 dB reserve · Auto waveform';
const acousticSuiteTitle='Acoustic Test Suites';
const acousticSuiteSettings='1 W TX · 4.21 dB loss · −73.5 dBm/Hz noise · 0 Hz shift · Free-running crystals · Verified lock · Auto waveform · 96 dB sensitivity ceiling';
const vhfUhfSuiteSettings='40 W TX · −174 dBm/Hz noise · 3 dB reserve · 144/450 MHz shift · Auto waveform · Up to 250 dB path loss';
const insideGroup=(groupFrame,item)=>{
    const box=item?.geometry.frame;
    return box&&box.x>groupFrame.x&&box.y>groupFrame.y&&
        box.x+box.w<groupFrame.x+groupFrame.w&&box.y+box.h<groupFrame.y+groupFrame.h;
};
const hfFrame=groupFrames.find(box=>insideGroup(box,control('HF Test Suites')));
const sub9Frame=groupFrames.find(box=>insideGroup(box,control(sub9SuiteTitle)));
const clockFrame=groupFrames.find(box=>insideGroup(box,control('Clock sync stress')));
assert(clockFrame&&sub9Frame&&clockFrame.y===sub9Frame.y&&clockFrame.x+clockFrame.w<=sub9Frame.x&&
    insideGroup(clockFrame,control(clockSuiteAction))&&
    insideGroup(clockFrame,control('10ms sync · 10ms region · 0ms offset · 70ms audio')),
    'The browser omitted the separate Clock sync stress suite settings or action');
const emeFrame=groupFrames.find(box=>insideGroup(box,control('Earth–Moon–Earth Test Suites')));
const acousticFrame=groupFrames.find(box=>insideGroup(box,control(acousticSuiteTitle)));
const vhfUhfFrame=groupFrames.find(box=>insideGroup(box,control('VHF and UHF Test Suites')));
const falseAdmissionsFrame=groupFrames.find(box=>insideGroup(box,control('False Admissions')));
assert(hfFrame&&hfFrame.x===clockFrame.x&&hfFrame.x+hfFrame.w===sub9Frame.x+sub9Frame.w&&
    hfFrame.y>=Math.max(clockFrame.y+clockFrame.h,sub9Frame.y+sub9Frame.h),
    'The HF group did not span the second row below Clock sync stress and Sub9kHz');
const orderedFrames=[hfFrame,emeFrame,acousticFrame,vhfUhfFrame,falseAdmissionsFrame];
assert(orderedFrames.every((box,index)=>box&&(index===0||orderedFrames[index-1].y+orderedFrames[index-1].h<=box.y)),
    'The browser did not publish the remaining Matrix Test Suites groups in order');
const falseActions=snapshot.controls.filter(item=>item.kind==='action'&&insideGroup(falseAdmissionsFrame,item));
assert.deepEqual(falseActions.map(item=>item.label).sort(),[
    'False Admissions All Test Suites','HF IC-7100','HF GPSDO','HF Mediocre','HF Free-Running Crystal',
    'Sub9kHz GPSDO TCXO','Sub9kHz GPSDO OCXO','EME GPSDO OCXO','EME GPSDO hobbyist XO',
    'EME Wide IF','EME Mediocre Lead-in','EME IC-7100 Lead-in','Acoustic','VHF Mediocre',
    'VHF IC-7100','VHF GPSDO','UHF IC-7100','UHF GPSDO'
].sort(),'The browser omitted a False Admissions preset');
assert(falseActions.every(item=>item.enabled),'A False Admissions action was disabled while idle');
assert([suiteSettings,'HF - All Test Suites',...hfSuiteActions].every(label=>insideGroup(hfFrame,control(label))),
    'The boxed HF group omitted a suite action, title, or the shared link configuration');
assert([sub9SuiteSettings,'Sub9kHz - All Test Suites',...sub9SuiteActions].every(label=>insideGroup(sub9Frame,control(label))),
    'The boxed Sub-9kHz group omitted a suite action or the fixed link configuration');
assert([emeSuiteSettings,emeAllAction,...emeSuiteActions].every(label=>insideGroup(emeFrame,control(label))),
    'The boxed EME group omitted a suite action or link configuration');
assert([acousticSuiteSettings,acousticSuiteAction,acousticAllAction].every(label=>insideGroup(acousticFrame,control(label))),
    'The boxed Acoustic group omitted its fixed link settings or a suite action');
assert([vhfUhfSuiteSettings,...vhfUhfActions,vhfUhfAllAction].every(label=>insideGroup(vhfUhfFrame,control(label))),
    'The VHF/UHF box omitted its settings, 250 dB ceiling, or a suite action');
assert.equal(control('Load EME in Console'),undefined,'The Test Suites tab retained a redundant EME Console loader');
assert(['All Test Suites','Cancel','Test to Fail',...suiteGraphs.map(graph=>graph.label)].every(label=>
    control(label).geometry.frame.y>=falseAdmissionsFrame.y+falseAdmissionsFrame.h),'A global control is inside a Matrix suite group');
const resultsFrame=control('Test suite results').geometry.frame;
assert(resultsFrame.y>=control('All Test Suites').geometry.frame.y+control('All Test Suites').geometry.frame.h&&
    resultsFrame.h>=160&&resultsFrame.x+resultsFrame.w<=snapshot.layout.page.x+snapshot.layout.page.w,
    'The suite results are too small or overlap controls in the scrollable page');
await send(encodeViewport(suiteWidth,suiteHeight));
await wait(()=>snapshot.layout.width===suiteWidth&&snapshot.layout.height===suiteHeight);
// Observe the renderer make progress on the shorter Acoustic round before cancelling.
await act(2,control('Run 4 FHSS').id,'skip');
await act(2,control('Run 5 FHSS').id,'fake-eu');
await act(2,control('Run 6 FHSS loss').id,'99');
assert.equal(ssbFilter().selected,'soft-2400');
const falseAcoustic=falseActions.find(item=>item.label==='Acoustic');
await act(4,falseAcoustic.id);
await wait(()=>suiteResults()?.startsWith('False Admissions')&&
    suiteResults().includes('Wrong-key transmission · Target 1200 s')&&
    /Rendered IQ samples CPU [1-9]/.test(suiteResults()));
assert.doesNotMatch(suiteResults(),/Run [123] · /);
assert.doesNotMatch(suiteResults(),/Run [4567] · |FHSS loss|Helper Carrier|Aux only/);
assert.match(suiteResults(),/SSB filter n\/a/,'Acoustic False Admissions applied a radio filter');
assert.equal(ssbFilter().enabled,false,'False Admissions allowed changing the SSB filter');
await act(4,control('Cancel').id);
await wait(()=>suiteResults()?.includes('Cancelled')&&control('False Admissions All Test Suites')?.enabled);
assert(ssbFilter().enabled&&ssbFilter().selected==='soft-2400','Cancellation lost the SSB selection');
await act(2,ssbFilter().id,'wide-soft-3000');
assert(!suiteResults().includes(' · Failed'),'The browser could not start the Acoustic plan');
for(let i=0;i<fhssLabels.length;i++)await act(2,control(fhssLabels[i]).id,fhssDefaults[i]);
// Check the four FHSS runs on one short case, then cancel the batch.
await act(2,control(carrierLabels[3]).id,'Aux only -10dB');
await act(4,control('Acoustic - All Spreads').id);
await wait(()=>suiteResults()?.includes('Run 4 · Fake: FCC · 0.4 s dwell · 30% FHSS loss · Aux only -10dB · ')&&
    suiteResults().includes('Run 5 · Fake: FCC · 20 s dwell · 30% FHSS loss · ')&&
    suiteResults().includes('Run 6 · Fake: FCC · 40 s dwell · 30% FHSS loss · ')&&
    suiteResults().includes('Run 7 · Fake: FCC · 0.4 s dwell · 30% FHSS loss · Helper Carrier +13dB · '));
assert(fhssLabels.every(label=>!control(label).enabled),'An active suite allowed editing its FHSS settings');
assert(carrierLabels.every(label=>!control(label).enabled),'An active suite allowed editing its carrier settings');
assert.equal(ssbFilter().enabled,false,'An active suite allowed editing its SSB filter');
await act(4,control('Cancel').id);
await wait(()=>suiteResults()?.includes('Cancelled')&&control('Acoustic - All Spreads')?.enabled);
assert(fhssLabels.every(label=>control(label).enabled),'Cancelling a suite left FHSS controls locked');
assert(carrierLabels.every(label=>control(label).enabled),'Cancelling a suite left carrier controls locked');
assert(ssbFilter().enabled,'Cancelling a suite left the SSB filter locked');
assert.equal(ssbFilter().selected,'wide-soft-3000','Cancelling a suite lost the Wide Soft selection');
await act(2,ssbFilter().id,'off');
assert.equal(ssbFilter().selected,'off','Matrix Test Suites lost the unfiltered baseline option');
for(const n of [4,5,6,7])await act(2,control(`Run ${n} FHSS`).id,'skip');
await act(2,control(carrierLabels[3]).id,carrierDefaults[3]);
// Keep the full spread/plan checks below on the standalone baseline.
await act(2,control(overlapLabels[0]).id,'skip');
await act(2,control(overlapLabels[1]).id,'skip');
const suiteStart=received.length;
await act(4,control('All Test Suites').id);
await wait(()=>suiteResults()?.includes('\nUHF GPSDO\n')&&suiteResults()?.includes(' · Running'));
assert.equal([...suiteResults().matchAll(/ · Running\b/g)].length,1,'Browser suite admitted more than one simulation');
assert(snapshot.controls.some(item=>item.kind==='label'&&item.text?.includes('Browser runs one case at a time')),
    'Browser suite did not explain why the other cases are queued');
assert(overlapLabels.every(label=>!control(label).enabled));
assert(carrierLabels.every(label=>!control(label).enabled));
assert.doesNotMatch(suiteResults(),/^Run [12] · /m);
assert.equal([...suiteResults().matchAll(/^Run 3 · no overlap · /gm)].length,130);
const combinedReport=suiteResults().replace(/^Run 3 · no overlap · /gm,'');
assert.match(combinedReport,/One replay per case · DATA 0101010101/,
    'The combined run did not identify its non-nominal Acoustic stress case');
assert.match(combinedReport,/Acoustic · 1 W TX · 4\.21 dB loss · −73\.5 dBm\/Hz noise · 96 dB sensitivity ceiling applied as attenuation/);
assert.match(combinedReport,/One scheduled RF interruption per DATA word · up to one third of modeled TX energy headroom/);
assert.match(combinedReport,/Scheduled RF interruption · DATA word 1.*--data-outage \d+:\d+:[\d.eE+-]+.*duration .*nominal TX energy lost.*energy-only margin /);
assert.match(combinedReport,/Scheduled RF interruption · DATA word 1.*energy-loss limit \d+\.\d+% of nominal TX energy/);
assert.match(combinedReport,/Highest planned loss on a 0\.1 dB grid up to 210 dB/);
assert.match(combinedReport,/Oscillator environment · Auto \(verified GPSDO lock, indoor operation otherwise\)/);
const vhfUhfCeiling=/VHF\/UHF · 40 W TX · 144\/450 MHz RF shift · Highest planned loss on a 0\.1 dB grid up to 250 dB/;
assert.match(combinedReport,vhfUhfCeiling);
assert(!combinedReport.includes('\nUHF Mediocre\n'),'All Test Suites scheduled the removed UHF Mediocre suite');
const suiteSections=(report,headings)=>{
    const offsets=headings.map(heading=>report.indexOf(`\n${heading}\n`));
    assert(offsets.every((offset,index)=>offset>=0&&(index===0||offset>offsets[index-1])),
        'The report omitted a suite or displayed the suite headings out of order');
    return offsets.map((start,index)=>report.slice(start,offsets[index+1]??report.length));
};
const sections=suiteSections(combinedReport,[...earlierSuiteHeadings,...vhfUhfHeadings]);
const suiteLosses=results=>[...results.matchAll(/planned (\d+\.\d+) dB loss/g)].map(match=>Number(match[1]));
const suiteSpreads=section=>section.split('\n').filter(line=>/^\S.* · /.test(line))
    .map(line=>line.split(' · ',1)[0]);
const propagationSeeds=report=>[...report.matchAll(/ · propagation seed (\d+)$/gm)].map(match=>match[1]);
const seenSuiteSeeds=new Set();
const checkFreshSuiteSeeds=report=>{
    const seeds=propagationSeeds(report);
    assert(seeds.length>0,'A launched Matrix suite omitted its propagation seeds');
    for(const seed of seeds) {
        assert(!seenSuiteSeeds.has(seed),'A Matrix suite reused its propagation seed');
        seenSuiteSeeds.add(seed);
    }
};
const checkObserverRatios=report=>{
    for(const line of report.split('\n').filter(line=>/ · planned \d+(?:\.\d+)? dB loss/.test(line))) {
        const value=Number(line.match(/ · Modeled LPI Observer\/RX ≈([\d.eE+-]+)×/)?.[1]);
        assert(Number.isFinite(value)&&value>0,'A runnable Matrix case omitted its modeled LPI observer ratio');
    }
};
checkObserverRatios(combinedReport);
checkFreshSuiteSeeds(combinedReport);
for(const section of sections.slice(0,suiteHeadings.length)) {
    const losses=suiteLosses(section);
    assert.equal(losses.length,13,'An accepted HF suite omitted a declared spread');
    assert(losses.every(loss=>loss<=210)&&losses.some(loss=>loss<210),'An HF suite ignored the loss ceiling');
}
for(const section of sections.slice(suiteHeadings.length,suiteHeadings.length+sub9SuiteHeadings.length)) {
    assert.deepEqual(suiteLosses(section),[109,109,109],'A Sub-9kHz suite changed the fixed path loss or compatible spread count');
    assert.match(section,/\nNone 0Hz 0ms · /);
    assert.match(section,/\nSub9 best .* · /);
    assert.match(section,/ · RX plan [^·\n]+ · 2\.56 Hz IQ · ±[\d.e+-]+ Hz RX carrier · ±[\d.e+-]+ Hz RF envelope · ±[\d.e+-]+ ppm clock/,
        'The planned Sub9 case omitted its physical IQ rate or declared oscillator allowances');
    const moderate=section.match(/\nSub9 moderate .* × 2 copies · modeled margin (\d+\.\d+) dB · requested reserve 3 dB · contrast modeled with 33\.33% tone loss · uninterrupted margin (\d+\.\d+) dB/);
    assert(moderate&&Number(moderate[1])>=3&&Number(moderate[2])>=Number(moderate[1]),
        'Sub9 Moderate omitted its two-round geometry or its separate interruption and energy margins');
}
const emeStart=suiteHeadings.length+sub9SuiteHeadings.length;
const acousticIndex=emeStart+emeSuiteHeadings.length;
for(const section of sections.slice(emeStart,acousticIndex)) {
    assert.deepEqual(suiteLosses(section),[186],'All Test Suites did not queue a fixed EME focused case');
    assert.match(section,/\nEME focused 6Hz 0\.5ms · /);
}
for(const section of sections.slice(emeStart,emeStart+2))
    assert.match(section,/ · RF setup planned · Wide IF off · Preamble off · Shift tuning off/,
        'An ordinary EME case did not identify its planned RF setup');
assert.match(sections[emeStart+2],/ · Wide IF on \(12000 Hz center[^\n]* · Preamble off · Shift tuning fixed USB RX -10450 Hz/,
    'Direct Wide IF did not identify capture geometry, preamble status or the fixed receive-dial adjustment');
assert.match(sections[emeStart+3],/ · Wide IF on \(12000 Hz center[^\n]* · Preamble 14 of 35 words \(late-entry suffix\) · Shift tuning automatic RX sweep/,
    'The CB-class replay did not show its lead-in budget for automatic tuning after a missed sweep');
assert.match(sections[emeStart+4],/ · Wide IF on \(12000 Hz center[^\n]* · Preamble 3 of 35 words \(late-entry suffix\) · Shift tuning fixed USB RX -10450 Hz/,
    'The IC-class replay did not distinguish its shorter preamble and fixed receive-dial adjustment');
const acousticSection=sections[acousticIndex];
assert.deepEqual(suiteLosses(acousticSection),[4.21,4.21],
    'The Acoustic suite did not test both spreads at its fixed path loss');
assert.match(acousticSection,/\nNone 0Hz 0ms · /);
assert.match(acousticSection,/\nAcoustic worst 0\.5Hz 35ms · /);
assert.match(acousticSection,/requested reserve 96 dB/);
assert.match(acousticSection,/96 dB simulated attenuation · 3\.29 dB-Hz replay C\/N₀/);
const expectedSpreads=suiteSpreads(sections[0]);
const checkVhfUhfSections=vhfUhfSections=>{
    assert(vhfUhfSections.some(section=>suiteLosses(section).length>0),'VHF/UHF did not plan a runnable case');
    for(const section of vhfUhfSections) {
        assert.deepEqual(suiteSpreads(section),expectedSpreads,'A VHF/UHF suite omitted or duplicated a declared spread');
        assert(suiteLosses(section).every(loss=>loss<=250),'A VHF/UHF case exceeded its loss ceiling');
    }
};
checkVhfUhfSections(sections.slice(earlierSuiteHeadings.length));
const checkWideIf=section=>{
    assert.equal([...section.matchAll(/ · Wide IF on\b/g)].length,13,'A Free-Running Crystal case omitted its receive band requirement');
};
checkWideIf(sections[3]);
assert(suiteActions.every(label=>!control(label).enabled),'Matrix allowed another suite while one was running');
await act(4,control('Cancel').id);
await wait(()=>suiteActions.every(label=>control(label)?.enabled)&&suiteResults()?.includes('Cancelled'));
assert(!suiteResults().includes('Queued'),'Cancellation left a subsequent Matrix test suite queued');
await wait(()=>received.slice(suiteStart).filter(message=>message.type===102)
    .map(message=>decodeFrame(frame(102,message.bytes)).event)
    .some(event=>event.kind===0&&event.stream!==stream));
await act(3,control('Developer mode').id,'',0);
assert(matrixPreset()&&control('QR brightness'),'Leaving Test Suites via Developer mode did not restore the Console controls');
assert.equal(control('QR brightness').selected,'dark','Changing tabs lost the QR brightness selection');
assert.equal(control('Operation').selected,'live','Matrix suite changed the Console operation');
assert.equal(control('DSP workspace'),undefined,'Matrix Console showed DSP workspace outside Developer mode');
assert.equal(control('Baseband env.'),undefined,'Matrix Console showed the baseband environment outside Developer mode');
assert.equal(control('RF env.'),undefined,'Matrix Console showed the RF environment outside Developer mode');
await act(3,control('Developer mode').id,'',1);
assert.equal(control('DSP workspace')?.selected,'auto','Developer mode did not reveal the Matrix Console workspace');
assert.equal(control('Baseband env.')?.selected,'auto','Developer mode did not reveal the automatic baseband environment');
assert.equal(control('RF env.')?.selected,'inherit','Developer mode did not reveal the inherited RF environment');
await act(2,control('DSP workspace').id,'ram-50');
assert.equal(control('DSP workspace').selected,'ram-50');
await act(2,control('DSP workspace').id,'auto');
await act(3,control('Developer mode').id,'',0);
assert.equal(control('DSP workspace'),undefined,'Matrix Console kept showing DSP workspace after leaving Developer mode');
assert.equal(control('Baseband env.'),undefined,'Matrix Console kept showing the baseband environment after leaving Developer mode');
assert.equal(control('RF env.'),undefined,'Matrix Console kept showing the RF environment after leaving Developer mode');
await act(2,control('Operation').id,'simulation');
await act(3,control('Developer mode').id,'',1);
await act(11,snapshot.tabs.find(tab=>tab.label==='Test Suites').id);
await act(4,control(vhfUhfAllAction).id);
await wait(()=>suiteResults()?.includes('\nUHF GPSDO\n')&&suiteResults()?.includes(' · Running'));
const vhfUhfReport=suiteResults().replace(/^Run 3 · no overlap · /gm,'');
checkFreshSuiteSeeds(vhfUhfReport);
assert.match(vhfUhfReport,vhfUhfCeiling);
assert(!vhfUhfReport.includes('\nUHF Mediocre\n'),'VHF and UHF All Test Suites scheduled the removed UHF Mediocre suite');
assert(earlierSuiteHeadings.every(heading=>!vhfUhfReport.includes(`\n${heading}\n`)),
    'VHF and UHF All Test Suites also queued another test family');
checkVhfUhfSections(suiteSections(vhfUhfReport,vhfUhfHeadings));
await act(4,control('Cancel').id);
await wait(()=>suiteActions.every(label=>control(label)?.enabled)&&suiteResults()?.includes('Cancelled'));
assert(!suiteResults().includes('Queued'),'Cancellation left a VHF/UHF case queued');
for(const action of [clockSuiteAction,hfSuiteActions[2],hfSuiteActions[3]]) {
    const index=action===clockSuiteAction?2:hfSuiteActions.indexOf(action);
    await act(4,control(action).id);
    await wait(()=>suiteResults()?.includes(`\n${suiteHeadings[index]}\n`)&&suiteResults()?.includes(' · Running'));
    const report=suiteResults();
    assert.equal(report.includes('Clock sync · 10 ms accuracy · 10 ms region · 0 ms offset · 70 ms audio error per station'),
        action===clockSuiteAction,'Clock stress settings did not stay isolated from the ordinary suites');
    checkFreshSuiteSeeds(report);
    assert(!suiteHeadings.some((heading,other)=>other!==index&&report.includes(`\n${heading}\n`)),
        'An individual HF action ran a different suite');
    assert.equal(suiteLosses(report).length,13,'An individual HF action omitted an accepted spread');
    if(index===3)checkWideIf(report);
    await act(4,control('Cancel').id);
    await wait(()=>suiteActions.every(label=>control(label)?.enabled)&&suiteResults()?.includes('Cancelled'));
}

await act(3,control('Test to Fail').id,'',1);
assert.equal(control('Test to Fail').checked,true);
await act(4,control(sub9SuiteActions[1]).id);
assert.equal(control('Test to Fail').enabled,false,'Matrix allowed changing continuous mode during a run');
assert(suiteActions.every(label=>!control(label).enabled),'Matrix allowed a second suite during continuous testing');
const laterRound=()=>snapshot.controls.find(item=>item.kind==='label'&&/\bRound (?:[2-9]|[1-9]\d+)\b/.test(item.text));
await wait(()=>laterRound());
const repeatStatusId=laterRound().id;
const verifyFailureLog=()=>{
    const report=suiteResults();
    assert.doesNotMatch(report,/ · (?:Passed|Skipped|Cancelled|Running|Queued)\b/,
        'Matrix continuous testing logged an incomplete or nonfailure case');
    if(report)assert.match(report,/ · Failed\b/,'Matrix continuous results lack a failure record');
    if(report.includes(' s case wall'))assert.match(report,/\n  Estimated processing ceiling /,
        'Matrix continuous results omitted processing evidence for an executed failure');
    if(report)checkObserverRatios(report);
    const seeds=propagationSeeds(report);
    assert(new Set(seeds).size===seeds.length&&seeds.every(seed=>!seenSuiteSeeds.has(seed)),
        'Matrix continuous results reused a propagation seed');
};
verifyFailureLog();
await act(4,control('Cancel').id);
await wait(()=>control('Test to Fail')?.enabled&&suiteActions.every(label=>control(label)?.enabled)&&
    snapshot.controls.find(item=>item.id===repeatStatusId)?.text.startsWith('Cancelled'));
assert.equal(control('Cancel').enabled,false,'Matrix continuous suite remained cancellable after ending');
verifyFailureLog();
await act(3,control('Test to Fail').id,'',0);
assert.equal(control('Test to Fail').checked,false);

await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Modem').id);
assert.equal(control('Operation'),undefined,'Matrix setup duplicated the Console operation selector');
assert.equal(control('Waveform profile').selected,'auto','Matrix did not default to Auto waveform selection');
await act(2,control('Waveform profile').id,'6.25');
await act(2,control('Copies per word').id,'1');
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Simulation').id);
assert.equal(control('Simulation words'),undefined,'Matrix Simulation still offers a separate payload');
await act(3,control('Developer mode').id,'',0);
assert(snapshot.tabs.find(tab=>tab.label==='Console')?.selected&&
    matrixAdvancedTabs.every(label=>!snapshot.tabs.some(tab=>tab.label===label)),
    'Leaving Developer mode did not return to Console and hide advanced tabs');
await act(3,control('Developer mode').id,'',1);
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Simulation').id);
await act(2,control('Manual channel').id,'flat');
await act(2,control('Search mode').id,'blind');
await act(1,control('Block E/N0 (dB)').id,'50');
await act(1,control('Arrival offset (s)').id,'0.037');
for(const label of ['Manual carrier error (Hz)','Manual drift (Hz/s)','Manual clock error (ppm)',
    'Carrier radius (Hz)','Receiver ±clock trial (ppm)'])
    await act(1,control(label).id,'0');
await act(3,control('Developer mode').id,'',0);
await act(11,matrixConsoleTab.id);
assert.equal(control('Quiet slots').selected,'1');
assert.equal(control('Message format'),undefined);
await act(1,matrixMessageText().id,'t');
assert.equal(matrixTransmitBits().text,'1100001111','Matrix t should use one ten-bit DATA word');
await act(1,matrixMessageText().id,'A');
assert.equal(matrixTransmitBits().text,'1111111101 0000011111','Matrix A should use two ten-bit DATA words');
assert.match(matrixMessageText().label,/ →$/);
await act(1,matrixTransmitBits().id,'0010101101');
assert.match(matrixTransmitBits().label,/ →$/);
assert(control('Use bits  +'),'Matrix did not mark its active bits draft');
await act(4,control('Use text').id);
assert.match(matrixMessageText().label,/ →$/);
await act(4,control('Use bits').id);
assert.equal(matrixTransmitBits().text,'0010101101');
await act(2,control('Replay speed').id,'fit3');
assert.equal(control('Scope view').selected,'auto');
await act(2,control('Scope view').id,'transmit');
await act(4,control('Run simulation').id);
await wait(()=>matrixDecision()?.text.includes('DATA accepted · word 173'),15000);
await wait(matrixReplayComplete,15000);
assert.equal(control('Scope view').selected,'auto','Matrix did not restore the saved receive scope when TX finished');
assert.match(control('Signal details').text,/0010101101/,'Matrix raw message detail lost exact bits');
assert(matrixScroll().scroll.maximum>0);
assert.equal(matrixScroll().scroll.position,matrixScroll().scroll.maximum);
const tailDecision=matrixDecision().text;
assert.match(tailDecision,/^Message complete\nUTC address .* · latest scored at [\d.]+ s/,
    'Replay did not keep the last published decision and its score time visible');
const receivedMessage=control('Received signals').records[0].id;
await act(2,control('Received signals').id,receivedMessage);
const matrixMessagePosition=matrixScroll().scroll.position;
assert(matrixMessagePosition>0&&matrixMessagePosition<matrixScroll().scroll.maximum);
assert.match(matrixDecision().text,/^DATA accepted · word 173/);
const receivedAddress = Number(matrixDecision().text.match(/UTC address (\d+)/)?.[1]);
assert(receivedAddress > 0,'Matrix decision panel omitted the scored UTC address');
assert(control('Received words and closure').text.includes(`DATA UTC address ${receivedAddress} · word 173`));
assert.doesNotMatch(control('Received words and closure').text,/MESSAGE COMPLETE/);
assert.match(matrixWaterfall().caption,/dB.*noise/,'Matrix Console waterfall has no noise-relative scale');
assert.match(matrixScope().caption,/coherence \d+%.*12\.5 Hz downmix/,'Matrix Auto scope did not show the common-frequency trace');
assert.equal(matrixScope().wideBitmap,true);
assert.equal(matrixScope().bitmap.width,Math.min(1280,matrixScope().geometry.widget.w));
assert.notEqual(matrixWaterfall().wideBitmap,true);
assert(matrixPhase().caption.toLowerCase().includes('phase'),'Matrix Console phase plot has no selected receipt');
await act(2,control('Scope view').id,'tones');
assert.match(matrixScope().caption,/coherence \d+%.*12\.5 Hz downmix/,'Matrix browser scope did not show measured tone coherence');
await act(2,control('Scope view').id,'input');
assert.match(matrixScope().caption,/6\.14 s window · configured word 5\.12 s/,'Matrix Console scope does not show a fixed window around a complete word');
// Eight captured FFT rows advance 1.28 s from the last DATA tone into quiet.
await act(16,matrixScroll().id,'',0,matrixMessagePosition+8);
assert(matrixDecision().text.startsWith(`Message complete\nUTC address ${receivedAddress+1} ·`));
assert.match(control('Received words and closure').text,/MESSAGE COMPLETE.*1 scored quiet slot/);
await act(2,control('Received signals').id,receivedMessage);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
await act(2,control('Waterfall plane').id,'fft');
assert.equal(matrixWaterfall().label,'Captured FFT waterfall');
assert.match(matrixWaterfall().caption,/Hz audio · tune .*Measured FFT · sample \d+ · peak .* dB above modeled bin noise/);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
await act(2,control('Waterfall plane').id,'evidence');
assert.equal(matrixWaterfall().label,'Detector evidence waterfall');
assert.match(matrixWaterfall().caption,/corrected detector grid.*Position /);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
await act(2,control('Waterfall plane').id,'detector');
assert.equal(matrixWaterfall().label,'Detector waterfall');
assert.match(matrixWaterfall().caption,/corrected detector grid.*Position /);
await act(2,control('Scope view').id,'tones');
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
assert.match(matrixScope().caption,/^Tone 32/);
const normalScrollPage=matrixScroll().scroll.page;
const ctrlWheel=async(plot,steps)=>act(10,plot().id,'',4,steps);
await ctrlWheel(matrixScope,1);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
assert(matrixScroll().scroll.page<normalScrollPage);
assert.match(matrixScope().caption,/3\.07 s window/);
await ctrlWheel(matrixPhase,1);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
assert.match(matrixScope().caption,/1\.54 s window/);
await ctrlWheel(matrixWaterfall,-4);
assert.equal(matrixScroll().scroll.page,normalScrollPage);
assert.equal(matrixScroll().scroll.position,matrixMessagePosition);
assert.match(matrixScope().caption,/6\.14 s window/);
await ctrlWheel(matrixWaterfall,1);
await wait(()=>matrixScroll().scroll.position===matrixScroll().scroll.maximum&&
    matrixScroll().scroll.page===normalScrollPage,6000);
assert.equal(matrixDecision().text,tailDecision,'Matrix zoom idle did not restore the latest replay observation');
await act(2,control('Scope view').id,'input');
await act(16,matrixScroll().id,'',1,0);
assert.equal(matrixScroll().scroll.position,0);
assert.equal(control('Received signals').selected,receivedMessage);
assert.match(matrixScope().caption,/^Captured IQ .*ending at sample 512\b/);
await new Promise(resolve=>setTimeout(resolve,3100));
await tick();
assert.equal(matrixScroll().scroll.position,0,'Matrix snapped to live while holding the scrollbar');
await act(16,matrixScroll().id,'',0,matrixScroll().scroll.maximum);
assert.equal(matrixScroll().scroll.position,matrixScroll().scroll.maximum,'Matrix did not follow at the bottom');
await act(16,matrixScroll().id,'',0,0);
assert.equal(matrixScroll().scroll.position,0);
await act(8,matrixScroll().id);
assert.equal(matrixScroll().scroll.position,matrixScroll().scroll.maximum,'Matrix down arrow did not return to newest immediately');
await act(16,matrixScroll().id,'',0,0);
await wait(()=>matrixScroll().scroll.position===matrixScroll().scroll.maximum,6000);
await act(2,control('Scope view').id,'transmit');
assert.equal(matrixScope().label,'TX tone trace');
assert.match(matrixScope().caption,/Simulated TX source.*coherence 100%.*ending at sample 16384/);
assert.equal(matrixWaterfall().label,'TX waterfall');
assert.match(matrixWaterfall().caption,/Simulated TX source.*FFT bin power/);
assert.equal(control('Received signals').records.length,1);
await act(3,control('Developer mode').id,'',1);
const matrixProcessingTab=snapshot.tabs.find(tab=>tab.label==='Matrix Processing');
await act(11,matrixProcessingTab.id);
assert.match(control('Receiver processing').text,/^Automatic · 2 workers · /);
assert.match(control('Receiver processing').text,/Simulation rendered samples · CPU [1-9]\d* \/ GPU 0\b/);
assert.match(control('Receiver processing').text,/without Vulkan scoring/);
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Simulation').id);
assert(control('Carrier radius (Hz)'),'Developer Matrix Simulation omitted the receiver overrides');
assert.match(control('Applied simulation model').text,/Receiver overrides active/);
await act(11,matrixConsoleTab.id);
await act(2,control('Scope view').id,'input');
await act(11,matrixProcessingTab.id);
assert.equal(control('Clear received').enabled,true,'Matrix Processing lost the shared Clear received action');
await act(4,control('Clear received').id);
await act(11,matrixConsoleTab.id);
assert.equal(control('Received signals').records.length,0);
assert.equal(control('Signal details').text,'');
assert.equal(matrixScroll().scroll.maximum,0,'Matrix Clear left replay plot history');
assert.equal(control('Replay').enabled,false,'Matrix Clear left the discarded replay available');
await act(11,snapshot.tabs.find(tab=>tab.label==='Matrix Simulation').id);
assert(snapshot.controls.some(item=>item.kind==='bitmap'&&item.label==='Expected emitted composite · TX preview only'),
    'Standalone TX preview is missing from Matrix Simulation');
await act(11,matrixProcessingTab.id);
assert.match(control('Receiver processing').text,/ · 0 samples · /,'Matrix Clear left stale input samples');
assert.match(control('Receiver processing').text,/Energy scoring: 0 CPU \/ 0 GPU assignments/,
    'Matrix Clear left stale scoring assignments');

// WebAssembly has no physical GPU scorer. An explicit GPU-only run must show
// that failure while retaining the applied choice in Processing.
const matrixSetupTab=()=>snapshot.tabs.find(tab=>tab.label==='Matrix Modem');
await act(11,matrixSetupTab().id);
assert.equal(control('Radio IF (Hz)')?.text,'Off','Matrix Setup must default to the existing single RF reference');
assert.equal(control('IF radio oscillator')?.selected,'ic-7100','Matrix Setup lost the independent IF reference');
assert.equal(control('Tuned RX error (±Hz)')?.text,'Auto','Matrix Setup assumed a manual tune by default');
assert.equal(control('Receive IF')?.selected,'auto','Matrix Setup assumed custom wide audio capture by default');
assert(control('Receive IF').options.some(option=>option.id==='ordinary'),
    'Matrix Setup cannot restrict Auto to ordinary receive hardware');
assert(control('Receive IF').options.some(option=>option.id==='wide-eme'),
    'Matrix Setup did not expose the custom wide EME capture route');
assert(control('Receive IF').options.some(option=>option.id==='wide-eme-coarse'),
    'Matrix Setup did not expose the coarse-tuned wide EME capture route');
await act(2,control('Compute').id,'gpu');
await act(11,matrixConsoleTab.id);
await act(4,control('Run simulation').id);
await wait(()=>matrixStatus()?.text.includes('GPU scoring was required but is unavailable'));
await act(11,matrixProcessingTab.id);
assert.match(control('Receiver processing').text,/^GPU only · .* · 0 samples · /);
await act(11,matrixSetupTab().id);
await act(2,control('Compute').id,'automatic');

// Send one live word through the actual hosted playback path, with the test
// acknowledging the device's frames in place of a physical output device.
const matrixProfiles=control('Waveform profile').options;
assert.deepEqual(matrixProfiles.map(option=>option.id),
    ['auto','6.25','15.625','15.625-31.25','15.625-62.5','15.625/125','31.25','31.25-62.5','62.5','62.5-125','sub9']);
assert.equal(matrixProfiles[0].label,'Auto');
assert.equal(matrixProfiles.find(option=>option.id==='6.25').label,'6.25 Hz rate / 6.25 Hz spacing');
assert.equal(matrixProfiles.find(option=>option.id==='15.625-62.5').label,'15.625 Hz rate / 62.5 Hz spacing');
assert.equal(matrixProfiles.find(option=>option.id==='62.5-125').label,'62.5 Hz rate / 125 Hz spacing');
await act(11,matrixConsoleTab.id);
const carrierPresets=control('Carrier frequency').options;
assert.equal(carrierPresets.length,21);
assert.equal(carrierPresets[0].label,'Auto');
assert.equal(carrierPresets[1].label,'Sub9kHz 8.12500 kHz');
assert.equal(carrierPresets[20].label,'Sub9kHz 8.12595 kHz');
await act(3,control('Developer mode').id,'',1);
await act(1,control('Link command').id,
    '--modem matrix --carrier 8.12515kHz --shift 0 --path-loss-db 154 --oscillator off --spread-preset sub9-moderate --waveform auto');
await act(4,control('Load').id);
await wait(()=>matrixStatus()?.text.includes('FSK 0.0025 Hz rate / 0.005 Hz spacing'));
await act(11,matrixSetupTab().id);
for(const label of ['Copies per word','Cells per tone visit']) {
    const geometry=control(label);
    assert(geometry?.selected==='2'&&!geometry.enabled,'Sub9 Moderate lost its protected Auto geometry');
}
await act(11,matrixConsoleTab.id);
const matrixBudgetPresets=[
    ['TX power',[
        ['100W','100 W'],['4W','4 W'],['1W','1 W'],['100mW','100 mW'],['2mW','2 mW'],['1mW','1 mW'],
        ['30uW','30 uW'],['1uW','1 uW'],['50','Sub9kHz 50mW'],['1500','EME 1.5 kW']]],
    ['Loss (dB)',[
        ...[60,90,120,130,140,150,170,180,200,220,250,270].map(loss=>[String(loss),`${loss} dB`]),
        ['109','Sub9kHz Night 109dB'],['117','Sub9kHz Day 117dB'],['186','EME 186 dB']]],
    ['Noise (dBm/Hz)',[
        ['-108','HF 1.8MHz -108 dBm/Hz'],['-118','HF 3.5MHz -118 dBm/Hz'],
        ['-124','HF 5.3MHz -124 dBm/Hz'],['-127','HF 7.0MHz -127 dBm/Hz'],
        ['-132','HF 10.1MHz -132 dBm/Hz'],['-137','HF 14.0MHz -137 dBm/Hz'],
        ['-140','HF 18.0MHz -140 dBm/Hz'],['-143','HF 21.0MHz -143 dBm/Hz'],
        ['-144','HF 24.0MHz -144 dBm/Hz'],['-146','HF 28.0MHz -146 dBm/Hz'],
        ['-153','HF 50.0MHz -153 dBm/Hz'],['-165','VHF 144.0MHz -165 dBm/Hz'],
        ['-173','UHF 420.0MHz -173 dBm/Hz'],['-89','Sub9kHz Night -89dBm/Hz'],
        ['-94','Sub9kHz Day -94dBm/Hz'],['-178','EME -178 dBm/Hz']]],
    ['RF shift (Hz)',[
        ['0','0 kHz'],['1000000','1,000 kHz'],['3500000','3,500 kHz'],['7000000','7,000 kHz'],
        ['10000000','10,000 kHz'],['14000000','14,000 kHz'],['28000000','28,000 kHz'],
        ['164000','LowFER 164 kHz'],['169000','LowFER 169 kHz'],['172000','LowFER 172 kHz'],
        ['175000','LowFER 175 kHz'],['177000','LowFER 177 kHz'],['525000','MedFER 525 kHz'],
        ['13553500','HiFER ISM 13,553.5 kHz'],['13563500','HiFER ISM 13,563.5 kHz'],
        ['32000','Limited ISM 32 kHz'],['6766500','ISM 6,766.5 kHz'],['6790500','ISM 6,790.5 kHz'],
        ['13560000','ISM 13,560 kHz'],['26968500','ISM 26,968.5 kHz'],['27268500','ISM 27,268.5 kHz'],
        ['40664500','ISM 40,664.5 kHz'],['40692500','ISM 40,692.5 kHz'],
        ['169423500','EU ISM 169,423.5 kHz'],['169448500','EU ISM 169,448.5 kHz'],
        ['30000000','HF 30 MHz'],['144000000','VHF 144 MHz'],['450000000','UHF 450 MHz'],['5800000000','EME 5.8 GHz']]]
];
for(const [label,presets] of matrixBudgetPresets) {
    const field=control(label);
    assert.equal(field.kind,'text');
    assert.equal(field.readOnly,false);
    assert.deepEqual(field.options.filter(option=>option.enabled).map(option=>[option.id,option.label]),presets);
}
const fixedDoppler=()=>control('Fixed Doppler');
const dopplerPresets=['0.000000c','100 knots','-100 knots','100 mph','-100 mph','100 kph','-100 kph'];
assert.equal(fixedDoppler().kind,'text');
assert.deepEqual(fixedDoppler().options.map(option=>[option.id,option.label]),dopplerPresets.map(value=>[value,value]));
assert.equal(fixedDoppler().enabled,false,'Sub9 exposed an active RF shift adjustment');
const sub9ReplayLink=control('Link command').text;
const sub9ReplayBudget=matrixBudgetPresets.map(([label])=>control(label).text);
const matrixPresets=[
    ['Acoustic',{power:'1',unit:'w',loss:'4.21',noise:'-73.5',margin:'60',baseband:'crystal',rf:'crystal',
        spread:'none',shift:0,carrier:'Auto',waveform:'auto',
        command:'--tx-power 1W --path-loss-db 4.21 --noise-dbm-hz -73.5'}],
    ['Sub9',{power:'50',unit:'mw',loss:'109',noise:'-89',margin:'3',baseband:'gpsdo-xo',rf:'baseband-clock',
        spread:'sub9-best',shift:0,carrier:8125,waveform:'auto',command:'--tx-power 50mW --path-loss-db 109 --noise-dbm-hz -89'}],
    ['EME',{power:'1500',unit:'w',loss:'186',noise:'-178',margin:'3',baseband:'crystal',rf:'gpsdo-xo',
        spread:'eme-focused',shift:5.8e9,carrier:'Auto',waveform:'auto',command:'--tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178'}],
    ['HF',{power:'2',unit:'mw',loss:'140',noise:'-146',margin:'3',baseband:'crystal',rf:'ic-7100',
        spread:'hf-worst',shift:3e7,carrier:'Auto',waveform:'auto',command:'--tx-power 2mW --path-loss-db 140 --noise-dbm-hz -146'}],
    ['VHF',{power:'40',unit:'w',loss:'200',noise:'-174',margin:'3',baseband:'crystal',rf:'ic-7100',
        spread:'hf-best',shift:1.44e8,carrier:'Auto',waveform:'auto',command:'--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174'}],
    ['UHF',{power:'40',unit:'w',loss:'200',noise:'-174',margin:'3',baseband:'crystal',rf:'ic-7100',
        spread:'hf-best',shift:4.5e8,carrier:'Auto',waveform:'auto',command:'--tx-power 40W --path-loss-db 200 --noise-dbm-hz -174'}]
];
const linkCommandGeometry=control('Link command').geometry;
const loadLinkBox=control('Load').geometry.widget;
assert.equal(loadLinkBox.y,linkCommandGeometry.label.y,'Load is outside the Link command label row');
assert.equal(loadLinkBox.h,linkCommandGeometry.label.h,'Load does not fit the label row');
const chooseMatrixPreset=async(id)=>{
    const selector=matrixPreset();
    assert(selector?.enabled,`Console omitted configuration preset ${id}`);
    const selected=id.toLowerCase();
    await act(2,selector.id,selected);
    assert.equal(matrixPreset().selected,selected,`Matrix did not briefly display the ${id} preset`);
};
for(const [id,expected] of matrixPresets) {
    await chooseMatrixPreset(id);
    await wait(()=>{
        const command=control('Link command')?.text;
        return command?.includes(expected.command)&&Number(command.match(/--shift (\S+)/)?.[1])===expected.shift;
    });
    assert.equal(control('TX power').text,expected.power,`${id} set the wrong TX power`);
    assert.equal(control('Unit').selected,expected.unit,`${id} set the wrong TX power unit`);
    assert.equal(control('Loss (dB)').text,expected.loss,`${id} set the wrong path loss`);
    assert.equal(control('Noise (dBm/Hz)').text,expected.noise,`${id} set the wrong noise density`);
    assert.equal(control('Margin (dB)').text,expected.margin,`${id} set the wrong reserve`);
    assert.equal(control('Baseband osc.').selected,expected.baseband,`${id} set the wrong baseband reference`);
    assert.equal(control('Shift osc.').selected,expected.rf,`${id} set the wrong RF reference`);
    assert.equal(control('Doppler / delay').selected,expected.spread,`${id} set the wrong spread`);
    const displayShift=`${(expected.shift/1000).toLocaleString('en-US')} kHz`;
    assert.equal(control('RF shift (Hz)').text,displayShift,`${id} set the wrong RF shift or displayed it without kHz`);
    assert.equal(fixedDoppler().enabled,expected.shift!==0,`${id} set the wrong availability for fixed Doppler`);
    const carrier=control('Carrier frequency').text;
    assert.equal(carrier==='Auto'?carrier:Number(carrier),expected.carrier,`${id} set the wrong carrier`);
    assert(control('Link command').text.includes(`--waveform ${expected.waveform} `),
        `${id} exported the wrong waveform selection`);
    const environment=id==='Sub9'||id==='EME'?'verified-lock':'auto';
    assert(control('Link command').text.includes(`--oscillator-environment ${environment}`),
        `${id} exported the wrong oscillator environment`);
}
const savedUhfCommand=control('Link command').text;
assert.match(savedUhfCommand,/--carrier auto(?:\s|$)/,'UHF exported the wrong carrier selection');
await wait(()=>snapshot.controls.some(item=>item.kind==='label'&&item.text==='Accepted'));
await wait(()=>matrixPreset()?.selected==='select',2500);
assert.equal(control('Link command').text,savedUhfCommand,'Returning to Select preset reloaded the link');
assert.equal(control('Lead-in repeats').enabled,false,'UHF enabled a tuning preamble');
await act(11,matrixSetupTab().id);
assert.equal(control('Receive IF').selected,'auto','The UHF preset forced a receive IF');
assert.match(control('Link estimate and selected settings').text,/6\.25 Hz rate \/ 62\.5 Hz spacing · independently keyed MFSK/);
assert.match(control('Link estimate and selected settings').text,/^32 tone positions · 1850 Hz audio center$/m,
    'The UHF plan did not fit ordinary audio capture');
await act(11,matrixConsoleTab.id);
await act(5,control('Noise (dBm/Hz)').id,'-173');
assert.equal(control('Noise (dBm/Hz)').text,'-173');
await wait(()=>control('Link command')?.text.includes('--noise-dbm-hz -173 '));
assert.equal(control('Link command').text,savedUhfCommand.replace('--noise-dbm-hz -174 ','--noise-dbm-hz -173 '),
    'Selecting a frequency-labeled noise preset changed another link setting');
await act(5,fixedDoppler().id,'100 knots');
await wait(()=>/--doppler \S+/.test(control('Link command')?.text??''));
assert.equal(control('RF shift (Hz)').text,'450,000 kHz','Fixed Doppler changed the nominal RF shift');
assert.equal(Number(control('Link command').text.match(/--shift (\S+)/)?.[1]),450e6,
    'Fixed Doppler overwrote the nominal RF shift in the saved link command');
await act(11,matrixSetupTab().id);
const adjustedShift=control('Link estimate and selected settings').text.match(/^Adjusted RF shift[^\n]*?([\d,]+(?:\.\d+)?)\s*kHz\b/m);
assert(adjustedShift,'Matrix did not show the effective RF shift for external tuning');
assert(Math.abs(Number(adjustedShift[1].replaceAll(',',''))-449999.92278)<.001,
    'A positive receding velocity did not lower the RF shift by the expected amount');
await act(11,matrixConsoleTab.id);
await act(5,control('RF shift (Hz)').id,'144000000');
await wait(()=>control('RF shift (Hz)')?.text==='144,000 kHz'&&Number(control('Link command')?.text.match(/--shift (\S+)/)?.[1])===144e6);
await chooseMatrixPreset('EME');
await wait(()=>control('Link command')?.text.includes('--rf-oscillator gpsdo-xo'));
assert.equal(control('Lead-in repeats').displayText,'Auto · Off','Verified-lock EME added a lead-in');
await act(1,control('Link command').id,
    '--rf-oscillator cb-ssb --oscillator-environment auto --receive-if wide-eme-coarse');
await act(4,control('Load').id);
await wait(()=>control('Lead-in repeats')?.enabled&&control('Lead-in repeats').displayText==='Auto · 1');
assert.deepEqual(control('Lead-in repeats').options.map(option=>option.id),['auto','0','1','2','3','4','5','6','7','8']);
assert.equal(control('Lead-in repeats').options[1].label,'Off');
await act(2,control('Lead-in repeats').id,'2');
assert.equal(control('Lead-in repeats').selected,'2','The browser did not apply the requested EME lead-in repeats');
assert.equal(matrixTransmitBits().text,'0010101101',
    'The EME lead-in selector replaced the exact payload bits');
await act(3,control('Developer mode').id,'',0);
assert.equal(control('Lead-in repeats'),undefined,'The wide EME plan exposed lead-in repeats outside Developer mode');
await act(3,control('Developer mode').id,'',1);
assert.equal(control('Lead-in repeats').selected,'2','Developer mode toggle lost the selected lead-in repeats');
await act(2,control('Lead-in repeats').id,'auto');
const verifiedEmeCommand='--modem matrix --tx-power 1500W --path-loss-db 186 --noise-dbm-hz -178 --extra-margin-db 3 '+
    '--oscillator crystal --rf-oscillator gpsdo-xo --spread-preset eme-focused --waveform auto '+
    '--shift 5.8e+09 --carrier auto --oscillator-environment verified-lock';
await act(1,control('Link command').id,verifiedEmeCommand);
await act(4,control('Load').id);
await wait(()=>control('Lead-in repeats')?.enabled===false&&matrixStatus()?.text.startsWith('FSK 62.5 Hz rate / 62.5 Hz spacing · independently keyed MFSK'));
assert.equal(control('Lead-in repeats').displayText,'Auto · Off',
    'The verified-lock command retained the coarse capture’s automatic lead-in');
await act(11,matrixSetupTab().id);
assert.equal(control('Receive IF').selected,'auto','The verified-lock command retained an explicit coarse IF');
await act(11,matrixConsoleTab.id);
await chooseMatrixPreset('Acoustic');
await wait(()=>control('Link command')?.text.includes('--extra-margin-db 60'));
assert.equal(control('Lead-in repeats').enabled,false,'The Acoustic preset retained a usable EME lead-in control');
assert.match(matrixStatus()?.text??'',/^FSK 62\.5 Hz rate \/ 62\.5 Hz spacing/,
    'Acoustic Auto preset did not resolve to 62.5 Hz rate and spacing');
await act(11,matrixSetupTab().id);
const acousticEstimate=control('Link estimate and selected settings').text;
assert(acousticEstimate.includes('62.5 Hz rate / 62.5 Hz spacing')&&
    acousticEstimate.includes('1 copies · 1 cells per tone · 0.51 s per 10-bit word')&&
    acousticEstimate.includes('requested 60.00 dB'),
    'Acoustic Auto preset lost its 0.512 s waveform or requested reserve');
await act(11,matrixConsoleTab.id);
await act(1,control('Link command').id,sub9ReplayLink);
await act(4,control('Load').id);
await act(5,control('Loss (dB)').id,'60');
await act(5,control('TX power').id,'30uW');
assert.equal(control('TX power').text,'30');
assert.equal(control('Unit').selected,'uw','The microwatt preset did not set its unit');
await wait(()=>control('Link command')?.text.includes('--tx-power 30uW --path-loss-db 60'));
await act(1,control('Link command').id,sub9ReplayLink);
await act(4,control('Load').id);
await act(2,control('Unit').id,'w');
await act(5,control('TX power').id,'50');
assert.equal(control('TX power').text,'50');
assert.equal(control('Unit').selected,'mw');
await act(5,control('Loss (dB)').id,'117');
await act(5,control('Noise (dBm/Hz)').id,'-94');
await wait(()=>control('Link command')?.text.includes('--tx-power 50mW --path-loss-db 117 --noise-dbm-hz -94'));
await act(1,control('Link command').id,sub9ReplayLink);
await act(4,control('Load').id);
assert.deepEqual(matrixBudgetPresets.map(([label])=>control(label).text),sub9ReplayBudget);
await act(2,control('Waterfall plane').id,'spectrum');
await act(4,control('Run simulation').id);
await wait(()=>matrixDecision()?.text.includes('DATA accepted · word 173'),15000);
await wait(matrixReplayComplete,15000);
assert.match(matrixWaterfall().caption,/1\.25 mHz steps \/ 5\.00 mHz resolution/);
assert.equal(control('Received signals').records.length,1);
await act(1,control('Link command').id,'--modem matrix --carrier auto --path-loss-db 100 --spread-preset none --waveform 62.5');
await act(4,control('Load').id);
await act(4,control('Run simulation').id);
await wait(()=>matrixDecision()?.text.includes('DATA accepted · word 173'),15000);
await wait(matrixReplayComplete,15000);
const fastMessage=control('Received signals').records[0].id;
await act(2,control('Received signals').id,fastMessage);
assert.match(matrixDecision().text,/^DATA accepted · word 173\nUTC address /);
const fastReceivedAddress=Number(matrixDecision().text.match(/UTC address (\d+)/)?.[1]);
assert(fastReceivedAddress>0,'Matrix compact DATA omitted its UTC key address');
const fastAddressRange=control('Signal details').text.match(/UTC addresses (\d+)–(\d+)/);
assert.equal(Number(fastAddressRange?.[1]),fastReceivedAddress);
const fastClosingAddress=Number(fastAddressRange?.[2]);
assert.equal(fastClosingAddress,fastReceivedAddress+1,
    'Matrix compact acquisition did not physically score the next quiet slot');
assert.match(matrixStatus()?.text??'',/^FSK 62\.5 Hz rate \/ 62\.5 Hz spacing · Sim 1\/1 words · closed/,
    'Matrix browser footer did not show the replay waveform and physical result');
// Use one compact text word, then restore the original raw draft for live TX.
await act(1,matrixMessageText().id,'t');
await act(4,control('Run simulation').id);
await wait(()=>matrixDecision()?.text.includes('DATA accepted · word 783'),15000);
await wait(matrixReplayComplete,15000);
const info=control('Signal details').text;
assert.match(info,/Bits: 1100001111/);
await act(4,control('Text').id);
assert.equal(control('Possible text').text,'t');
assert.equal(control('Possible text').readOnly,true);
await act(4,control('Info').id);
assert.equal(control('Signal details').text,info);
await act(1,matrixMessageText().id,'A');
await act(4,control('Use bits').id);
await act(2,control('Operation').id,'live');
assert.equal(control('TX Volume').selected,'50','Matrix TX Volume changed when returning to Live audio');
const transmitToHost=async (expectedFrames,openingPeriodMs)=>{
    let audioCursor=received.length,playbackFrames=0,playbackPeak=0,playbackDrained=false;
    await act(4,control('Transmit').id);
    const playbackDeadline=performance.now()+12000;
    while(!playbackDrained) {
        assert(performance.now()<playbackDeadline,'Matrix live output did not drain');
        await tick();
        for(;audioCursor<received.length;audioCursor++) {
            const message=received[audioCursor];
            if(message.type!==102)continue;
            const {kind,generation,stream,position,gain,presentationEpoch,samples}=decodeFrame(frame(102,message.bytes)).event;
            if(kind<2||kind>4)continue;
            assert.equal(gain,.5,'Matrix TX Volume did not reach the host playback stream');
            if(kind===2)await send(encodeAudio({kind:'playback_ready',generation,stream}));
            else {
                assert.equal(position,playbackFrames,'Matrix playback lost its frame sequence');
                if(kind===3&&position===0&&openingPeriodMs) {
                    const openingMs=Math.round(presentationEpoch*1000);
                    assert(openingMs>0&&openingMs%openingPeriodMs===0&&Math.abs(presentationEpoch*1000-openingMs)<.001,
                        'Matrix compact DATA must start on its scheduled UTC boundary');
                }
                for(const sample of samples)playbackPeak=Math.max(playbackPeak,Math.abs(sample));
                playbackFrames+=samples.length;
                playbackDrained=kind===4;
                if(playbackDrained) {
                    // A real host plays the queued PCM before acknowledging
                    // drain. Observe the header with that acknowledgement pending.
                    await wait(()=>matrixHeader()?.text==='Matrix transmitting',1500);
                    assert(control('Cancel')?.enabled,'Matrix disabled immediate cancellation during active playback');
                }
                await send(encodeAudio({kind:'playback_progress',generation,stream,position:playbackFrames,drained:playbackDrained}));
            }
        }
    }
    if(expectedFrames)assert.equal(playbackFrames,expectedFrames,'Matrix host playback rendered the wrong DATA duration');
    assert(playbackPeak>.65&&playbackPeak<.75,'Matrix host PCM omitted the waveform or applied gain twice');
};
const quietCountdown=()=>snapshot.controls.find(item=>item.kind==='action'&&/^Cancel \([1-5]\)$/.test(item.label));
await transmitToHost(24576,2048);
await wait(()=>quietCountdown());
assert.equal(quietCountdown().enabled,false,'Matrix let a short TX quiet wait be skipped during its lockout');
await wait(()=>control('Transmit')?.enabled);
assert.equal(control('Cancel quiet wait'),undefined,'A short TX quiet wait did not end on its own');

// Use two slower quiet slots so the lockout expires before the quiet interval.
await act(1,control('Link command').id,'--waveform 6.25');
await act(4,control('Load').id);
await wait(()=>/6\.25 ?Hz(?:\s*rate\s*\/|\/)\s*6\.25 ?Hz/.test(matrixStatus()?.text??''));
await act(2,control('Quiet slots').id,'2');
await wait(()=>control('Transmit')?.enabled&&matrixHeader()?.text==='Matrix receiving');
const resumeFrom=received.length;
await transmitToHost();
await wait(()=>quietCountdown());
assert.equal(quietCountdown().enabled,false,'Matrix let the operator skip quiet before the lockout elapsed');
assert.equal(control('Transmit').enabled,false,'Matrix allowed another TX during the quiet lockout');
let captureCursor=resumeFrom,resumedCapture;
const latestCapture=()=>{
    for(;captureCursor<received.length;captureCursor++) {
        const message=received[captureCursor];
        if(message.type===102&&message.bytes.readUInt32LE()===0)
            resumedCapture=decodeFrame(frame(102,message.bytes)).event;
    }
    return resumedCapture;
};
let capturePosition=0,captureStream,lastKeepalive=0;
const keepCaptureAlive=async ()=>{
    const input=latestCapture();
    if(!input)return;
    if(input.stream!==captureStream) {
        captureStream=input.stream;capturePosition=0;lastKeepalive=0;
    }
    if(performance.now()-lastKeepalive>=350) {
        await send(encodeAudio({kind:'capture',generation:input.generation,stream:input.stream,
            position:capturePosition,samples:captureSamples}));
        capturePosition+=captureSamples.length;
        lastKeepalive=performance.now();
    }
};
const forceDeadline=performance.now()+8000;
while(!control('Cancel quiet wait')?.enabled) {
    assert(performance.now()<forceDeadline,'Matrix did not enable an operator override of the TX quiet wait');
    await keepCaptureAlive();
    await tick();await new Promise(resolve=>setTimeout(resolve,25));
}
assert.equal(control('Transmit').enabled,false,'Matrix ended TX quiet before the operator skipped it');
await act(4,control('Cancel quiet wait').id);
await wait(()=>control('Transmit')?.enabled);
assert.equal(control('Cancel quiet wait'),undefined,'Matrix kept the force-cancel action after clearing the quiet wait');

// Noise uses its own temporary key and random DATA even with empty drafts.
// Acknowledge hosted PCM, then stop it while the stream is still active.
const originalText=matrixMessageText().text,originalBits=matrixTransmitBits().text;
await act(1,matrixMessageText().id,'');
await act(1,matrixTransmitBits().id,'');
await wait(()=>control('Transmit noise')?.enabled);
assert.equal(control('Transmit')?.enabled,false,'Empty Matrix drafts unexpectedly enabled normal TX');
const noiseTx=async stopWithCancel=>{
    let cursor=received.length,frames=0,peak=0,streamInfo;
    const noiseAction=()=>snapshot.controls.find(item=>item.kind==='action'&&item.label.endsWith('Stop noise'));
    await act(4,control('Transmit noise').id);
    const deadline=performance.now()+15000;
    while(frames<8192||peak<.1) {
        assert(performance.now()<deadline,'Matrix noise did not produce hosted PCM');
        await tick();
        for(;cursor<received.length;cursor++) {
            const message=received[cursor];
            if(message.type!==102)continue;
            const audio=decodeFrame(frame(102,message.bytes)).event;
            if(audio.kind===2) {
                streamInfo=audio;
                assert.equal(audio.gain,.5);
                await send(encodeAudio({kind:'playback_ready',generation:audio.generation,stream:audio.stream}));
            } else if(audio.kind===3||audio.kind===4) {
                assert(streamInfo&&audio.stream===streamInfo.stream,'Matrix noise changed playback stream');
                assert.equal(audio.position,frames);
                for(const sample of audio.samples)peak=Math.max(peak,Math.abs(sample));
                frames+=audio.samples.length;
                await send(encodeAudio({kind:'playback_progress',generation:audio.generation,
                    stream:audio.stream,position:frames,drained:false}));
            }
        }
        await new Promise(resolve=>setTimeout(resolve,5));
    }
    await wait(()=>matrixHeader()?.text==='Matrix transmitting noise'&&noiseAction()?.enabled);
    assert(control('Cancel')?.enabled,'Matrix noise did not expose Cancel');
    await act(4,(stopWithCancel?control('Cancel'):noiseAction()).id);
    const stopDeadline=performance.now()+10000;
    while(!control('Transmit noise')?.enabled) {
        assert(performance.now()<stopDeadline,'Matrix noise did not stop');
        await tick();
        for(;cursor<received.length;cursor++) {
            const message=received[cursor];
            if(message.type!==102)continue;
            const audio=decodeFrame(frame(102,message.bytes)).event;
            if(audio.kind===5)
                await send(encodeAudio({kind:'playback_cancelled',generation:audio.generation,stream:audio.stream}));
            else if(audio.kind===3||audio.kind===4) {
                frames+=audio.samples.length;
                await send(encodeAudio({kind:'playback_progress',generation:audio.generation,
                    stream:audio.stream,position:frames,drained:audio.kind===4}));
            }
        }
        await new Promise(resolve=>setTimeout(resolve,5));
    }
};
await noiseTx(false);
assert.equal(matrixMessageText().text,'','Noise altered the text draft');
assert.equal(matrixTransmitBits().text,'','Noise altered the bits draft');
await noiseTx(true);
await act(1,matrixMessageText().id,originalText);
await act(1,matrixTransmitBits().id,originalBits);

// Submit a bounded burst without a worker tick, overflowing the actual hosted
// 192000-sample capture queue. The condition must reach the Matrix header.
await keepCaptureAlive();
const captureInput=latestCapture();
assert(captureInput&&captureInput.stream===captureStream,'Matrix did not resume capture after TX');
const overrunEvents=received.length;
await send(Buffer.concat(Array.from({length:48},(_,packet)=>encodeAudio({kind:'capture',
    generation:captureInput.generation,stream:captureInput.stream,
    position:capturePosition+packet*captureSamples.length,samples:captureSamples}))));
await wait(()=>matrixHeader()?.text==='Matrix RX overflow · capture stopped');
assert.equal(matrixHeader().tone,4,'Matrix reported receive overflow without red status');
assert(received.slice(overrunEvents).some(message=>message.type===103&&message.bytes.includes('host capture overrun')),
    'Matrix overflow fixture missed the hosted audio queue overrun');

// Pump repeatedly across separate JS calls to exercise actual fiber root
// switching, not just a main() that never returns to the embedding host.
for(let i=0;i<50;i++){await tick();await new Promise(resolve=>setTimeout(resolve,2));}
await module.ccall('datapump_web_destroy',null,[],[],{async:true});
assert(!errors.some(error=>/Aborted|out of bounds|unreachable/i.test(error)),errors.join('\n'));
console.log('Actual Wasm initialization, Fast file and key operations, Matrix composer and navigation, and Matrix DATA, TX quiet wait, and capture overflow passed');
