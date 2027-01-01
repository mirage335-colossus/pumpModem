'use strict';
const fs=require('node:fs'); const WS=require('/usr/share/nodejs/ws');
const url='wss://sdr.n7rix.com/ws/';
const profileName='NESDR SMArt RTL-SDR v5 70cm';
const desiredHz=435622000, end=Date.parse('2027-01-01T01:44:00Z');
const tag='SV-RS44-20270101';
let attempts=0, stopping=false, active;
const log=(...x)=>{const row=[Date.now(),...x].join(' ')+'\n';fs.appendFileSync(tag+'.log',row);console.log(row.trim())};
function connect(){ if(stopping||Date.now()>end-4000||++attempts>3)return; const sock=new WS(url,{handshakeTimeout:8000,maxPayload:2e6});active=sock;
 let cfg={},profiles=[],clients=-1,oldProfile=null,chosenProfile=null,started=false,restoring=false,audioFd,packetsFd,total=0,dial=desiredHz,lastAudio=Date.now(),lastLog=0;
 const send=x=>{if(sock.readyState===WS.OPEN)sock.send(JSON.stringify(x));};
 function restoreAndClose(reason){if(restoring)return;restoring=true;log(reason,'bytes',total,'clients',clients);if(audioFd!==undefined){fs.closeSync(audioFd);fs.closeSync(packetsFd);audioFd=undefined;}if(oldProfile&&clients===1&&chosenProfile&&cfg.sdr_id+'|'+cfg.profile_id===chosenProfile){log('restore-profile',oldProfile.name);send({type:'selectprofile',params:{profile:oldProfile.id,key:''}});setTimeout(()=>sock.close(1000),1500);setTimeout(()=>sock.terminate(),4000).unref();}else sock.close(1000);}
 const timer=setInterval(()=>{
  if(restoring)return;
  if(Date.now()>=end){if(started){fs.fsyncSync(audioFd);fs.fsyncSync(packetsFd);}return restoreAndClose('capture-end');}
  if(Date.now()-lastAudio>35000&&started)return restoreAndClose('audio-timeout');
  if(sock.readyState!==WS.OPEN||!cfg.center_freq||!cfg.samp_rate)return;
  if(cfg.allow_audio_recording===false)return restoreAndClose('recording-disabled');
  if(cfg.allow_audio_recording!==true||!['none','adpcm'].includes(cfg.audio_compression))return;
  const f=desiredHz;
  if(f<cfg.center_freq-cfg.samp_rate/2+10000||f+23000>cfg.center_freq+cfg.samp_rate/2-10000){
   if(started)return restoreAndClose('current-profile-left-coverage');
   if(clients!==1||!profiles.length)return;
   const profile=profiles.find(p=>p.name===profileName);
   if(!profile)return restoreAndClose('70cm-profile-unavailable');
   oldProfile=profiles.find(p=>p.id===cfg.sdr_id+'|'+cfg.profile_id);
   if(!oldProfile)return restoreAndClose('cannot-identify-current-profile');
   chosenProfile=profile.id;log('select-profile',profile.name,profile.id,'restore',oldProfile.name);
   send({type:'selectprofile',params:{profile:profile.id,key:''}});return;
  }
  if(started)return;
  dial=f;
  const ext=cfg.audio_compression==='none'?'.s16':'.adpcm';audioFd=fs.openSync(tag+ext,'wx');packetsFd=fs.openSync(tag+'.packets.tsv','wx');
  fs.writeSync(packetsFd,'arrival_unix_ms\tbyte_cursor\tcommanded_dial_hz\n');
  send({type:'dspcontrol',params:{mod:'usb',low_cut:90,high_cut:23000,squelch_level:-150,offset_freq:dial-cfg.center_freq}});
  send({type:'dspcontrol',action:'start'});started=true;lastAudio=Date.now();log('record-start',cfg.sdr_id,cfg.profile_id,cfg.center_freq,cfg.samp_rate,cfg.audio_compression,cfg.allow_audio_recording,'dial',dial,'usb-passband',90,23000);
 },200);
 sock.on('open',()=>{log('open',url);sock.send('SERVER DE CLIENT client=openwebrx.js type=receiver');send({type:'connectionproperties',params:{output_rate:48000,hd_output_rate:48000}})});
 sock.on('message',(m,b)=>{if(b){if(m[0]!==2||audioFd===undefined||cfg.allow_audio_recording!==true)return;lastAudio=Date.now();fs.writeSync(audioFd,m.subarray(1));total+=m.length-1;fs.writeSync(packetsFd,[lastAudio,total,dial].join('\t')+'\n');if(lastAudio-lastLog>10000){log('audio',total,dial);lastLog=lastAudio;}return;}
  let j;try{j=JSON.parse(m.toString())}catch{return;}if(j.type==='config'){Object.assign(cfg,j.value);log('config',JSON.stringify(j.value));if(started&&cfg.audio_compression!=='adpcm'&&cfg.audio_compression!=='none')restoreAndClose('codec-changed');}
  else if(j.type==='profiles'){profiles=j.value;log('profiles',JSON.stringify(profiles.map(p=>({id:p.id,name:p.name}))));}
  else if(j.type==='clients'){clients=Number(j.value);log('clients',clients);if(chosenProfile&&clients===1&&Date.now()>=end)restoreAndClose('idle-restore');}
  else if(j.type==='backoff')restoreAndClose('server-backoff');else if(j.type==='error')log('error',String(j.value).slice(0,200));
 });
 sock.on('error',e=>log('socket-error',e.message));sock.on('close',(c)=>{clearInterval(timer);log('closed',c,'bytes',total);if(audioFd!==undefined){fs.closeSync(audioFd);fs.closeSync(packetsFd);}if(!stopping&&Date.now()<end-10000&&attempts<3)setTimeout(connect,4000);});
}
process.on('SIGINT',()=>{stopping=true;if(active)active.close(1000)});process.on('SIGTERM',()=>{stopping=true;if(active)active.close(1000)});
log('planned',new Date().toISOString(),'capture_end',new Date(end).toISOString(),'nominal',desiredHz,'site','Springville UT','receiver',url);
connect();
