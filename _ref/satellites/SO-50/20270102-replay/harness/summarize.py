"""Summarize scored SO-50 trials without inferring results from expectations."""
import csv
from pathlib import Path
import sys
h=Path(__file__).resolve().parent
results=Path(sys.argv[1]) if len(sys.argv)>1 else h.parent/'results'
def values(line):
    return dict(word.split('=',1) for word in line.split() if '=' in word)
order=['trial','fixture','expectation','ordinal','payload','utc_shift','exit','calendars','DATA','observed_address','observed_payload','data_calendar','score','cutoff_data','wrong_address','wrong_word','quiet_slots','quiet_order','complete','gui_complete','gui_partial','gui_pending','pass_end','no_room','interrupted','interrupted_data','intact','ab3pi','gaps','maximum','cutoff','workers','route','received','seconds','pcm_bytes','session_sha256','map_sha256','pcm_sha256']
writer=csv.DictWriter(sys.stdout,fieldnames=order,delimiter='\t',lineterminator='\n',extrasaction='ignore')
writer.writeheader()
with (h/'cases.tsv').open() as rows:
    for case in csv.DictReader(rows,delimiter='\t'):
        f=results/(case['label']+'.log')
        if not f.is_file(): continue
        lines=f.read_text().splitlines()
        if not lines or not lines[-1].startswith('exit='): continue
        info=values(lines[0])
        assert [info[k] for k in ('trial','fixture','expectation','ordinal','payload','utc_shift')]==list(case.values()), f
        info.update(values(lines[-1]))
        for index,key in enumerate(('session_sha256','map_sha256','pcm_sha256'),1):
            info[key]=lines[index].split()[0]
        data=[]
        for line in lines:
            if line.startswith(('pcm_bytes=','calendars=','SUMMARY ')): info.update(values(line))
            if line.startswith('receipt=0 '): data.append(values(line))
        if 'DATA' not in info: raise ValueError(f'{f} has no receiver summary, check setup before interpreting')
        assert int(info['DATA'])==len(data),f
        for old,new in [('ordinal','observed_address'),('payload','observed_payload'),('calendar','data_calendar'),('score','score'),('cutoff','cutoff_data')]:
            info[new]=','.join(d.get(old,'-') for d in data)
        writer.writerow(info)
