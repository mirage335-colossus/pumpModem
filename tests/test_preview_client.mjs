import assert from 'node:assert/strict';
import {InputBatcher,feedFrames,boot} from '../tools/preview.mjs';
import {encodeViewport} from '../web/protocol.mjs';

const packet=encodeViewport(640,480);
let accept;const sent=[];
const batcher=new InputBatcher(bytes=>{sent.push(bytes);return new Promise(resolve=>accept=resolve);},{delay:0});
let resolved=false;
const first=batcher.send(packet).then(()=>resolved=true);
const second=batcher.send(packet);
await new Promise(resolve=>setTimeout(resolve,10));
assert.equal(resolved,false,'capture credits wait for host acceptance');
assert.equal(sent.length,1);assert.equal(sent[0].length,packet.length*2);
accept();await Promise.all([first,second]);assert.equal(batcher.bytes,0);

const delivered=[];feedFrames(sent[0],bytes=>delivered.push(bytes));
assert.equal(delivered.length,2);assert.deepEqual(delivered[0],packet);
assert.throws(()=>feedFrames(sent[0].slice(0,-1),()=>{}),/Invalid|Truncated/);
const invalid=packet.slice();invalid[0]=0;assert.throws(()=>feedFrames(invalid,()=>{}),/Invalid/);

// A single legal frame larger than the batching target is still accepted.
const large=new Uint8Array(100000);large.set(packet.subarray(0,12));
new DataView(large.buffer).setUint32(8,large.length-12,true);
const sizes=[];const largeBatcher=new InputBatcher(async b=>sizes.push(b.length),{delay:0});
await Promise.all([largeBatcher.send(large),largeBatcher.send(packet)]);
assert.deepEqual(sizes,[large.length,packet.length]);

const bounded=new InputBatcher(()=>new Promise(()=>{}),{delay:1000,limit:packet.length});
const queued=bounded.send(packet);const queuedRejected=assert.rejects(queued,/closed/);
await assert.rejects(bounded.send(packet),/bound/);bounded.close(new Error('closed'));await queuedRejected;
assert.equal(bounded.bytes,0);

let gate;const fence=new InputBatcher(()=>new Promise(resolve=>gate=resolve),{delay:0});
const earlier=fence.send(packet);await new Promise(resolve=>setTimeout(resolve,10));
let drained=false;const drain=fence.drain().then(()=>drained=true);
const later=fence.send(packet);gate();await earlier;await drain;
assert.equal(drained,true,'service fence must not wait for future audio');
await new Promise(resolve=>setTimeout(resolve,10));gate();await later;
console.log('Preview batching, admission credits, frame boundaries, bounds and service fence passed');

// Drive the parent host with an asynchronous frontend/HTTP double. This covers
// pagehide during startup and the adapter's abort on native acknowledgment.
const deferred=()=>{let resolve;const promise=new Promise(r=>resolve=r);return {promise,resolve};};
const response=value=>({ok:true,text:async()=>'',json:async()=>value,arrayBuffer:async()=>value});
const snapshotFrame=(controls,extra={})=>{
    const payload=new TextEncoder().encode(JSON.stringify({version:1,generation:'1',ack:'0',title:'Data Pump',controls,...extra}));
    const bytes=new Uint8Array(12+payload.length);
    new DataView(bytes.buffer).setUint32(0,0x31575044,true);
    new DataView(bytes.buffer).setUint32(4,101,true);
    new DataView(bytes.buffer).setUint32(8,payload.length,true);bytes.set(payload,12);
    return bytes.buffer;
};
function harness(profile='preview',managed=false) {
    const elements=new Map(),events={},calls=[],beacons=[],requests=[],intervals=[];
    const makeElement=tag=>({tagName:tag.toUpperCase(),children:[],style:{},textContent:'',value:'',disabled:true,
        setAttribute(name,value){this[name]=value;},append(...nodes){this.children.push(...nodes);},
        replaceChildren(...nodes){this.children=nodes;}});
    const document={documentElement:{style:{}},createElement:makeElement,
        querySelector:id=>{if(!elements.has(id))elements.set(id,id==='#root'?makeElement('main'):{disabled:true});return elements.get(id);}};
    const start=deferred(),output=deferred(),service=deferred(),ready=deferred(),seenStart=deferred(),seenService=deferred(),seenOutput=deferred();
    const environment={location:{hash:'#token'},navigator:{sendBeacon:(path,body)=>beacons.push(JSON.parse(body)),clipboard:{writeText:async()=>{}}},
        addEventListener:(event,handler)=>events[event]=handler,
        setInterval:(callback,delay)=>{const id=intervals.length;intervals.push({callback,delay,cleared:false});return id;},
        clearInterval:id=>{if(intervals[id])intervals[id].cleared=true;},
        fetch:async(path,options)=>{
            calls.push(path);requests.push({path,options});
            if(path==='/host-config')return response({profile,managed});
            if(path==='/start'){seenStart.resolve();return start.promise;}
            if(path==='/output'){seenOutput.resolve();return output.promise;}
            if(path==='/service'){seenService.resolve();return service.promise;}
            return response(null);
        }};
    let options,controller,disposed=0;
    const frontend=value=>{options=value;return {ready:ready.promise,dispose(){disposed++;},feed(){controller?.abort();}};};
    return {document,environment,frontend,start,output,service,ready,seenStart,seenService,seenOutput,events,calls,beacons,requests,intervals,
        get options(){return options;},get disposed(){return disposed;},set controller(value){controller=value;}};
}
{
    const h=harness();const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();await h.seenStart.promise;h.events.pagehide();
    h.start.resolve(response({session:'late-session'}));await running;
    assert.deepEqual(h.beacons,[{token:'token',session:'late-session'}]);
    assert.equal(h.calls.includes('/output'),false,'closed startup must not poll or heartbeat');
}
{
    const h=harness();const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'active-session'}));
    await h.seenStart.promise;
    // The deferred request lets the worker acknowledge before HTTP completion.
    const controller=new AbortController();h.controller=controller;
    const event={generation:'1',sequence:'2',target:'3'};
    const completion=h.options.handleService({request:{kind:'clipboard',value:'test'},event},controller.signal);
    await h.seenService.promise;
    const payload=new TextEncoder().encode(JSON.stringify({generation:'1',ack:'2'}));
    const snapshot=new Uint8Array(12+payload.length);snapshot.set(packet.subarray(0,12));snapshot.set(payload,12);
    const header=new DataView(snapshot.buffer);header.setUint32(4,101,true);header.setUint32(8,payload.length,true);
    h.output.resolve(response(snapshot.buffer));
    await new Promise(resolve=>controller.signal.addEventListener('abort',resolve,{once:true}));
    h.events.pagehide();h.service.resolve(response(null));
    assert.deepEqual(await completion,{handled:true});await running;
    assert.equal(h.calls.includes('/cancel'),false,'successful native acknowledgment must not cancel export');
}
console.log('Preview startup close and acknowledged service withdrawal passed');

function labHarness(profile='lab-simulation',managed=true) {
    const h=harness(profile,managed);
    h.environment.sessionStorage={getItem:()=>null,setItem(){}};
    h.environment.crypto={getRandomValues:bytes=>bytes.fill(1)};
    return h;
}
for(const [profile,managed] of [['preview',false],['lab-simulation',false],['lab-simulation',true],['lab-live',true],['lab-live',false]]) {
    const h=labHarness(profile,managed),running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'session',simulation:profile!=='lab-live'}));
    await h.seenOutput.promise;
    const lab=profile!=='preview',audio=h.document.querySelector('#audio'),stop=h.document.querySelector('#stop');
    assert.equal(h.options.dark,lab);
    assert.equal(audio.disabled,lab);
    assert.equal(typeof audio.onclick,lab?'undefined':'function');
    assert.equal(Boolean(audio.hidden),managed);
    assert.equal(h.calls.includes('/lab-resources'),profile==='lab-live');
    if(lab){
        assert.equal(h.document.documentElement.style.colorScheme,'dark');
        assert.equal(h.document.querySelector('#host-title').textContent,profile==='lab-live'?'zLab Live/Duplex':'zLab simulation');
        if(managed)assert.equal(stop.textContent,profile==='lab-live'?'End Live/Duplex':'End simulation');
    }
    h.events.pagehide();h.output.resolve(response(new ArrayBuffer(0)));await running;
    assert.equal(h.calls.includes('/detach'),managed);
    assert.equal(h.beacons.length,managed?0:1);
}
{
    const h=labHarness(),running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();await h.seenStart.promise;
    const resize=assert.rejects(h.options.send(packet),/Worker stopped/);
    const reason='The simulation is open in another browser tab.';
    h.start.resolve({ok:false,status:409,text:async()=>reason});
    await running;await resize;
    assert.equal(h.document.querySelector('#status').textContent,reason);
    assert.equal(h.calls.includes('/input'),false,'renderer resize must not send input after attach refusal');
}
{
    const h=labHarness(),running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();await h.seenStart.promise;h.events.pagehide();
    h.start.resolve(response({session:'late-session'}));await running;
    const detach=h.requests.find(request=>request.path==='/detach');
    assert.equal(detach.options.keepalive,true);
    assert.equal(detach.options.headers['X-Preview-Session'],'late-session');
    assert.deepEqual(h.beacons,[]);
}
{
    const h=labHarness();
    const resultText='Round 3 · Acoustic · Passed\n'+('completed result row\n'.repeat(20000));
    const frame=snapshotFrame([
        {label:'Encryption key entry',text:'SECRET-MUST-NOT-BE-SHOWN'},
        {label:'Link command',text:'PRIVATE-COMMAND-MUST-NOT-BE-SHOWN'},
        {label:'Test suite results',text:resultText},
    ],{user:'PRIVATE-USER-FIELD-MUST-NOT-BE-SHOWN'});
    let polls=0;const fetch=h.environment.fetch;
    h.environment.fetch=async(path,options)=>{
        if(path==='/output'&&++polls===1){h.seenOutput.resolve();return response(frame);}
        if(path==='/output')return {ok:false,status:500,text:async()=>'The native simulation worker exited with an error.'};
        return fetch(path,options);
    };
    const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'failed-session',simulation:true}));
    await h.seenStart.promise;
    await h.seenOutput.promise;
    await running;
    const root=h.document.querySelector('#root'),panel=root.children[0],textarea=panel.children[2].children[0];
    assert.equal(panel['aria-label'],'Last Matrix Test Suites results');
    assert.equal(textarea.readOnly,true);
    assert.ok(textarea.value.includes('Round 3 · Acoustic · Passed'));
    assert.ok(textarea.value.includes('completed result row'));
    assert.ok(textarea.value.length<=256*1024);
    assert.ok(textarea.value.includes('[Earlier test results omitted]'));
    assert.ok(!textarea.value.includes('SECRET-MUST-NOT-BE-SHOWN'));
    assert.ok(!textarea.value.includes('PRIVATE-COMMAND-MUST-NOT-BE-SHOWN'));
    assert.ok(!textarea.value.includes('PRIVATE-USER-FIELD-MUST-NOT-BE-SHOWN'));
    assert.equal(h.disposed,1,'worker failure must dispose the stale interactive frontend');
    assert.equal(h.document.querySelector('#status').textContent,'The native simulation worker exited with an error.');
}
{
    const h=labHarness(),heartbeatSeen=deferred(),pendingOutput=deferred();
    const fetch=h.environment.fetch;
    let outputPolls=0;
    h.environment.fetch=async(path,options)=>{
        if(path==='/output'&&++outputPolls===1){h.seenOutput.resolve();return response(snapshotFrame([
            {label:'Test suite results',text:'Round 1 · Acoustic · Passed'}]));}
        if(path==='/output')return pendingOutput.promise;
        if(path==='/heartbeat'){
            heartbeatSeen.resolve();
            return {ok:false,status:410,text:async()=>'The simulation page closed.'};
        }
        return fetch(path,options);
    };
    const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'heartbeat-expired',simulation:true}));
    await h.seenStart.promise;await h.seenOutput.promise;
    const heartbeat=h.intervals.find(interval=>interval.delay===4000);
    assert.ok(heartbeat,'managed simulation must register a session heartbeat');
    heartbeat.callback();await heartbeatSeen.promise;
    const deadline=Date.now()+2000;
    while(!h.document.querySelector('#root').children.length&&Date.now()<deadline)
        await new Promise(resolve=>setTimeout(resolve,20));
    pendingOutput.resolve(response(new ArrayBuffer(0)));
    await running;
    const panel=h.document.querySelector('#root').children[0];
    assert.equal(h.document.querySelector('#status').textContent,'The simulation page closed.');
    assert.ok(panel.children[2].children[0].value.includes('Round 1 · Acoustic · Passed'));
    assert.equal(h.disposed,1,'heartbeat expiry must dispose the interactive worker view');
}
{
    const h=labHarness(),heartbeatSeen=deferred(),pendingOutput=deferred();
    const fetch=h.environment.fetch;
    let outputPolls=0;
    h.environment.fetch=async(path,options)=>{
        if(path==='/output'&&++outputPolls===1){h.seenOutput.resolve();return response(snapshotFrame([
            {label:'Test suite results',text:'Round 2 · EME · Failed'}]));}
        if(path==='/output')return pendingOutput.promise;
        if(path==='/heartbeat'){
            heartbeatSeen.resolve();
            return {ok:false,status:410,text:async()=>'The simulation page closed.'};
        }
        return fetch(path,options);
    };
    const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'terminal-error-race',simulation:true}));
    await h.seenStart.promise;await h.seenOutput.promise;
    h.intervals.find(interval=>interval.delay===4000).callback();await heartbeatSeen.promise;
    pendingOutput.resolve({ok:false,status:410,
        text:async()=>'The simulation worker stopped because its output pipe stalled.'});
    await running;
    assert.equal(h.document.querySelector('#status').textContent,
        'The simulation worker stopped because its output pipe stalled.');
    const panel=h.document.querySelector('#root').children[0];
    assert.ok(panel.children[2].children[0].value.includes('Round 2 · EME · Failed'));
}
{
    const h=labHarness('lab-live',true);
    const frame=snapshotFrame([{label:'Test suite results',text:'not retained for live'}]);
    let polls=0;const fetch=h.environment.fetch;
    h.environment.fetch=async(path,options)=>path==='/output'&&++polls===1?(h.seenOutput.resolve(),response(frame)):
        path==='/output'?{ok:false,status:500,text:async()=>'worker failed'}:fetch(path,options);
    const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();h.start.resolve(response({session:'failed-live-session',simulation:false}));
    await h.seenStart.promise;await h.seenOutput.promise;
    await running;
    assert.equal(h.document.querySelector('#root').children.length,0,'live worker failure must not expose Matrix suite output');
}
{
    const h=labHarness();
    const fetch=h.environment.fetch;
    let attempts=0, progress;
    h.environment.setTimeout=callback=>setTimeout(callback,0);
    h.environment.fetch=async(path,options)=>{
        if(path==='/start'&&++attempts<=2)
            return {ok:false,status:425,text:async()=>'The worker is still starting.'};
        if(path==='/start')progress=h.document.querySelector('#status').textContent;
        return fetch(path,options);
    };
    const running=boot(h.document,h.environment,h.frontend);
    h.ready.resolve();await h.seenStart.promise;h.events.pagehide();
    h.start.resolve(response({session:'reset-session'}));await running;
    assert.equal(attempts,3);
    assert.equal(progress,'Preparing the simulation…');
}
console.log('Lab attach errors and authenticated page detachment passed');
