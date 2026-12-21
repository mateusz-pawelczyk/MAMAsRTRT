"""Independent vacuum check. Double precision RK4 with complex-step gradient of scalar Hamiltonian."""
from pathlib import Path
import math, json, shutil, subprocess, tempfile, struct
from math import sin,cos,sqrt
def dot(x,y): return sum(i*j for i,j in zip(x,y))
def field(x,a):
    X,Y,Z=x; b=dot(x,x)-a*a
    r=((b+(b*b+4*a*a*Z*Z)**.5)/2)**.5
    R=r*r+a*a
    return r,2*r/(r*r+a*a*(Z/r)**2),((a*Y-r*X)/R,(-a*X-r*Y)/R,-Z/r)
def h(x,p,a):
    r,q,l=field(x,a)
    return .5*(dot(p,p)-1-q*(dot(p,l)-1)**2)
def invariant(x,p,a):
    X,Y,Z=x
    r,q,l=field(x,a)
    u=Z/r
    L=X*p[1]-Y*p[0]
    pt=(X*p[0]+Y*p[1])*u/sqrt(1-u*u)-p[2]*r*sqrt(1-u*u)
    C=pt**2+u*u*(L**2/(1-u*u)-a*a)
    return [h(x,p,a)/(1+dot(p,p)),L,C]
def rhs(y,a):
    x,p=y[:3],y[3:6]
    r,q,l=field(x,a)
    f=q*(dot(p,l)-1)
    v=[b-f*c for b,c in zip(p,l)]
    for i in range(3):
        z=x.copy()
        z[i]+=1j*1e-20
        v.append(-h(z,p,a).imag*1e20)
    return v+[1-f]
def add(x,k,w): return [i+w*j for i,j in zip(x,k)]
def rk(x,a,w):
    i=rhs(x,a); j=rhs(add(x,i,w/2),a); k=rhs(add(x,j,w/2),a); l=rhs(add(x,k,w),a)
    return add(x,[a+2*b+2*c+d for a,b,c,d in zip(i,j,k,l)],w/6)
def ref(c,e):
    x=c['x0']; d=c['d0']; a=c['a']
    d=[i/sqrt(dot(d,d)) for i in d]
    r,q,l=field(x,a)
    s=sqrt(1-q)
    p=add([v/s for v in d],l,((1-s)*dot(l,d)-q)/(1-q))
    y=y0=x+p+[0]
    inv=invariant(x,p,a)
    rh=1+sqrt(1-a*a)
    steps=[]
    def boundary(y):
        return min(field(y[:3],a)[0]-rh,32-sqrt(dot(y[:3],y[:3])))
    for _ in range(8000):
        w=.008*field(y[:3],a)[0]
        u=rk(y,a,w)
        if boundary(u)<=0:
            lo=0; hi=w
            for _ in range(40):
                mid=(lo+hi)/2
                if boundary(rk(y,a,mid))>0:lo=mid
                else: hi=mid
            steps.append(mid)
            y=rk(y,a,mid)
            break
        steps.append(w); y=u
    else: raise ValueError()
    kind='bh' if field(y[:3],a)[0]<3 else 'sky'
    def err(x,y): return max(abs(i-j) for i,j in zip(x,y))
    def rel(i,j):return abs(i-j)/(1+abs(j))
    z=y
    for w in reversed(steps):z=rk(z,a,-w)
    return [int(kind!=e['id']),err(e['x'],y[:3]),err(e['pin'],y[3:6]),abs(e['dt']-y[-1]),err(z,y0)]+[rel(i,j) for i,j in zip(invariant(e['x'],e['pin'],a),inv)]
def f(v):return struct.unpack('f',struct.pack('f',v))[0]
repo=Path(__file__).resolve().parents[2]
(repo.parent/'k2runs').mkdir(exist_ok=True)
work=Path(tempfile.mkdtemp(dir=repo.parent/'k2runs', prefix='independent_'))
(work/'Kerr2').mkdir()
for p in (repo/'Kerr2').glob('*.hlsl*'): shutil.copy(p,work/'Kerr2')
path=work/'Kerr-Phase2/Kerr-Phase2/Referenz/faelle.json'
path.parent.mkdir(parents=True)
cases=[]
for a in (0,.94,.99):
    for phi,z in ((.37,2),(-2.01,-3),(1.2,8)):
        for t in (-.81,-.43,-.29,-.13,.11,.32,.49,.79,2.1):
            x=[12*cos(phi),12*sin(phi),z]
            d=[-cos(phi+t),-sin(phi+t),-.08*z+.09]
            cases.append(dict(name=str(len(cases)),M=1,a=f(a),x0=list(map(f,x)),d0=list(map(f,d)),objects=[],sky=32,max_events=1))
path.write_text(json.dumps(cases))
print(work,flush=True)
subprocess.run([repo/'bin/x64/Release/K2Probe.exe','output'],cwd=work,check=True,creationflags=subprocess.CREATE_NO_WINDOW)
res=[ref(c,r['events'][0]) for c,r in zip(cases,json.loads((work/'output/paths.json').read_text()))]
print(len(res),'rays',sum(r[0] for r in res),'class errors')
for name,col in zip(['x','p','D','reverse RK4','H','Lz','Carter'],list(zip(*res))[1:]):
    print(name,max(col),'at',col.index(max(col)))
(work/'errors.json').write_text(json.dumps(res))
assert len(res)==len(cases)==81
for row in res:
    assert all(v<=budget for v,budget in zip(row,[0,.003,.0005,.005,1e-5,1e-5,1e-5,1e-5])),row
print('PASS')
