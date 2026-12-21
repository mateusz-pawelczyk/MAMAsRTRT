import sys,csv,collections
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"Kerr-Phase2/Kerr-Phase2/Referenz"))
import oracle as o
from scipy.integrate import solve_ivp
def vector(row,keys):
    return np.array([float(row[k]) for k in keys.split()])
def invariants(x,p,n,a):
    Q,l,r=o.field(x,1,a)
    h=o.K(x,p,1,a,n)/(1+p@p+Q*(l@p-1)**2)
    L=x[0]*p[1]-x[1]*p[0]
    # cylindrical decomposition of covariant p_theta (fixed r,phi_KS)
    rho=np.hypot(*x[:2])
    if rho:
        pt=x[2]/r*np.hypot(r,a)*np.dot(x[:2],p[:2])/rho-r*rho/np.hypot(r,a)*p[2]
        C=pt**2+(x[2]/r)**2*((L*np.hypot(r,a)/rho)**2-a*a)
    else:
        C=(r*r+a*a)*np.dot(p[:2],p[:2])-a*a
    return np.array([h,L,C])
rows=collections.defaultdict(list)
for row in csv.DictReader(open(sys.argv[1])):
    rows[row['name'],int(row['flag'])].append(row)
res=[];errors=[];diff=[];actions=collections.Counter()
for (name,f),entries in rows.items():
    if f:continue
    first=entries[0]
    if not name.startswith(('A','B','C','fresh')):
        for flag in [0,8,24]:
            e=rows[name,flag][0]
            print(name,flag,e['kind'],e['act'],e['R'])
            assert e['kind']==('3' if name=='chord' else '1')
            if name=='equal':
                assert [v['act'] for v in rows[name,flag]]==['T','T','H']
                assert all(float(v['R'])==0 and float(v['n'])==1 for v in rows[name,flag])
            if name.startswith('tir'):
                assert e['act']==('I' if int(name[3:])>0 else 'T')
                b=float(np.float32(e['y0']))
                ci=np.sqrt(1-b*b)
                ct=np.sqrt(max(0,1-2.25*b*b))
                R=.5*(((1.5*ci-ct)/(1.5*ci+ct))**2+((ci-1.5*ct)/(ci+1.5*ct))**2)
                assert abs(float(e['R'])-R)<1e-5,(R,e)
        continue
    a=float(first['spin']);x=vector(first,'x0 y0 z0');d=vector(first,'dx dy dz')
    n=1.;p=o.start(x,d,1,a,n);y0=np.r_[x,p,0]
    if not name.startswith('fresh'):
        fine=rows[name,16]
        sig=lambda r:(r['id'],r['act'],r['kind'])
        assert list(map(sig,rows[name,64]))==list(map(sig,entries)),('HULL MISMATCH',name)
        if list(map(sig,fine))!=list(map(sig,entries)):diff.append((name,list(map(sig,entries)),list(map(sig,fine))))
    for row in entries:
        actions[row['act']]+=1
        beg=invariants(x,p,n,a)
        x=vector(row,'x y z');p=vector(row,'px py pz')
        end=invariants(x,p,n,a)
        delta=np.abs(end-beg)
        res.append([abs(end[0]),delta[1]/(1+abs(beg[1])),delta[2]/(1+abs(beg[2])) if n==1 else 0])
        n=float(row['n']);p=vector(row,'qx qy qz')
        if name.startswith('fresh'):
            # stop at horizon/finite sky. Integrate the same Hamilton state backward in affine parameter.
            def event(t,y):
                return np.linalg.norm(y[:3])-32 if row['kind']=='3' else o.field(y[:3],1,a)[2]-1-np.sqrt(1-a*a)
            event.terminal=True
            rhs=lambda t,y:o.rhs(y,1,a,1)
            kw=dict(method='DOP853',rtol=3e-12,atol=2e-13,max_step=.4)
            sol=solve_ivp(rhs,[0,160],y0,events=event,**kw)
            assert sol.status==1
            y=sol.y[:,-1]
            rev=solve_ivp(rhs,[sol.t[-1],0],y,**kw)
            errors.append([max(abs(y[:3]-x)),max(abs(y[3:6]-p)),abs(y[6]-float(row['t'])),max(abs(rev.y[:,-1]-y0))])
print('max normalized H,Lz,Carter',np.max(res,axis=0),'p99',np.percentile(res,99,axis=0),'segments',len(res),'actions',actions)
if errors:print('60 fresh max x,p,dt,back',np.max(errors,axis=0))
print('different paths',len(diff),diff[:10])
assert not diff and np.isfinite(res).all()
