"""Numerical reference for Kerr lens pixels. Units M=G=c=1, BL, ZAMO.
Print phi wrapped to [-pi,pi). Time = t_obs - t_em. Camera phi=0 at t_obs.
ODE uses canonical covectors and reversed Mino parameter, as distinct from the
regularized quartic ODE in u=1/r and a 3-vector used in the GPU renderer.
See Gralla & Lupsasca (2020), arXiv:1910.12881v3 eqs. (6)-(9).
"""
import json
from pathlib import Path
from math import sin,cos,tan,radians,sqrt,pi
from scipy.integrate import solve_ivp

def isco(a):
    s=1+(1-a*a)**(1/3)*((1+a)**(1/3)+(1-a)**(1/3))
    t=sqrt(3*a*a+s*s)
    return 3+t-sqrt((3-s)*(3+s+2*t))

def solve(x,y,a=.94,incl=74,R=20,w=960,h=540,fovy=60,tol=2e-12,aux=False):
    th=radians(incl)
    S=R*R+a*a*cos(th)**2
    D=R*R-2*R+a*a
    A=(R*R+a*a)**2-a*a*D*sin(th)**2
    focal=h/2/tan(radians(fovy/2))
    nx=(x+.5-w/2)/focal
    ny=(h/2-y-.5)/focal
    nz=1/sqrt(nx**2+ny**2+1)
    # future-directed unit local frequency photon, from scene towards camera
    L=-sqrt(A/S)*sin(th)*nx*nz
    E=sqrt(S*D/A)+2*a*R*L/A
    init=[R,th,0,0,sqrt(S/D)*nz,sqrt(S)*ny*nz]
    # Hamiltonian on null shell: 2 Sigma H = D p_r²+p_th²−P²/D+(L/s−aE s)²
    def ode(q,z):
        r,theta,phi,delay,pr,pth=z
        s,c=sin(theta),cos(theta)
        D=r*r-2*r+a*a
        P=(r*r+a*a)*E-a*L
        f=P/D
        return [-D*pr,-pth, -(a*f+L/(s*s)-a*E), (r*r+a*a)*f+a*(L-a*E*s*s),
                (r-1)*(pr*pr+f*f)-2*r*E*f,(a*a*E*E-L*L/s**4)*s*c]
    def equator(q,z): return z[1]-pi/2
    def inner(q,z): return z[0]-(1+sqrt(1-a*a)+.0001)
    def outer(q,z): return z[0]-1000
    inner.terminal=outer.terminal=True
    sol=solve_ivp(ode,[0,16],init,method='DOP853',rtol=tol,atol=.1*tol,
                    events=(equator,inner,outer),max_step=.05)
    assert sol.status==1,sol.message
    record={'x':x,'y':y, 'kind':'shadow' if len(sol.t_events[1]) else 'sky'}
    if aux: record.update(events=[round(float(z[0]),6) for z in sol.y_events[0]])
    for n,(r,theta,phi,delay,pr,pth) in enumerate(sol.y_events[0]):
        if isco(a)<=r<=12:
            om=1/(r**1.5+a)
            ut=1/sqrt(1-2/r+4*om*a/r-om**2*(r*r+a*a+2*a*a/r))
            g=1/(ut*(E-om*L))
            record.update(kind='disk',r=float(r),phi=float((phi+pi)%(2*pi)-pi),g=float(g),dt=float(delay))
            if aux: record.update(order=n,rawphi=float(phi))
            break
    return record

if __name__=='__main__':
    points=[(0,0),(480,270),(220,285),(730,285),(479,215),(510,170),(520,130),(510,110),(280,220),(280,280),(320,240),(330,270),(390,300),(470,330),(485,387),(585,300),(650,270),(690,210),(740,270),(800,220),(891,399),
            (415,240),(415,251),(417,240),(419,240),(419,255),(419,257),(420,247),(423,231),(424,227),(419,250),(421,242),(425,241),(510,90),(510,420),(510,150)]
    data=[solve(x,y) for x,y in points]
    print(json.dumps(data,indent=2))
    Path(__file__).with_suffix('.json').write_text(json.dumps(data,indent=2)+'\n')
