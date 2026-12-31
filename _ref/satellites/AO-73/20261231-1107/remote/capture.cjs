'use strict';
const fs=require('fs'),WS=require('ws');
const [site,mode,begin,end,tag]=process.argv.slice(2);
const addresses={FW:'wss://sdr2.hamencounters.com/ws/',NM:'ws://www.kd5oh.net:8073/ws/',WV:'wss://laurelnhardy.ddns.net:8073/ws/',Ntx:'wss://openweb.kwolf.us/ws/',NY:'ws://w2ndg.mynetgear.com:8073/ws/'};
if(!addresses[site]||!['A','B'].includes(mode)||!(+end>+begin&&end-begin<=2200&&end<=+begin+2200)||!/^[a-zA-Z0-9_-]+$/.test(tag))throw new Error('bad request');
const rf=new Map(fs.readFileSync(site.toLowerCase()+'39444.tsv.pred','utf8').trim().split('\n').map(line=>{let [t,a,b]=line.split('\t').map(Number);return [t,a]}));
const first=+begin*1000,last=+end*1000;
let attempts=0;const print=(...a)=>console.log(Date.now(),site,mode,...a);
function connect(){
 if(Date.now()>=last-5000||attempts>=5)return;
 const name=tag+'-'+String(++attempts).padStart(2,'0');
 let s=new WS(addresses[site],{handshakeTimeout:10000,maxPayload:2e6});
 let config={},profiles=[],clients=-1,requested=false,started=false,bytes=0,dial=0,attemptTime=Date.now(),lastAudio=0,latestLog=0,fd=null,ts=null,stop=false;
 const log=(...a)=>{let t=Date.now();fs.appendFileSync(name+'.log',[t,...a].join(' ')+'\n');print(name,...a)};
 const send=j=>{if(s.readyState===1)s.send(JSON.stringify(j))};
 const done=(msg,permanent=false)=>{log(msg);stop=permanent;s.terminate()};
 function work(){
  const now=Date.now();
  if(now>=last)return done('end',true);
  if(now-(lastAudio||attemptTime)>35000)return done('no-audio',!started);
  if(s.readyState!==1||!config.center_freq)return;
  if(config.allow_audio_recording===false)return done('recording-disabled',true);
  if(!config.allow_audio_recording||!['adpcm','none'].includes(config.audio_compression))return;
  const f=Math.round(rf.get(Math.round(now/1000+.42)));
  if(!Number.isFinite(f))return done('no-ephemeris',true);
  if(!(Math.abs(f-config.center_freq)<config.samp_rate/2-10000)){
   if(started)return done('band-changed-do-not-interfere',true);
   if(!profiles.length||clients===-1||requested)return;
   if(clients!==1)return done('other-listeners-no-switch',true);
   const profile=profiles.find(v=>/144|145|\b2m\b/i.test(v.name));log('VHF-options',JSON.stringify(profiles.map(v=>v.name)));
   if(!profile)return done('no-profile',true);
   log('select',JSON.stringify(profile));requested=true;send({type:'selectprofile',params:{profile:profile.id,key:''}});return;
  }
  if(!started||Math.abs(f-dial)>=20){
   dial=f;
   send({type:'dspcontrol',params:started?{offset_freq:f-config.center_freq}:{mod:'usb',low_cut:90,high_cut:23000,squelch_level:-150,offset_freq:f-config.center_freq}});
   if(!started){
    fd=fs.openSync(name+(config.audio_compression==='none'?'.s16':'.adpcm'),'wx');
    ts=fs.openSync(name+'.tsv','wx');
    send({type:'dspcontrol',action:'start'});started=true;
   }
   fs.appendFileSync(name+'.log',now+' dial '+dial+' '+bytes+'\n');
  }
 }
 s.on('open',()=>{s.send('SERVER DE CLIENT client=openwebrx.js type=receiver');send({type:'connectionproperties',params:{output_rate:48000,hd_output_rate:48000}})});
 s.on('error',e=>log('error',e.message));
 s.on('message',(packet,bin)=>{
  if(bin){if(packet[0]!==2||!started||!config.allow_audio_recording)return;
   const now=Date.now();lastAudio=now;
   fs.writeSync(fd,packet.subarray(1));bytes+=packet.length-1;
   fs.writeSync(ts,now+'\t'+bytes+'\t'+dial+'\n');
   if(now-latestLog>=10000){log('audio',bytes,dial);latestLog=now;}return;}
  let j;try{j=JSON.parse(packet.toString())}catch{return}const v=j.value;
  if(j.type==='config'){const codec=config.audio_compression;Object.assign(config,v);log('config',config.center_freq,config.samp_rate,config.audio_compression,config.allow_audio_recording,config.sdr_id,config.profile_id);if(started&&config.audio_compression!==codec)return done('codec-change',true);}
  if(j.type==='profiles')profiles=v;
  if(j.type==='clients'){clients=+v;log('users',clients)}
  if(['error','backoff','log_message'].includes(j.type)){log(j.type,String(v).slice(0,180));if(j.type==='backoff')return done('backoff',true);}
 });
 const timer=setInterval(work,250);
 s.on('close',(code)=>{clearInterval(timer);if(fd!==null){fs.closeSync(fd);fs.closeSync(ts)}
 log('closed',code,bytes);
 if(!stop&&Date.now()<last-12000&&attempts<5)setTimeout(connect,6000);
 });
}
print('planned',new Date(first).toISOString(),new Date(last).toISOString());
setTimeout(connect,Math.max(0,first-Date.now()));
