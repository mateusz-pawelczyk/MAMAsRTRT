from pathlib import Path
import math, json, shutil, subprocess, tempfile
repo=Path(__file__).resolve().parents[2]
(repo.parent/'k2runs').mkdir(exist_ok=True)
work=Path(tempfile.mkdtemp(dir=repo.parent/'k2runs', prefix='independent_'))
(work/'Kerr2').mkdir()
for p in (repo/'Kerr2').glob('*.hlsl*'): shutil.copy(p,work/'Kerr2')
path=work/'Kerr-Phase2/Kerr-Phase2/Referenz/faelle.json'
path.parent.mkdir(parents=True)
cases=[]
def case(x,d,objs,**kw):
    cases.append(dict(name=str(len(cases)),M=0,a=0,x0=x,d0=d,objects=objs,sky=64,max_events=6,**kw))
plane=dict(id='plane',kind='mirror',extent=10,plane_z=0)
for z in (-8,8):
    for y in (0,0.000001,0.1): case([0,y,z],[0,0,-z],[plane])
for x in [9.9999,10,10.00001,10.00005]: case([x,0,8],[0,0,-1],[plane])
for offset in (0,1e-5,0.001,0.01):
    case([-8,0,0],[1,0,0],[dict(id=str(j),kind='glass',ior=1.5,C=[j,0,0],radius=1) for j in (0,2+offset)])
for i in range(-10,11):
    case([0,2/3+i*1e-7,0],[1,0,0],[dict(id='obj',kind='glass',ior=1.5,C=[0,0,0],radius=1)],inside='obj')
path.write_text(json.dumps(cases))
print(work)
subprocess.run([repo/'bin/x64/Release/K2Probe.exe','output'],cwd=work,check=True,creationflags=subprocess.CREATE_NO_WINDOW)
for c,r in zip(cases,json.loads((work/'output/paths.json').read_text())):
    print(r['name'],c['x0'],[(e['id'],e['action'],e['dt'],e['n']) for e in r['events']])
for i,r in enumerate(json.loads((work/'output/paths.json').read_text())):
    es=r['events']
    actions=''.join(e['action'] for e in es)
    if i<10:
        x,y,_=cases[i]['x0']
        assert actions==('MH' if x<=10 else 'H'),r
        if x<=10: assert abs(es[0]['dt']-8)<1e-5,r
        assert es[-1]['id']=='sky' and abs(es[-1]['dt']-(8+math.sqrt(64**2-x*x-y*y)))<1e-4,r
    elif i<14:
        assert actions==('TTTH' if i==10 else 'TTTTH'),r
        assert abs(es[-1]['dt']-74)<1e-4,r
    else:
        # float32(2/3) is slightly above the exact critical impact parameter.
        assert actions==('TH' if i<24 else 'IIIIII'),r
    assert all(e['dt']<b['dt'] for e,b in zip(es,es[1:])),r
assert i==34
print('35 passed')
