"""Small deterministic FP64 oracle, outgoing Cartesian KS, past covectors.
For the supplied fixtures only. No spatial index. Requires numpy, scipy.
Run without arguments to print JSON. --check compares with the frozen file.
"""
import json, sys
from pathlib import Path
import numpy as np
from scipy.integrate import DOP853
from scipy.optimize import brentq
D = Path(__file__).resolve().parent
norm = np.linalg.norm
def unit(x):
    return x/norm(x)

def field(x, M, a):
    if not M:
        return 0.,np.zeros(3),norm(x)
    X,Y,Z=x
    b=x@x-a*a
    r=np.sqrt(.5*(b+np.sqrt(b*b+4*a*a*Z*Z)))
    t=r*r+a*a
    l=np.array([(-r*X+a*Y)/t,(-r*Y-a*X)/t,-Z/r])
    return 2*M*r**3/(r**4+a*a*Z*Z),l,r

def K(x,p,M,a,n):
    Q,l,_=field(x,M,a)
    h=p@p-1-Q*(l@p-1)**2
    if n!=1:
        h+=(1-n*n)/(1-Q)
    return .5*h

def rhs(y,M,a,n):
    x,p=y[:3],y[3:6]
    Q,l,_=field(x,M,a)
    w=l@p-1
    v=p-Q*w*l
    # Complex-step spatial derivatives at fixed covector. Never use conjugate dot products.
    dp=-np.imag([K(x+ei,p,M,a,n) for ei in STEPS])/1e-18 if M else np.zeros(3)
    delay=1-Q*w
    if n!=1:
        delay+=(n*n-1)/(1-Q)
    return np.r_[v,dp,delay]
STEPS=1j*1e-18*np.eye(3)

def start(x,d,M,a,n):
    Q,l,_=field(x,M,a)
    A=1-Q
    assert A>0
    d=unit(np.array(d,float))
    return n/np.sqrt(A)*(d+(1/np.sqrt(A)-1)*(l@d)*l)-Q/A*l

def bounce(x,p,normal,M,a,n,nt,ask):
    Q,l,_=field(x,M,a)
    A=1-Q
    assert A>0
    N=normal/np.sqrt(normal@normal-Q*(normal@l)**2)
    q=N@(p-Q*(l@p-1)*l)
    if ask=='M': return p-2*q*N,n,1.,'M'
    rad=q*q+(nt*nt-n*n)/A
    if rad<0: return p-2*q*N,n,1.,'I'
    qq=np.copysign(np.sqrt(rad),q)
    c1,c2=abs(q)*np.sqrt(A)/n,abs(qq)*np.sqrt(A)/nt
    R=.5*(((n*c1-nt*c2)/(n*c1+nt*c2))**2+((nt*c1-n*c2)/(nt*c1+n*c2))**2)
    if ask=='R': return p-2*q*N,n,R,'R'
    assert ask=='T'
    return p+(qq-q)*N,nt,R,'T'

def first(y,c,n,M,a,last,fine):
    # Tiny scenes. Search every surface on every accepted step, no chord test.
    # Split at a local minimum to catch two crossings within one step.
    rh=1+np.sqrt(1-a*a) if M else 0
    objs=c['objects']+[dict(id='sky',C=[0,0,0],radius=c['sky'])]
    if M: objs.append(dict(id='bh',C=[0,0,0],radius=1.))
    surfaces=[]
    for o in objs:
        if 'plane_z' in o:
            surfaces.append((o,lambda x,o=o:x[2]-o['plane_z'],lambda x:np.array([0.,0.,1.])))
        else:
            C=np.array(o['C'],float)
            w=np.ones(3)/o['radius']**2
            if o['id']=='bh': w=1/np.array([rh*rh+a*a,rh*rh+a*a,rh*rh])
            surfaces.append((o,lambda x,w=w,C=C:(x-C)@(w*(x-C))-1,
                             lambda x,w=w,C=C:w*(x-C)))
    tol=4e-14 if fine else 5e-13
    s=DOP853(lambda _,y:rhs(y,M,a,n),0.,y,210.,rtol=tol,atol=tol*.03,
             max_step=.065 if fine else .24)
    def vel(y):
        x,p=y[:3],y[3:6]
        Q,l,_=field(x,M,a)
        return p-Q*(l@p-1)*l
    while s.status=='running':
        s.step()
        if s.status=='failed': raise RuntimeError(c['name'])
        arc=s.dense_output()
        candidates=[]
        ts=np.linspace(s.t_old,s.t,4)
        ys=arc(ts).T
        vs=[vel(z) for z in ys]
        for o,F,G in surfaces:
            def f(t): return F(arc(t)[:3])
            def df(t):
                z=arc(t)
                return G(z[:3])@vel(z)
            for i,(l,r) in enumerate(zip(ts,ts[1:])):
                L,R=ys[i,:3],ys[i+1,:3]
                if o['id']==last and l<1e-8:
                    if r<=1e-8: continue
                    l=1e-8
                    L=arc(l)[:3]
                a0,b0=F(L),F(R)
                if a0*b0>0:
                    if not (a0>0 and G(L)@vs[i]<0<G(R)@vs[i+1]): continue
                    r=brentq(df,l,r,xtol=1e-14)
                    if f(r)>0: continue
                t=brentq(f,l,r,xtol=1e-14)
                z=arc(t)
                if 'plane_z' in o and np.max(np.abs(z[:2]))>o['extent']: continue
                candidates.append((t,o,z,G(z[:3])))
                break
        if candidates: return min(candidates,key=lambda e:e[0])[1:]
    raise RuntimeError('open '+c['name'])

def trace(c,fine=False):
    M,a=c['M'],c['a']
    inside=c.get('inside','')
    n=next((o['ior'] for o in c['objects'] if o['id']==inside),1.)
    x=np.array(c['x0'],float)
    p=start(x,c['d0'],M,a,n)
    Q0=field(x,M,a)[0]
    y=np.r_[x,p,0.]
    last=''
    branches=iter(c.get('branches',''))
    out=[]
    for _ in range(c.get('max_events',9)):
        o,y,N=first(y,c,n,M,a,last,fine)
        x,p=y[:3],y[3:6]
        last=o['id']
        assert abs(K(x,p,M,a,n))<2e-8, (c['name'],K(x,p,M,a,n))
        q0=p.copy()
        kind=o.get('kind','stop')
        act='H'
        R=0.
        if kind in ('mirror','glass'):
            ask='M' if kind=='mirror' else next(branches)
            nt=1. if inside==last else o.get('ior',1.)
            p,n,R,act=bounce(x,p,N,M,a,n,nt,ask)
            if act=='T': inside=last if inside!=last else ''
            assert abs(K(x,p,M,a,n))<2e-8
            y[3:6]=p
        Q=field(x,M,a)[0]
        out.append(dict(id=last,action=act,x=x.tolist(),pin=q0.tolist(),pout=p.tolist(),
                        dt=float(y[6]),n=n,R=float(R),
                        g=float(np.sqrt((1-Q)/(1-Q0))) if last!='bh' else None))
        if act=='H': break
    else:
        if 'max_events' not in c: raise RuntimeError('bounce budget')
    return dict(name=c['name'],events=out)

def load_cases():
    return json.loads((D/'faelle.json').read_text(encoding='utf-8'))

if __name__=='__main__':
    data=[trace(c,'--fine' in sys.argv) for c in load_cases()]
    if '--check' in sys.argv:
        expected=json.loads((D/'soll.json').read_text(encoding='utf-8'))
        assert len(data)==len(expected)
        worst=0.
        for got,want in zip(data,expected):
            assert got['name']==want['name'] and len(got['events'])==len(want['events'])
            for e,h in zip(got['events'],want['events']):
                for key in h:
                    if h[key] is None or isinstance(h[key],str): assert e[key]==h[key]
                    else: worst=max(worst,float(np.max(np.abs(np.asarray(e[key])-h[key]))))
        print(len(data),'cases,',sum(len(q['events']) for q in data),'events. Max abs change',worst)
        assert worst<1e-7
    else: print(json.dumps(data,indent=2,allow_nan=False))
