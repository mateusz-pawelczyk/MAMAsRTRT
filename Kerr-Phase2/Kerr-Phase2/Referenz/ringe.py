"""Independent finite-source Schwarzschild check. No Kerr solver or fitting.
Distances in M. Eye (+20,0,0), coordinate sphere (-10,0,0), radius 1.
"""
import json, math as m
from scipy.integrate import quad
from scipy.optimize import brentq, minimize_scalar
def psi(p,r):
    # z = sqrt(1-p/r) removes the turning point singularity.
    def f(z):
        t=1-z*z
        return 2/m.sqrt(1+t-(2/p)*(1+t+t*t))
    return quad(f,0,m.sqrt(1-p/r),epsabs=2e-13,epsrel=2e-13)[0]
def alpha(p):
    return m.asin(p/m.sqrt(1-2/p)*m.sqrt(.9)/20)
def ray(R,angle):
    p=brentq(lambda p:psi(p,20)+psi(p,R)-angle,3.0001,R,xtol=1.e-13)
    return alpha(p)
def ring(k):
    angle=(1+2*k)*m.pi
    def extent(q,sign):
        # q parametrizes the near-to-far meridian of the physical test sphere.
        R=m.sqrt(101-20*m.cos(q))
        da=m.atan2(m.sin(q),10-m.cos(q))
        return ray(R,angle+sign*da)
    def edge(sign):
        v=minimize_scalar(lambda q:sign*extent(q,sign),bounds=(0,m.pi),
                          method='bounded',options={'xatol':3e-13})
        assert v.success
        return sign*v.fun
    return [edge(1),ray(10,angle),edge(-1)]
def px(a):
    return 270*m.sqrt(3)*m.tan(a)
if __name__=='__main__':
    shadow=m.asin(m.sqrt(27*.9)/20)
    print('shadow',shadow,px(shadow))
    for k in range(3):
        radii=ring(k)
        assert shadow<radii[0]<radii[1]<radii[2]
        print('order',k,'angles in radians', radii)
        print('radii in pixels at 960 x 540, vertical FOV 60 degrees', list(map(px,radii)))
