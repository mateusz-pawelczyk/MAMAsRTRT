"""Standard library. Compare real shader readbacks, never a PNG.
Usage: python check_gpu.py CAPTURE_DIR      or      python check_gpu.py --selftest
"""
import argparse, copy, json, math, sys
from pathlib import Path
W,H=960,540
ROOT=Path(__file__).resolve().parent
LIMITS={'x':.003,'pin':.0005,'pout':.0005,'dt':.005,'n':1.e-6,'R':.0001,'g':.0001}
SENSITIVE={'ring-higher','ring-high-gap'}
def vec(v,k):
    vals=v if k in ('x','pin','pout') else [v]
    if not isinstance(vals,list) or len(vals)!=(3 if k in ('x','pin','pout') else 1):
        raise ValueError(f'wrong shape in {k}')
    if any(type(x) not in (int,float) or not math.isfinite(x) for x in vals):
        raise ValueError(f'bad number in {k}')
    return vals

def paths(got,expected,quiet=False):
    if not isinstance(got,list) or len(got)!=len(expected): raise ValueError('wrong case count')
    items={c['name']:c['events'] for c in got}
    if set(items)!={q['name'] for q in expected}: raise ValueError('wrong or duplicate case name')
    bad=[]
    maxima={}
    count=0
    for case in expected:
        name=case['name']
        group='critical' if name in SENSITIVE else 'base'
        actual=items[name]
        ref=case['events']
        if not isinstance(actual,list) or len(actual)!=len(ref):
            bad.append(f'{name}: wrong event count'); continue
        limits=LIMITS.copy()
        if group=='critical':
            limits.update(x=.04,pin=.004,pout=.004,dt=.04,g=.0005)
        for i,(a,b) in enumerate(zip(actual,ref)):
            count+=1
            where=f'{name}[{i}]'
            if (a['id'],a['action'])!=(b['id'],b['action']):
                bad.append(f"{where}: got {a['id']}/{a['action']}, expected {b['id']}/{b['action']}")
                continue
            for k,lim in limits.items():
                if b[k] is None:
                    if a[k] is not None: bad.append(where+f' {k} must be null')
                    continue
                v=vec(a[k],k)
                d=max(abs(x-y) for x,y in zip(v,vec(b[k],k)))
                if k=='R' and not 0<=v[0]<=1: bad.append(where+' Fresnel outside [0,1]')
                key=(group,k)
                if key not in maxima or d>maxima[key][0]: maxima[key]=(d,where,lim)
                if d>lim: bad.append(f'{where} {k} {d:.7g} > {lim:.6g}')
    if not quiet:
        print(f'{len(items)} cases, {count} events checked')
        for (group,k),(d,where,lim) in sorted(maxima.items()):
            print(f'  {group:8} {k:5} max {d:.8g} at {where} (limit {lim:g})')
        if bad: print(f'{len(bad)} errors. First entries:',*bad[:12],sep='\n')
    return not bad

def expected_mask(flat):
    # Independent quadrature in Referenz/ringe.py. No pixel center lies in
    # a higher-order ring (first and next orders checked also in selftest).
    f=270*math.sqrt(3.)
    small=f/math.sqrt(899.)
    data=bytearray()
    for y in range(H):
        for x in range(W):
            r=math.hypot(x+.5-W/2,y+.5-H/2)
            if flat: value=2 if r<=small else 0
            elif r<118.93424795535059: value=1
            elif (158.75619739987687<=r<=171.91220699878147 or
                  118.99718273011217<=r<=119.01371458448130): value=2
            else: value=0
            data.append(value)
    return data

def mask(data,expected,label,quiet=False):
    if len(data)!=W*H: raise ValueError(label+' wrong file size')
    bad=0
    example=[]
    for i,(v,w) in enumerate(zip(data,expected)):
        if v!=w:
            bad+=1
            if len(example)<6: example.append((i%W,i//W,v,w))
    if not quiet:
        print(f'{label}  sky={data.count(0)} shadow={data.count(1)} ball={data.count(2)} errors={bad}/{len(data)}')
        if bad: print('  (x,y,actual,expected)',example)
    return bad==0

def selftest(ref):
    def require(ok):
        if not ok: raise RuntimeError('internal check failed')
    require(paths(ref,ref,True))
    require(len(ref)==40 and sum(len(q['events']) for q in ref)==64)
    for k,v in [('dt',-1),('id','wrong'),('action','R'),('pin',[1.,1.,1.]),('R',.8),('g',0)]:
        other=copy.deepcopy(ref)
        other[0]['events'][0][k]=v
        require(not paths(other,ref,True))
    bad=copy.deepcopy(ref)
    bad[0]['events'][0]['x'][0]=float('nan')
    try: paths(bad,ref,True)
    except ValueError: pass
    else: raise RuntimeError('accepted nan')
    for flat,shadow,ball in [(True,0,772),(False,44464,13656)]:
        a=expected_mask(flat)
        require(a.count(1)==shadow and a.count(2)==ball)
        b=a[:]
        b[12345]=255
        require(mask(a,a,'ok',True) and not mask(b,a,'bad',True))
    print('Checker self-test passed (synthetic inputs only, no GPU test).')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path,nargs='?')
    parser.add_argument('--selftest',action='store_true')
    a=parser.parse_args()
    ref=json.loads((ROOT/'Referenz'/'soll.json').read_text(encoding='utf-8'))
    if a.selftest:
        if a.capture: parser.error('selftest takes no capture')
        selftest(ref)
        return 0
    if not a.capture: parser.error('provide capture directory')
    data=json.loads((a.capture/'paths.json').read_text(encoding='utf-8-sig'))
    ok=paths(data,ref)
    for name in ['flat','ring']:
        ok=mask((a.capture/(name+'.u8')).read_bytes(),expected_mask(name=='flat'),name) and ok
    print('PASS' if ok else 'FAIL')
    return 0 if ok else 1
if __name__=='__main__':
    try: sys.exit(main())
    except (OSError,ValueError,TypeError,KeyError,OverflowError) as e:
        print('INPUT ERROR',e,file=sys.stderr)
        sys.exit(2)
