#!/usr/bin/env bash
# Check the second accepted dial, S16 path, frequency shifts and packet-map guards.
# All payloads here are silence. No signal or decode claim follows from this check.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
exec python3 - "$here" <<'PY'
from pathlib import Path
from tempfile import TemporaryDirectory
import csv,os,subprocess,sys
here=Path(sys.argv[1])
with TemporaryDirectory(prefix='.control-',dir=here) as d:
    work=Path(d)
    src=work/'silence.s16'
    src.write_bytes(bytes(4800*241))
    tsv=src.with_suffix('.tsv')
    def run(dial,variant,expected=None):
        tsv.write_text(''.join(f'{1798863785000+i*50}\t{4800*i}\t{dial(i)}\n' for i in range(1,242)))
        p=subprocess.run([here/'prepare.sh','Ntx',src,'1798863789','1798863793','1798863796',variant],
                         env=dict(os.environ,ISS_WORK=d),text=True,capture_output=True)
        dest=work/'trials'/('Ntx-'+variant)
        if expected:
            if p.returncode==0 or expected not in p.stderr or dest.exists():
                raise RuntimeError((p.returncode,p.stdout,p.stderr))
            print('Rejected as expected:',expected)
            return
        if p.returncode or 'receiver_dial_hz=437798000\n' not in p.stdout:
            raise RuntimeError((p.returncode,p.stdout,p.stderr))
        if variant!='raw':
            if p.stdout.count('tracked_tone_utc=')!=9:
                raise RuntimeError(p.stdout)
            errors=[abs(float(s.split()[0])) for s in p.stdout.split('response_error_db=')[1:]]
            print('Synthetic IF tones checked',len(errors),'max_abs_error_db',max(errors))
        subprocess.run([here/'check_plan',dest],check=True,capture_output=True)
        with (dest/'capture.tsv').open() as f:
            rows=list(csv.DictReader(f,delimiter='\t'))[:-1]
        if not (len(rows)>50 and all([float(r[k]) for k in
                ('if_low_hz','if_high_hz','if_prior_hz','if_half_span_hz')]==[-2500.,2500.,0.,500.] for r in rows)):
            raise RuntimeError('wrong ISS IF band')
        lo,hi=map(float, (rows[0]['applied_audio_center_hz'],rows[-1]['applied_audio_center_hz']))
        if variant=='raw' and not 12600.<lo<hi<12700.:
            raise RuntimeError('wrong 437.798 MHz raw center')
        if variant!='raw' and max(abs(lo-12000.),abs(hi-12000.))>.51:
            raise RuntimeError('tracked IF center did not follow public prediction')
        print('Pure silence, S16LE 437798000, variant',variant,'frames',sum(int(r['samples']) for r in rows),
              'first/last center',lo,hi)
    run(lambda i:437788000 if i==120 else 437798000,'raw','invalid packet map')
    run(lambda i:437790000,'raw','invalid packet map')
    for variant in ('raw','-2000','+2000'):
        run(lambda i:437798000,variant)
PY
