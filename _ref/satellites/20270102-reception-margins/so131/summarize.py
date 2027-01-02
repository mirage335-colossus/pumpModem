"""Verify the archived native receipts and paired evidence, then print a compact table."""
import csv,sys
from pathlib import Path

root=Path(__file__).resolve().parent
def fields(s):
    return dict(x.split('=',1) for x in s.split() if '=' in x)
def require(condition,what):
    if not condition:
        raise ValueError(what)

table=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
table.writerow(('trial','input_sigma','peak','loss_dB_62.5','SNR_dB_62.5','last32_dB_62.5',
                'loss_dB_187.5','SNR_dB_187.5','DATA','closed','data_score','data_cutoff',
                'jumps','tracks','scout_supported_updates','maximum','maximum_cutoff','rc'))
for label in sys.argv[1:]:
    result=root/'results'/label
    log=result.with_suffix('.log').read_text().splitlines()
    noise=fields(result.with_suffix('.noise').read_text())
    rows=list(map(fields,result.with_suffix('.paired').read_text().splitlines()))
    checked=rows[0]
    require(checked['source']==checked['noise']=='exact' and checked['metadata']=='identical' and
        checked['gain']==noise['gain']=='0.03125' and int(noise['outside_unit_range'])==0 and
        float(checked['peak'])<=1 and checked['frames']==noise['samples']=='8879999',label+' input')
    require(len(rows)==13 and all(r['windows']==('384' if r['last32']=='0' else '96')
                                      for r in rows[1:]),label+' count')
    bands={(r['width'],r['last32']):r for r in rows[1:] if r['delta_hz']=='0'}
    s=bands['62.5','0']
    l=bands['62.5','1']
    w=bands['187.5','0']
    require(float(s['clean'])==14.2845244651 and float(l['clean'])==3.81198826814,label+' baseline')
    [cal]=[fields(x) for x in log if x.startswith('manifest_calendars=')]
    require(cal['manifest_calendars']==cal['calendars']=='2' and cal['looks']=='10,2'
            and cal['blind']=='2,5' and cal['durations_s']=='20.48,6.144' and
            cal['jump_recovery']=='1' and cal['operational_index']=='0',label+' calendars')
    require(log[1].split()[0]=='e9a233cc3070662400b2bc65fa4cc4a63e9985f151d2960ecc7020d9d8d85cf4'
        and log[2].split()[0]=='1e28c055b0f1cdd5abc319a5013550a2381a279523a7db72ab99172fb2bdd15d',label+' metadata')
    m=[fields(x) for x in log if x.startswith('receipt=')]
    [a]=[fields(x) for x in log if x.startswith('SUMMARY ')]
    [rc]=[fields(x)['exit'] for x in log if x.startswith('exit=')]
    require(a['received']=='1479940' and a['workers']=='2' and a['route']=='CPU'
            and all(a[k]=='0' for k in ('shift','date_shift','noise_rms','gaps','interrupted',
                                 'gui_partial','gui_pending','pass_end','no_room')),label+' input stream')
    if a['DATA']=='1':
        require([r['receipt'] for r in m]==list('011113') and
               [int(r['ordinal']) for r in m]==list(range(878351049,878351100,10)) and
               m[0]['payload']=='1004' and float(m[0]['score'])>=float(m[0]['cutoff'])
               and all(all(r[k]=='0' for k in ('missing_prefix','missing_suffix','pass_end','no_room','calendar')) for r in m)
               and all(m[i]['word_end_sample']==m[i+1]['first_sample'] for i in range(5))
               and m[-1]['gui_completion']==a['complete']==a['gui_complete']=='1' and rc=='0',label+' closure')
        d=m[0]
    else:
        require(a['DATA']==a['complete']==a['gui_complete']=='0' and not m and rc=='1' and
                any('did not recover exactly one DATA word' in x for x in log),label+' miss')
        d={}
    updates=sum(x.startswith('scout ') and fields(x)['supported']=='1' for x in log)
    table.writerow([label,checked['requested_rms'],checked['peak'],s['loss'],s['stress'],l['stress'],
                    w['loss'],w['stress'],a['DATA'],a['complete'],*(d.get(k,'-') for k in
                    ('score','cutoff','so131_jumps','so131_tracks')),updates,a['maximum'],a['cutoff'],rc])
