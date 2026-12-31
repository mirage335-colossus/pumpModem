'use strict';
const fs = require('node:fs');
const WS = require('ws');

const endpoints = {
    FW: 'wss://sdr2.hamencounters.com/ws/',
    NM: 'ws://www.kd5oh.net:8073/ws/',
    NTX: 'wss://openweb.kwolf.us/ws/',
    NY: 'ws://w2ndg.mynetgear.com:8073/ws/',
    WV: 'wss://laurelnhardy.ddns.net:8073/ws/',
    UT: 'https://www.w5sat.com/ws/',
};
const [site, tag, dialHzArg, highArg, outputArg, endArg, allowProfileArg] = process.argv.slice(2);
const isSonate=tag.includes('-SN');
const fm=tag.includes('-SNfm');
const id=isSonate ? 59112 : 39444;
const nominalDialHz = Number(dialHzArg);
const filterHighHz = Number(highArg);
const outputRate = Number(outputArg);
const end = Date.parse(endArg);
const allowProfile = allowProfileArg === 'idle-only';
if (!endpoints[site] || !/^[A-Za-z0-9_-]+$/.test(tag) ||
    !Number.isInteger(nominalDialHz) || nominalDialHz < 145810000 || nominalDialHz > 145980000 ||
    ![12000,48000].includes(outputRate) || filterHighHz < 300 || (!fm && filterHighHz >= outputRate / 2) || (fm && filterHighHz > 6250) ||
    !(end > Date.now() && end - Date.now() < 28 * 60 * 1000)) throw Error('invalid arguments');
const geometry = new Map(fs.readFileSync(site + id + '.orbit.tsv', 'utf8').trim().split('\n')
    .slice(1).map(line => {
        const [utc, , el, , rangeRate] = line.split('\t').map(Number);
        return [utc, {el, rangeRate}];
    }));

let trial = 0;
let stopping = false;
let active;
const logRun = (...values) => console.log(Date.now(), site, tag, ...values);
const stop = () => {
    stopping = true;
    if (active) active.close(1000);
};
process.on('SIGTERM', stop);
process.on('SIGINT', stop);
logRun('endpoint', endpoints[site], 'nominal_dial_hz', nominalDialHz, fm?'NFM_Hz':'USB_Hz',
    fm?-filterHighHz:90, filterHighHz, 'requested_audio_rate', outputRate, 'capture_end_utc', new Date(end).toISOString());

function connect() {
    if (stopping || Date.now() >= end - 4000 || ++trial > 4) return;
    const prefix = tag + '-' + trial;
    const socket = new WS(endpoints[site], {handshakeTimeout: 7500, maxPayload: 2e6});
    active = socket;
    const config = {};
    let profiles = [];
    let clients = undefined;
    let profileSelected = false;
    let previousProfile, selectedId;
    let ending = false;
    let lastAudio = Date.now();
    let lastLog = 0;
    let dial;
    let audio;
    let packets, waterfall, frames;
    let totalFFT = 0;
    let meter;
    let total = 0;
    const send = message => {
        if (socket.readyState === WS.OPEN) socket.send(JSON.stringify(message));
    };
    const terminate = (reason, final = false) => {
        if (ending) return;
        ending = true;
        logRun(reason);
        if (final) stopping = true;
        if (previousProfile && clients === 1 && (site === 'NY' || config.allow_center_freq_changes === true) &&
            socket.readyState === WS.OPEN && config.sdr_id + '|' + config.profile_id === selectedId) {
            logRun('restore-if-alone', previousProfile.name);
            send({type:'selectprofile',params:{profile:previousProfile.id,key:''}});
            setTimeout(() => socket.close(1000), 1200);
            setTimeout(() => socket.terminate(), 3000).unref();
        } else socket.terminate();
    };
    const timer = setInterval(() => {
        if (ending) return;
        const now = Date.now();
        if (now >= end) return terminate('capture-end', true);
        if (now - lastAudio > 35000) return terminate('audio-timeout');
        if (socket.readyState !== WS.OPEN || !config.center_freq || !config.samp_rate) return;
        if (config.allow_audio_recording === false) return terminate('recording-disabled', true);
        if (config.allow_audio_recording !== true || !['none', 'adpcm'].includes(config.audio_compression)) return;
        const eph = geometry.get(Math.round(now / 1000 + 0.42));
        if (!eph) return terminate('ephemeris-unavailable', true);
        const desired = Math.round(nominalDialHz * (1 - eph.rangeRate / 299792.458));
        if (desired < config.center_freq - config.samp_rate / 2 + 10000 ||
            desired + filterHighHz > config.center_freq + config.samp_rate / 2 - 10000) {
            if (!allowProfile || audio !== undefined) return terminate('receiver-not-in-band', true);
            if (clients === undefined || profiles.length === 0 || profileSelected) return;
            if (site==='NY' && clients===2 && config.sdr_id==='rtlsdr' && config.center_freq===137000000) {
                const alternative=profiles.find(p=>p.id==='6dbad004-bae6-4cbc-9bee-dfc33da724e8|e9ea41b4-0c52-4adf-803e-0180a1374f57' && /2 Meter 144 - 146/i.test(p.name));
                if (!alternative) return terminate('second-tuner-unavailable',true);
                profileSelected=true;
                logRun('select-independent-tuner',alternative.name);
                send({type:'selectprofile',params:{profile:alternative.id,key:''}});
                return;
            }
            if (site==='WV' && tag==='WV2-SNif' && clients===2 && config.sdr_id==='rtlsdr-a') {
                const active = profiles.find(p=>p.id==='5ddf58ff-0176-4e16-ad09-00014848acea|acecbf52-5b79-410a-bd79-1625ae5452df');
                const fm = fs.readFileSync('WV-SNfm.monitor','utf8').trim().split('\n');
                const latest = fm.filter(s=>s.includes(' WV-SNfm audio ')).at(-1)?.split(' ');
                if(!active||!latest||now-Number(latest[0])>12500||!Number.isFinite(Number(latest[5]))||
                    Math.abs(Number(latest[5])-145825000)>5000||fm.at(-1).includes('closed'))
                    return terminate('no-current-shared-receiver',true);
                logRun('join-same-2m-profile',active.name);
                profileSelected=true;
                send({type:'selectprofile',params:{profile:active.id,key:''}});
                return;
            }
            if (clients !== 1) return terminate('other-listeners-on-profile', true);
            const profile = profiles.find(candidate => site === 'NY'
                ? /2m ssb/i.test(candidate.name)
                : /(^rtl-sdr 2m$|144\.0 - 146\.0MHz)/i.test(candidate.name));
            if (!profile) return terminate('compatible-profile-unavailable', true);
            previousProfile = profiles.find(p => p.id === config.sdr_id + '|' + config.profile_id);
            if (!previousProfile || (site !== 'NY' && config.allow_center_freq_changes !== true) ||
                !({NTX:'rtlsdr|2m',NY:'rtlsdr|58697624-2408-4964-ad58-0da7677dd0ab',WV:'5ddf58ff-0176-4e16-ad09-00014848acea|acecbf52-5b79-410a-bd79-1625ae5452df'}[site]===profile.id)) return terminate('no-safe-profile', true);
            selectedId = profile.id;
            profileSelected = true;
            logRun('select-idle-profile', profile.name);
            send({type: 'selectprofile', params: {profile: profile.id, key: ''}});
            return;
        }
        if (dial !== undefined && Math.abs(dial - desired) < 12) return;
        dial = desired;
        if (audio === undefined) {
            audio = fs.openSync(prefix + (config.audio_compression === 'none' ? '.s16' : '.adpcm'), 'wx');
            packets = fs.openSync(prefix + '.packets.tsv', 'wx');
            waterfall = fs.openSync(prefix + '.fft', 'wx');
            frames = fs.openSync(prefix + '.frames.tsv', 'wx');
            fs.writeSync(frames, 'arrival_unix_ms\tbyte_cursor\tcenter_hz\tsample_rate\tfft_size\tcodec\n');
            meter = fs.openSync(prefix + '.smeter.tsv', 'wx');
            fs.writeSync(packets, 'arrival_unix_ms\tbyte_cursor\tcommanded_dial_hz\n');
            fs.writeSync(meter, 'arrival_unix_ms\tserver_smeter\tcommanded_dial_hz\n');
            send({type: 'dspcontrol', params: {mod: fm ? 'nfm' : 'usb', low_cut: fm ? -filterHighHz : 90, high_cut: filterHighHz,
                squelch_level: -150, offset_freq: dial - config.center_freq}});
            send({type: 'dspcontrol', action: 'start'});
        } else {
            send({type: 'dspcontrol', params: {offset_freq: dial - config.center_freq}});
        }
        logRun('dial', dial, 'bytes', total, 'el', eph.el.toFixed(1));
    }, 200);
    socket.on('open', () => {
        socket.send('SERVER DE CLIENT client=openwebrx.js type=receiver');
        send({type: 'connectionproperties', params: {output_rate: outputRate, hd_output_rate: 48000}});
    });
    socket.on('message', (message, binary) => {
        if (binary && ending) return;
        if (binary) {
            if (message[0] === 1 && ['FW-AO','WV-AO','FW-SNfm','NY-AO'].includes(tag) && waterfall !== undefined && config.allow_audio_recording === true &&
                message.length > 1 && message.length < 131073 && totalFFT < 125000000) {
                const stamp = Date.now();
                fs.writeSync(waterfall, message.subarray(1));
                totalFFT += message.length - 1;
                fs.writeSync(frames, [stamp,totalFFT,config.center_freq,config.samp_rate,config.fft_size,config.fft_compression].join('\t') + '\n');
                return;
            }
            if (message[0] !== 2 || audio === undefined || config.allow_audio_recording !== true) return;
            lastAudio = Date.now();
            fs.writeSync(audio, message.subarray(1));
            total += message.length - 1;
            fs.writeSync(packets, [lastAudio, total, dial].join('\t') + '\n');
            if (lastAudio - lastLog >= 10000) {
                logRun('audio', total, dial);
                lastLog = lastAudio;
            }
            return;
        }
        let record;
        try { record = JSON.parse(message.toString()); } catch { return; }
        const {type, value} = record;
        if (type === 'config') {
            const previousCodec = config.audio_compression;
            Object.assign(config, value);
            logRun('config', JSON.stringify(value));
            if (audio !== undefined && config.audio_compression !== previousCodec) terminate('codec-changed');
            if (audio !== undefined && value.center_freq !== undefined) dial=undefined;
        } else if (type === 'profiles') {
            profiles = value; logRun('vhf-profiles',JSON.stringify(profiles.filter(p=>/2m|144\.0|145\.0/i.test(p.name))));
        } else if (type === 'clients') {
            clients = Number(value);
            logRun('clients', clients);
        } else if (type === 'smeter' && meter !== undefined && config.allow_audio_recording === true) {
            fs.writeSync(meter, [Date.now(), value, dial].join('\t') + '\n');
        } else if (type === 'backoff') {
            terminate('server-backoff', true);
        } else if (type === 'error' || type === 'log_message') {
            logRun(type, String(value).slice(0, 200));
        }
    });
    socket.on('error', error => logRun('socket-error', error.message));
    socket.on('close', code => {
        clearInterval(timer);
        for (const stream of [audio, packets, meter, waterfall, frames]) if (stream !== undefined) fs.closeSync(stream);
        logRun('closed', code, 'bytes', total);
        if (!stopping && Date.now() < end - 10000 && trial < 4) setTimeout(connect, 4000);
    });
}
connect();
