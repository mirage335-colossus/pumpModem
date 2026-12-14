// Development host transport only; the isolated renderer and C++ own the UI.
import {createHostedFrontend} from '../web/hosted.mjs';

const maximumFrame=8*1024*1024+12;
const maximumRetainedSuiteText=256*1024;

export class InputBatcher {
    constructor(post,{delay=4,limit=2*maximumFrame}={}) {
        this.post=post;this.delay=delay;this.limit=limit;
        this.queue=[];this.bytes=0;this.running=false;this.timer=null;this.failure=null;this.pending=new Set();
    }
    send(bytes) {
        if(this.failure)return Promise.reject(this.failure);
        if(!(bytes instanceof Uint8Array)||bytes.length>maximumFrame||bytes.length<12)
            return Promise.reject(new Error('Invalid native frame'));
        if(this.bytes+bytes.length>this.limit||this.queue.length>=2048)
            return Promise.reject(new Error('Browser input queue exceeded its bound'));
        this.bytes+=bytes.length;
        const job=new Promise((resolve,reject)=>this.queue.push({bytes,resolve,reject}));
        const tracked=job.finally(()=>this.pending.delete(tracked));this.pending.add(tracked);
        this.schedule();return tracked;
    }
    schedule() {
        if(!this.running&&this.timer===null&&this.queue.length)
            this.timer=setTimeout(()=>{this.timer=null;this.flush();},this.delay);
    }
    async flush() {
        if(this.running||!this.queue.length)return;
        this.running=true;
        const batch=[];let size=0;
        // A legal large frame stands alone; 64 KiB is a batching target.
        while(this.queue.length&&(!batch.length||size+this.queue[0].bytes.length<=65536)) {
            const item=this.queue.shift();batch.push(item);size+=item.bytes.length;
        }
        const bytes=new Uint8Array(size);let at=0;
        for(const item of batch){bytes.set(item.bytes,at);at+=item.bytes.length;}
        try {
            await this.post(bytes);
            if(this.failure)throw this.failure;
            for(const item of batch)item.resolve();
        } catch(error) {
            for(const item of batch)item.reject(error);
            this.close(error);
        } finally {this.bytes-=size;this.running=false;this.schedule();}
    }
    drain() {
        // Fence the already accepted events without waiting for future PCM.
        return Promise.all([...this.pending]);
    }
    close(error=new Error('Worker stopped')) {
        this.failure=error;clearTimeout(this.timer);this.timer=null;
        for(const item of this.queue){this.bytes-=item.bytes.length;item.reject(error);}
        this.queue.length=0;
    }
}

export function feedFrames(bytes,deliver) {
    let at=0;
    while(at<bytes.length) {
        if(bytes.length-at<12)throw new Error('Truncated worker frame');
        const header=new DataView(bytes.buffer,bytes.byteOffset+at,12);
        const size=header.getUint32(8,true)+12;
        if(header.getUint32(0,true)!==0x31575044||size>maximumFrame||size>bytes.length-at)
            throw new Error('Invalid worker frame');
        deliver(bytes.subarray(at,at+size));at+=size;
    }
}

export async function boot(document,environment=window,frontend=createHostedFrontend) {
    const token=environment.location.hash.slice(1),status=document.querySelector('#status');
    const audio=document.querySelector('#audio'),stop=document.querySelector('#stop');
    let managed=false;
    let client='';
    let session='',view,stopped=false,heartbeat,resourcesTimer,files=null,snapshot=null;
    let terminalErrorTimer,heartbeatTerminalError;
    let simulationProfile=false,outputFailed=false,lastMatrixSuiteResults='';
    let startResolve;const started=new Promise(resolve=>startResolve=resolve);
    let serviceBarrier=Promise.resolve(),gatedBytes=0,gatedCount=0;
    const report=error=>{status.textContent=error?.message||String(error);};
    const request=async(path,body,signal,keepalive=false)=>{
        const headers={'X-Preview-Token':token,'X-Preview-Session':session};
        if(managed)headers['X-Preview-Client']=client;
        const response=await environment.fetch(path,{method:body===undefined?'GET':'POST',
            headers,body,signal,keepalive,cache:'no-store'});
        if(!response.ok){
            const error=new Error(await response.text());error.status=response.status;
            throw error;
        }
        return response;
    };
    const pause=ms=>new Promise(resolve=>environment.setTimeout(resolve,ms));
    const empty=new Uint8Array();
    const inputs=new InputBatcher(async bytes=>{
        await started;
        if(stopped||!session)throw new Error('Worker stopped');
        await request('/input',bytes);
    });
    const send=bytes=>{
        const kind=new DataView(bytes.buffer,bytes.byteOffset,12).getUint32(4,true);
        // File service UI sequences cannot overtake an unfinished import. Audio
        // and clocks must continue while the trusted host streams large files.
        if(kind!==2)return inputs.send(bytes);
        if(gatedBytes+bytes.length>maximumFrame||gatedCount>=128)
            return Promise.reject(new Error('Pending UI events exceeded their bound'));
        gatedBytes+=bytes.length;gatedCount++;
        return serviceBarrier.then(()=>inputs.send(bytes)).finally(()=>{gatedBytes-=bytes.length;gatedCount--;});
    };
    const choose=(service,signal)=>{
        if(signal.aborted)return Promise.resolve(null);
        const dialog=document.querySelector('#chooser'),input=document.querySelector('#path');
        document.querySelector('#choice-title').textContent=service.title;
        document.querySelector('#file-root').textContent='Host files beneath '+files+'; choose a relative path. Existing files are never overwritten.';
        input.value=service.kind==='save_file'?service.value||'':'';
        document.querySelector('#choose-path').onclick=()=>dialog.close('ok');
        document.querySelector('#cancel-path').onclick=()=>dialog.close('cancel');
        dialog.returnValue='';dialog.showModal();input.focus();
        return new Promise(resolve=>{
            const abort=()=>dialog.close('cancel');signal.addEventListener('abort',abort,{once:true});
            dialog.addEventListener('close',()=>{signal.removeEventListener('abort',abort);
                resolve(dialog.returnValue==='ok'?input.value:null);},{once:true});
        });
    };
    const handleService=async({request:service,event},signal)=>{
        let release;const previous=serviceBarrier;
        serviceBarrier=new Promise(resolve=>release=resolve);
        // The hosted adapter also aborts a chooser on its successful native
        // acknowledgment. That withdrawal must not cancel an authorized save.
        const cancel=()=>{
            if(String(snapshot?.generation)===String(event.generation)&&BigInt(snapshot.ack)>=BigInt(event.sequence))return;
            request('/cancel',JSON.stringify({target:event.target})).catch(()=>{});
        };
        try {
            await previous;await inputs.drain();
            if(signal.aborted)return {cancelled:true};
            let path='';
            if(service.kind==='clipboard')await environment.navigator.clipboard.writeText(service.value);
            else {
                if(!files)throw new Error('Restart with --files DIR to enable host file choices.');
                if(!['open_file','save_file'].includes(service.kind))throw new Error('This preview supports individual files, not folders.');
                path=await choose(service,signal);
                if(path===null||signal.aborted)return {cancelled:true};
            }
            signal.addEventListener('abort',cancel,{once:true});
            await request('/service',JSON.stringify({event,path,kind:service.kind}));
            return {handled:true};
        } finally {signal.removeEventListener('abort',cancel);release();}
    };
    const close=()=>{
        if(stopped)return;stopped=true;environment.clearInterval(heartbeat);environment.clearInterval(resourcesTimer);
        clearTimeout(terminalErrorTimer);inputs.close();
        if(session&&!managed)environment.navigator.sendBeacon('/close',JSON.stringify({token,session}));
        view?.dispose();audio.disabled=true;stop.disabled=true;snapshot=null;lastMatrixSuiteResults='';
    };
    const retainSuiteResults=next=>{
        if(next.length<=maximumRetainedSuiteText){lastMatrixSuiteResults=next;return;}
        const notice='[Earlier test results omitted]\n';
        const first=4096;
        lastMatrixSuiteResults=next.slice(0,first)+notice+
            next.slice(-(maximumRetainedSuiteText-first-notice.length));
    };
    const showWorkerFailure=()=>{
        if(!managed||!simulationProfile||!outputFailed)return false;
        const retainedResults=lastMatrixSuiteResults;
        close();
        const root=document.querySelector('#root');
        const section=document.createElement('section');
        const heading=document.createElement('h2');
        heading.textContent='Simulation connection ended';
        const explanation=document.createElement('p');
        explanation.textContent=retainedResults?
            'You can copy the last Test Suites report below. Running cases have no final result.':
            'No Matrix Test Suites results were available in the last worker update.';
        section.setAttribute('aria-label','Last Matrix Test Suites results');
        section.style.maxHeight='100%';section.style.overflow='auto';
        section.append(heading,explanation);
        if(retainedResults){
            const label=document.createElement('label');
            label.textContent='Last Matrix Test Suites results';
            const results=document.createElement('textarea');
            results.readOnly=true;
            results.setAttribute('aria-label','Last Matrix Test Suites results');
            results.value=retainedResults;
            results.style.boxSizing='border-box';results.style.width='100%';results.style.height='min(70vh,36rem)';
            results.style.whiteSpace='pre';results.style.userSelect='text';
            label.append(results);section.append(label);
        }
        root.replaceChildren(section);
        return true;
    };
    environment.addEventListener('pagehide',()=>{
        if(managed&&!stopped&&session)request('/detach',empty,undefined,true).catch(()=>{});
        close();
    },{once:true});
    try {
        if(!token)throw new Error('Open the complete URL printed by preview.py, including its # token.');
        const config=await (await request('/host-config')).json();
        if(stopped)return;
        if(!['preview','lab-simulation','lab-live'].includes(config?.profile)||typeof config.managed!=='boolean'||
                (config.profile==='preview'&&config.managed))throw new Error('Invalid worker host configuration');
        const lab=config.profile!=='preview',live=config.profile==='lab-live';
        managed=config.managed;
        simulationProfile=config.profile==='lab-simulation';
        if(lab){
            document.documentElement.style.colorScheme='dark';
            const title=live?'zLab Live/Duplex':'zLab simulation';
            document.title=title;
            document.querySelector('#host-title').textContent=title;
            audio.hidden=managed;
            audio.textContent=live?'Audio handled by local companion':'Live audio unavailable';
            audio.title='Audio is handled outside the browser.';
            if(managed)stop.textContent=live?'End Live/Duplex':'End simulation';
            if(live)document.querySelector('#lab-resources').hidden=false;
        }
        if(managed){
            environment.addEventListener('pageshow',event=>{if(event.persisted)environment.location.reload();});
            const key='datapump-lab-tab',storage=environment.sessionStorage;
            client=storage.getItem(key)||Array.from(environment.crypto.getRandomValues(new Uint8Array(32)),
                byte=>byte.toString(16).padStart(2,'0')).join('');
            storage.setItem(key,client);
        }
        const sources=await Promise.all(['renderer.mjs','protocol.mjs','style.css','audio_worklet.js'].map(async name=>{
            const response=await environment.fetch('/web/'+name);if(!response.ok)throw new Error('Missing browser asset '+name);return response.text();
        }));
        if(stopped)return;
        view=frontend({container:document.querySelector('#root'),rendererSource:sources[0],protocolSource:sources[1],
            styleText:sources[2],workletSource:sources[3],dark:lab,send,handleService,
            status:value=>{if(!stopped)report(value.reason||('Audio: '+value.state));}});
        await view.ready;
        if(stopped)return;
        let result;
        const attachDeadline=performance.now()+45000;
        while(!stopped){
            try{result=await (await request('/start',empty)).json();break;}
            catch(error){
                if(!managed||error.status!==425||performance.now()>=attachDeadline)throw error;
                report('Preparing the simulation…');
                await pause(500);
            }
        }
        if(!result)return;
        session=result.session;files=result.files;startResolve();
        if(stopped){
            if(managed)request('/detach',empty,undefined,true).catch(()=>{});
            else environment.navigator.sendBeacon('/close',JSON.stringify({token,session}));
            return;
        }
        heartbeat=environment.setInterval(()=>request('/heartbeat',empty).catch(error=>{
            if(stopped||(managed&&error.status!==410))return;
            report(error);
            if(!managed||!simulationProfile){close();return;}
            // Let an outstanding output poll supply the worker's specific
            // exit reason if the heartbeat saw session expiry first.
            heartbeatTerminalError=error;
            terminalErrorTimer=setTimeout(()=>{
                if(stopped)return;
                outputFailed=true;
                report(error);
                showWorkerFailure();
            },500);
        }),4000);
        if(!lab){audio.disabled=false;audio.onclick=()=>view.enableAudio().catch(report);}
        if(live){
            const showResources=async()=>{
                try{
                    const receipt=await (await request('/lab-resources')).json();
                    if(receipt&&!stopped)document.querySelector('#lab-resources').textContent=
                        'Local audio resources (bytes unless stated; workspace includes its buffer cap; process baseline excluded; this is not a total): '+JSON.stringify(receipt);
                }catch(error){if(!stopped)report(error);}
            };
            showResources();resourcesTimer=environment.setInterval(showResources,2000);
        }
        stop.disabled=false;stop.onclick=async()=>{
            try{
                await request('/stop',empty);
                close();
                report(managed?'Simulation ended. zLab is terminating the managed resource.':
                    'Worker stopped. Reload to start a fresh worker.');
            }catch(error){report(error);if(!managed)close();}
        };
        const connected=()=>report(managed?(result.simulation?'Simulation ready.':'Live/Duplex session open.'):
            'Native worker connected'+(result.simulation?' (simulation).':'.')+(files?' Host files: '+files: ' Host file choices are disabled.'));
        connected();
        let reconnecting=false,failures=0;
        while(!stopped) {
            let bytes;
            try{bytes=new Uint8Array(await (await request('/output')).arrayBuffer());}
            catch(error){
                if(!managed||!(error instanceof TypeError)||++failures>30){
                    outputFailed=true;
                    throw heartbeatTerminalError&&(!error.status||!error.message)?heartbeatTerminalError:error;
                }
                if(!reconnecting&&!stopped){report('Reconnecting to the simulation…');reconnecting=true;}
                await pause(1000);
                continue;
            }
            if(reconnecting&&!stopped){reconnecting=false;failures=0;connected();}
            if(!stopped)feedFrames(bytes,frame=>{
                if(new DataView(frame.buffer,frame.byteOffset,12).getUint32(4,true)===101) {
                    snapshot=JSON.parse(new TextDecoder().decode(frame.subarray(12)));
                    if(managed&&simulationProfile&&Array.isArray(snapshot.controls)) {
                        const result=snapshot.controls.find(control=>control?.label==='Test suite results');
                        if(result&&typeof result.text==='string')retainSuiteResults(result.text);
                    }
                }
                view.feed(frame);
            });
        }
    } catch(error) {
        if(!stopped){
            if(managed&&client&&!(error.status>=400))
                request('/browser-error',empty,undefined,true).catch(()=>{});
            report(error);
            if(!showWorkerFailure())close();
        }
    }
    finally {startResolve();}
}

if(typeof document!=='undefined')boot(document);
