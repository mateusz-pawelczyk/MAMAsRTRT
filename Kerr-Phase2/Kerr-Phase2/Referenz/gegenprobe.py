"""Second check for the packaged fixtures only. RK45 in coordinate delay,
covariant optical metric with analytic derivatives and an orthonormal triad.
The event integration does not call the first solver. Separate unit tests
of the first solver use its K, start and bounce functions. No -O flag.
"""
from scipy.integrate import solve_ivp
import numpy as np
from pathlib import Path
import json
rng=np.random.default_rng(128648)
root=Path(__file__).resolve().parent
import oracle as O
e0=np.array([1.,0.,0.,0.])
eta=np.diag([-1.,1.,1.,1.])
def metric(x,M,a,n=1,deriv=False):
    if not M:
        g=eta.copy()
        g[0,0]=-1/n**2
        if deriv:return g,np.zeros((4,4,4))
        return g
    X,Y,Z=x
    # r from focus distances via principal square root of x²+y²+(z+ia)²
    zc=np.sqrt(X*X+Y*Y+(Z+1j*a)**2)
    r=zc.real
    # 2M Re[1/zc]
    q=2*M*(1/zc).real
    # x + i y = (r - i a) e^{i φ_out} sinθ
    v=(X+1j*Y)/(r-1j*a)
    l=np.array([1.,-v.real,-v.imag,-Z/r])
    g=eta+q*np.outer(l,l)
    if deriv:
        d0=np.array([X,Y,Z+1j*a])
        dq=-2*M*(d0/(zc**3)).real
        dr=(d0/zc).real
        dv=(np.array([1,1j,0])-v*dr)/(r-1j*a)
        dl=np.zeros((3,4))
        dl[:,1]=-dv.real
        dl[:,2]=-dv.imag
        dl[:,3]=(Z/r*dr-np.array([0,0,1.]))/r
        dg=np.zeros((4,4,4))
        dg[1:]=dq[:,None,None]*np.outer(l,l)+q*(dl[:,:,None]*l[None,None,:]+l[None,:,None]*dl[:,None,:])
    if n!=1:
        w=g[:,0].copy()
        A=-g[0,0]
        if deriv:
            dw=dg[:,:,0].copy()
            dg+=(1-n**-2)*((dw[:,:,None]*w[None,None,:]+w[None,:,None]*dw[:,None,:])/A+np.outer(w,w)*dg[:,0,0].copy()[:,None,None]/A**2)
        g+=(1-n**-2)*np.outer(w,w)/A
    return (g,dg) if deriv else g
def checkBL():
    dm=0.
    dm2=0.
    for i in range(500):
        M=1
        a=rng.uniform(-.99,.99)
        r,th,ph=rng.uniform([2.5,.03,-np.pi],[22,np.pi-.03,np.pi])
        D=r*r-2*M*r+a*a
        H=r*r+a*a
        s,c=np.sin(th),np.cos(th)
        S=r*r+a*a*c*c
        X,Y,Z=np.sqrt(H)*s*np.cos(ph),np.sqrt(H)*s*np.sin(ph),r*c
        for n in (1,1.5):
            G=metric(np.array([X,Y,Z]),M,a,n)
            F=-2*M*r/D
            J=np.array([[1,F,0,0],[0,(X*r-Y*a*F)/H,X*c/s,-Y],[0,(Y*r+X*a*F)/H,Y*c/s,X],[0,c,-r*s,0]])
            bl=np.array([[-1+2*M*r/S,0,0,-2*M*r*a*s**2/S],[0,S/D,0,0],[0,0,S,0],[-2*M*r*a*s**2/S,0,0,(H+2*M*r*a*a*s**2/S)*s*s]])
            if n!=1:
                bl+=(1-n**-2)*np.outer(bl[:,0],bl[:,0])/(-bl[0,0])
            dm=max(dm,np.max(np.abs(J.T@G@J-bl)))
            p=rng.normal(size=3)
            P=np.r_[1.,p]
            K=O.K(np.array([X,Y,Z]),p,M,a,n)
            dm2=max(dm2,abs(K-.5*P@np.linalg.solve(G,P)))
    assert max(dm,dm2)<1e-9
    print('BL pullback max',dm,'H error max',dm2)
def triad(x,M,a):
    G=metric(x,M,a)
    u=e0/np.sqrt(-G[0,0])
    E=(np.eye(4)+np.outer(u,u)@G)[:,1:]
    w,v=np.linalg.eigh(E.T@G@E)
    return G,u,E@v@np.diag(1/np.sqrt(w))@v.T
def start(x,d,M,a,n):
    G,u,E=triad(x,M,a)
    return (-n*n*u+n*E@(d/np.linalg.norm(d)))*u[0]
def checkstart():
    worst=0
    for _ in range(1000):
        x=rng.normal(size=3)
        x*=rng.uniform(2.6,22)/np.linalg.norm(x)
        n,a=rng.uniform(1,2),rng.uniform(-.99,.99)
        d=rng.normal(size=3)
        p=metric(x,1,a,n)@start(x,d,1,a,n)
        worst=max(worst,np.max(np.abs(np.r_[1.,O.start(x,d,1,a,n)]-p)))
    assert worst<1e-10
    print('static start max',worst)
def checkbounce():
    worst=0
    for _ in range(1000):
        x=rng.normal(size=3)
        x*=rng.uniform(2.6,22)/np.linalg.norm(x)
        n,a=rng.uniform(1,2),rng.uniform(-.99,.99)
        nt=rng.uniform(1,2)
        d=rng.normal(size=3);d/=np.linalg.norm(d)
        N=rng.normal(size=3)
        p=metric(x,1,a,n)@start(x,d,1,a,n)
        nn=triad(x,1,a)[2][1:].T@N;nn/=np.linalg.norm(nn)
        c=nn@d
        S=(nt/n)**2-1+c*c
        for mode in ('T','R'):
            pp,np_,R,act=O.bounce(x,p[1:],N,1,a,n,nt,mode)
            if S<0 or mode=='R':
                dd=d-2*c*nn; nm=n
            else:
                dd=n/nt*(d-c*nn+np.sign(c)*np.sqrt(S)*nn);nm=nt
            assert np_==nm
            if S<0:
                assert act=='I' and R==1.
            else:
                i=np.arccos(abs(c))
                t=np.arcsin(n/nt*np.sin(i))
                expected=.5*((np.sin(i-t)/np.sin(i+t))**2+(np.tan(i-t)/np.tan(i+t))**2)
                worst=max(worst,abs(expected-R))
            expectedp=metric(x,1,a,nm)@start(x,dd,1,a,nm)
            worst=max(worst,np.max(np.abs(np.r_[1.,pp]-expectedp)))
    assert worst<1e-9
    print('refraction+TIR+Fresnel max',worst)


def next_event(x,v,M,a,n,c,last,inside):
    def f(t,y):
        x,v=y[:3],y[3:]
        g,dg=metric(x,M,a,n,True)
        acc=np.linalg.solve(g,(v@dg@v)*.5-v@np.einsum('ijk,k->ij',dg,v))
        return np.r_[v[1:],acc]/(-v[0])
    def e_sky(t,y):
        return c['sky']-np.linalg.norm(y[:3])
    e_sky.terminal=True
    events=[e_sky];ids=['sky']
    if M:
        def e_bh(t,y):
            X,Y,Z=y[:3]
            return np.sqrt(X*X+Y*Y+(Z+1j*a)**2).real - M-np.sqrt(M*M-a*a)
        e_bh.terminal=True
        events.append(e_bh);ids.append('bh')
    for o in c['objects']:
        if 'plane_z' in o:
            def e(t,y,o=o):return y[2]-o['plane_z']
        else:
            def e(t,y,o=o):return np.linalg.norm(y[:3]-o['C'])-o['radius']
            e.terminal=True
            e.direction=1 if inside==o['id'] else -1
        events.append(e);ids.append(o['id'])
    res=solve_ivp(f,[0,300],np.r_[x,v],rtol=4e-14,atol=2e-15,events=events,max_step=.06 if M else .24)
    assert res.success
    candidates=[]
    for i,ts in enumerate(res.t_events):
        for t,y in zip(ts,res.y_events[i]):
            if ids[i]=='ground' and np.max(np.abs(y[:2]))>6:continue
            candidates.append((t,ids[i],y))
    t,id_,y=min(candidates)
    if not M:
        # Flat case: analytic roots for smallest spheres.
        cand=[]
        for o in c['objects']:
            D=x-o['C']
            k=v[1:]/(-v[0])
            disc=(D@k)**2-(k@k)*(D@D-o['radius']**2)
            if disc<0:continue
            for sign in (-1,1):
                tt=(-D@k+sign*np.sqrt(disc))/(k@k)
                if tt>1e-8: cand.append((tt,o['id'],np.r_[x+tt*k,v]))
        if cand:t,id_,y=min(cand)
    return t,id_,y[:3],y[3:]
def validate():
    inputs=json.load(open(root/'faelle.json'))
    target=json.load(open(root/'soll.json'))
    assert len(inputs)==len(target)
    worstx,worstp,worstt,total=0,0,0,0
    for c,expected in zip(inputs,target):
        assert c['name']==expected['name']
        M,a=c['M'],c['a']
        inside=c.get('inside','')
        n=next((o['ior'] for o in c['objects'] if o['id']==inside),1.)
        x=np.array(c['x0'],float)
        v=start(x,c['d0'],M,a,n)
        t=0; last=''
        nextbranch=iter(c.get('branches',''))
        for e in expected['events']:
            tt,last,x,v=next_event(x,v,M,a,n,c,last,inside)
            assert last==e['id'],(c['name'],last,e['id'])
            t+=tt
            p=metric(x,M,a,n)@v
            ex=np.linalg.norm(x-e['x'])
            ep=np.linalg.norm(p-np.r_[1.,e['pin']])
            worstx=max(worstx,ex);worstp=max(worstp,ep);worstt=max(worstt,abs(t-e['dt']));total+=1
            if ex>1e-9 or ep>1e-9: print(c['name'],ex,ep)
            if last in ('sky','bh') or next(o for o in c['objects'] if o['id']==last)['kind']=='stop':
                assert e['action']=='H' and e is expected['events'][-1]
                break
            G,u,E=triad(x,M,a)
            o=next(o for o in c['objects'] if o['id']==last)
            N=E[1:].T@(x-o['C'])
            N/=np.linalg.norm(N)
            d=E.T@G@v
            d/=np.linalg.norm(d)
            nt=1 if inside==last else o.get('ior',1.)
            tang=n/nt*(d-N*(N@d))
            action='M' if o['kind']=='mirror' else next(nextbranch)
            if action!='M' and tang@tang>1:action='I'
            assert action==e['action']
            if action=='T':
                d=tang+np.sign(d@N)*np.sqrt(1-tang@tang)*N
                n=nt
                inside='' if inside else last
            else:d=d-2*(d@N)*N
            v=start(x,d,M,a,n)
            pp=metric(x,M,a,n)@v
            worstp=max(worstp,np.linalg.norm(pp-np.r_[1.,e['pout']]))
    print(len(inputs),total,'event-end x err norm max',worstx,'p err norm max',worstp,'time err',worstt)
    assert total==64 and max(worstx,worstp,worstt)<2e-7
if __name__=='__main__':
    checkBL()
    checkstart()
    checkbounce()
    validate()
