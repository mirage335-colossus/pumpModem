'use strict';
const fs=require('fs'), WS=require('ws');
const [site,tag]=process.argv.slice(2);
const url={"LV": "wss://sdr.k5nwz.com/ws/", "CO": "wss://sdr.fomitchev.net/ws/", "NM": "ws://www.kd5oh.net:8073/ws/", "AZ": "ws://openincident.com:7380/ws/", "UT": "wss://sdr.n7rix.com/ws/", "CA": "wss://fullerton.w6mfb.com/ws/"}[site];
const idleLimit={"LV": 2, "CO": 10, "NM": 2, "AZ": 6, "UT": 10, "CA": 10}[site];
const standby=process.argv[4]==='standby';
const finish={LV:'10:58:30',CO:'10:59:00',NM:'11:00:30',AZ:'11:00:00',CA:'10:58:45',UT:'10:58:00'}[site];
const end=Date.parse('2027-01-02T'+finish+'Z'), dial=145947000;
if(!url||!/^[A-Za-z0-9_-]+$/.test(tag)) throw Error('site or tag');
const log=(...v)=>console.log(Date.now(),site,...v);
log(url,'USB',dial,'90-23000 Hz 48000 sps, stop',new Date(end).toISOString());
if(standby)log('standby pending idle through 10:52Z');
let trial=0;
function connect(){
 if(Date.now()>end-10000||++trial>10)return;
 const id=tag+'-'+trial;
 const s=new WS(url,{handshakeTimeout:8500,maxPayload:2000000});
 let waiting=false,c={},profiles=[],n,sel,restore,fd,ts,bytes=0,closing=false,done=false,at=Date.now(),last=0;
 const send=j=>{if(s.readyState===1)s.send(JSON.stringify(j))};
 function stop(why,final=true){
   if(closing)return;closing=true;done=final;log(id,why,bytes);
   if(restore&&n===1&&c.sdr_id+'|'+c.profile_id===sel&&s.readyState===1){
     send({type:'selectprofile',params:{profile:restore,key:''}});log('restore',restore);setTimeout(()=>s.terminate(),1100);
   }else s.terminate();
 }
 const timer=setInterval(()=>{
   const now=Date.now();
   if(closing)return;
   if(now>=end)return stop('capture-end');
   if(waiting && (now>=Date.parse('2027-01-02T10:52:00Z') || n>idleLimit)) return stop('standby-end');
   if(!waiting && now-at>35000)return stop('no-audio',fd===undefined);
   if(s.readyState!==1||!c.center_freq||!c.samp_rate)return;
   if(c.allow_audio_recording===false)return stop('no-recording-permission');
   if(c.allow_audio_recording!==true||!['none','adpcm'].includes(c.audio_compression))return;
   if(dial<c.center_freq-c.samp_rate/2+10000 || dial+23000>c.center_freq+c.samp_rate/2-10000){
     if(fd!==undefined)return stop('band-changed');
     if(!profiles.length||n===undefined||sel)return;
     const vhf=profiles.filter(v=>/14[4567]|\b2\s*m\b/i.test(v.name));
     if(!waiting)log('VHF',JSON.stringify(vhf));
     const choices=vhf.filter(v=>/144\s*[-–]\s*14[68]|145(?:\.|\s*MHz)|2\s*m\s*(General|lower|satellite)|\b2\s*m\b(?!.*(?:APRS|repeaters|upper|weak|144\.))/i.test(v.name));
     if(site==='LV')choices.unshift(...vhf.filter(v=>/2 Meter Calling & Simplex/.test(v.name)));
     if(site==='UT')choices.unshift(...vhf.filter(v=>/2m-lower/i.test(v.name)));
     if(site==='NM')choices.sort((a,b)=>Number(b.id.startsWith('rtl2|'))-Number(a.id.startsWith('rtl2|')));
     const p=n===1?choices[0]:null;
     if(!p&&choices.length&&standby&&n>1&&n<=idleLimit&&now<Date.parse('2027-01-02T10:52:00Z')){
       if(!waiting)log('busy-no-switch, passively waiting',n);waiting=true;return;
     }
     if(!p)return stop(choices.length?'busy-no-switch':'no-matching-profile');
     waiting=false;at=now;sel=p.id;if(n===1)restore=c.sdr_id+'|'+c.profile_id;
     log('select',p.id,p.name); send({type:'selectprofile',params:{profile:sel,key:''}});return;
   }
   if(fd!==undefined)return;
   waiting=false;at=now;fd=fs.openSync(id+(c.audio_compression==='none'?'.s16':'.adpcm'),'wx');ts=fs.openSync(id+'.tsv','wx');
   send({type:'dspcontrol',params:{mod:'usb',low_cut:90,high_cut:23000,squelch_level:-150,offset_freq:dial-c.center_freq}});
   send({type:'dspcontrol',action:'start'});log(id,'start',c.center_freq,dial);
 },250);
 s.on('open',()=>{s.send('SERVER DE CLIENT client=openwebrx.js type=receiver');send({type:'connectionproperties',params:{output_rate:48000,hd_output_rate:48000}})});
 s.on('message',(buf,bin)=>{
   if(closing)return;
   if(bin){if(buf[0]!==2||fd===undefined||c.allow_audio_recording!==true)return;
    at=Date.now();fs.writeSync(fd,buf.subarray(1));bytes+=buf.length-1;fs.writeSync(ts,at+'\t'+bytes+'\t'+dial+'\n');
    if(at-last>15000){log(id,'audio',bytes);last=at;}return;}
   let j;try{j=JSON.parse(buf.toString())}catch{return}const v=j.value;
   if(j.type==='config'){const old=c.audio_compression,center=c.center_freq;Object.assign(c,v);
    log('config',c.center_freq,c.samp_rate,c.audio_compression,c.allow_audio_recording,c.sdr_id,c.profile_id,JSON.stringify(c.receiver_gps));
    if(fd!==undefined&&(old!==c.audio_compression||center!==c.center_freq||c.allow_audio_recording!==true))stop('config-changed');}
   if(j.type==='profiles')profiles=v;
   if(j.type==='clients'){n=+v;log('clients',n)}
   if(['error','backoff','log_message'].includes(j.type)){log(j.type,String(v).slice(0,160));if(j.type==='backoff')stop('backoff');}
 });
 s.on('error',e=>log(id,e.message));
 s.on('close',code=>{clearInterval(timer);if(fd!==undefined){fs.closeSync(fd);fs.closeSync(ts)}log(id,'closed',code,bytes); if(!done&&!waiting&&Date.now()<end-20000&&trial<10)setTimeout(connect,15000);});
}
connect();
