"""An independent check of the calendar's sun and moon: gravity itself.

The sun, the moon and the planets that matter are moved by Newton's law (plus the earth's flattening), integrated numerically. Nothing of the
series in samples/calendar/astro.py is used for that, except to find where the bodies started: twelve numbers, fitted over two years. A wrong
or missing term of the series shows up as a difference that no choice of twelve numbers can hide. Known moments (EVENTS) pin the absolute position.

  python3 tests/astro/gravity.py fit        find the start again (about a minute) and show how well series and gravity agree
  python3 tests/astro/gravity.py gap [N]    how far the rise and set times of the sample are from this orbit, every Nth event of 2026
"""
import collections, math, os, sys
import numpy as np
from scipy.integrate import solve_ivp
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A={}                                     # the sample's own scripts run by CPython: only to fit the start of the orbit, and for the measurement below
for f in ('astro','calendar'): exec(compile(open(f'{ROOT}/samples/calendar/{f}.py').read().split('def draw_moon')[0],f,'exec'),A)
AU=149597870.7; R=math.radians
GM=np.array([132712440041.94,22031.86,324858.592,398600.4354,4902.800066,42828.375,126712764.8,37940585.2])  # km3/s2: Sun Mercury Venus Earth Moon Mars Jupiter Saturn
GMd=GM*86400.0**2   # km3/day2
# Standish approximate elements (J2000 ecliptic), 1800-2050: a,e,I,L,peri,node + rates per century
EL={1:(0.38709927,0.20563593,7.00497902,252.25032350,77.45779628,48.33076593, 0.00000037,0.00001906,-0.00594749,149472.67411175,0.16047689,-0.12534081),
    2:(0.72333566,0.00677672,3.39467605,181.97909950,131.60246718,76.67984255, 0.00000390,-0.00004107,-0.00078890,58517.81538729,0.00268329,-0.27769418),
    5:(1.52371034,0.09339410,1.84969142,-4.55343205,-23.94362959,49.55953891, 0.00001847,0.00007882,-0.00813131,19140.30268499,0.44441088,-0.29257343),
    6:(5.20288700,0.04838624,1.30439695,34.39644051,14.72847983,100.47390909, -0.00011607,-0.00013253,-0.00183714,3034.74612775,0.21252668,0.20469106),
    7:(9.53667594,0.05386179,2.48599187,49.95424423,92.59887831,113.66242448, -0.00125060,-0.00050991,0.00193609,1222.49362201,-0.41897216,-0.28867794)}
def planet(k,jde):
    t=(jde-2451545.0)/36525; a,e,I,L,w,N,*d=EL[k]; a+=d[0]*t;e+=d[1]*t;I+=d[2]*t;L+=d[3]*t;w+=d[4]*t;N+=d[5]*t
    M=R((L-w+180)%360-180); E=M
    for _ in range(20): E=M+e*math.sin(E)
    x=a*(math.cos(E)-e); y=a*math.sqrt(1-e*e)*math.sin(E); o=R(w-N);N=R(N);I=R(I)
    X=(math.cos(o)*math.cos(N)-math.sin(o)*math.sin(N)*math.cos(I))*x+(-math.sin(o)*math.cos(N)-math.cos(o)*math.sin(N)*math.cos(I))*y
    Y=(math.cos(o)*math.sin(N)+math.sin(o)*math.cos(N)*math.cos(I))*x+(-math.sin(o)*math.sin(N)+math.cos(o)*math.cos(N)*math.cos(I))*y
    return np.array([X,Y,math.sin(o)*math.sin(I)*x+math.cos(o)*math.sin(I)*y])*AU
EPS0=R(23.43929111); POLE=np.array([0,-math.sin(EPS0),math.cos(EPS0)]); J2=1.08263e-3; RE=6378.137
def acc(p):   # p (8,3) km -> km/day2
    a=np.zeros_like(p)
    d=p[None,:,:]-p[:,None,:]; r2=(d**2).sum(-1); np.fill_diagonal(r2,1); a=(GMd[None,:,None]*d/(r2**1.5)[:,:,None]*(1-np.eye(8))[:,:,None]).sum(1)
    r=p[4]-p[3]; rr=math.sqrt(r@r); z=(r@POLE)/rr; k=1.5*J2*GMd[3]*RE**2/rr**4
    j=k*((5*z*z-1)*r/rr-2*z*POLE); a[4]+=j; a[3]-=j*GM[4]/GM[3]
    return a
def rhs(t,y): q=y.reshape(2,8,3); return np.concatenate([q[1].ravel(),acc(q[0]).ravel()])
def prec(jde):
    """rotation from mean ecliptic and equinox of date to J2000 (Lieske 1977)"""
    t=(jde-2451545)/36525; s=math.radians(1/3600)
    eta=(47.0029*t-0.03302*t*t+6e-5*t**3)*s; Pi=R(174.876384)-(869.8089*t-0.03536*t*t)*s; p=(5029.0966*t+1.11113*t*t-6e-6*t**3)*s
    # date: lon' ; J2000: node Pi ; date node = Pi+p
    def Rz(a): c,s_=math.cos(a),math.sin(a); return np.array([[c,-s_,0],[s_,c,0],[0,0,1]])
    def Rx(a): c,s_=math.cos(a),math.sin(a); return np.array([[1,0,0],[0,c,-s_],[0,s_,c]])
    return Rz(Pi)@Rx(eta)@Rz(-(Pi+p))
def sph(l,b,r): l,b=R(l),R(b); return np.array([r*math.cos(b)*math.cos(l),r*math.cos(b)*math.sin(l),r*math.sin(b)])
def tosph(v): return math.degrees(math.atan2(v[1],v[0]))%360, math.degrees(math.asin(v[2]/np.linalg.norm(v))), np.linalg.norm(v)

T0=2461041.5; M3=GM[3]+GM[4]                # 1 January 2026
START=np.array([-26072217.8, 144774551.0, -9304.424377, -2573765.35, -466238.8558, 36.16642952, 144327.6397, 329394.8961, 31753.98855, -86772.55168, 36363.22366, 482.5570636])   # earth from sun, moon from earth: km and km/day, ecliptic J2000
def build(x):
    q=np.zeros((8,3)); v=np.zeros((8,3)); q[3]=x[0:3]; v[3]=x[3:6]; q[4]=q[3]+x[6:9]; v[4]=v[3]+x[9:12]
    for k in EL: q[k]=planet(k,T0); v[k]=(planet(k,T0+.05)-planet(k,T0-.05))/.1
    return np.concatenate([(q-(GM[:,None]*q).sum(0)/GM.sum()).ravel(),(v-(GM[:,None]*v).sum(0)/GM.sum()).ravel()])
def orbit(x,lo,hi):
    """State at any time between lo and hi (dynamical time)."""
    y=build(x); f=solve_ivp(rhs,(T0,hi),y,method='DOP853',rtol=1e-11,atol=1e-5,dense_output=True).sol if hi>T0 else None; b=solve_ivp(rhs,(T0,lo),y,method='DOP853',rtol=1e-11,atol=1e-5,dense_output=True).sol if lo<T0 else None; return lambda t: f(t) if t>=T0 and f else b(t)
wrap=lambda d:(d+180)%360-180
def residuals(f,ts):
    """Series minus gravity in seconds of arc: sun longitude, latitude, moon longitude, latitude, and the moon's distance as an angle."""
    o=[]
    for t in ts:
        q=f(t)[:24].reshape(8,3); P=prec(t).T; S=tosph(P@(q[0]-q[3])); M=tosph(P@(q[4]-q[3])); a=A['sun_geometric'](t); b=A['moon_geometric'](t); o.append([wrap(a[0]-S[0])*3600,(a[1]-S[1])*3600,wrap(b[0]-M[0])*3600*math.cos(R(b[1])),(b[1]-M[1])*3600,(b[2]-M[2])/385000*206265*.3])
    return np.array(o)
def fit():
    def at(g,t): h=.01; return g(t),(8*(g(t+h)-g(t-h))-(g(t+2*h)-g(t-2*h)))/(12*h)
    s,sv=at(lambda t:prec(t)@sph(*A['sun_geometric'](t)[:2],A['sun_geometric'](t)[2]*AU),T0); m,mv=at(lambda t:prec(t)@sph(*A['moon_geometric'](t)),T0); x=np.concatenate([-s,-sv,m,mv]); sc=np.repeat([100.,2.,1.,.05],3); ts=T0+np.arange(-365,365,3.37)
    for _ in range(3):
        r=residuals(orbit(x,ts[0],ts[-1]),ts); J=[]
        for i in range(12): d=x.copy(); d[i]+=sc[i]; J.append((residuals(orbit(d,ts[0],ts[-1]),ts)-r).ravel())
        x=x+np.linalg.lstsq(np.array(J).T,-r.ravel(),rcond=None)[0]*sc
    return x,residuals(orbit(x,ts[0],ts[-1]),ts)
EVENTS=[('2018-09-03T02:37:24','moon',270),('2018-09-09T18:01:28','moon',0),('2018-09-16T23:14:57','moon',90),('2018-09-25T02:52:26','moon',180),('2018-03-20T16:15:27','sun',0),('2018-06-21T10:07:18','sun',90),('2018-09-23T01:54:06','sun',180),('2018-12-21T22:22:44','sun',270)]   # to the second, from the JPL ephemeris DE421 as printed in the documentation of the Skyfield library
def dt(jd): return A['delta_t_days'](2000+(jd-2451545)/365.25)
def ref_place(f,jd,moon):
    """apparent geocentric vector in true equator of date, km"""
    jde=jd+dt(jd); q=f(jde)[:24].reshape(8,3); P=prec(jde).T
    c=299792.458*86400
    tgt=4 if moon else 0; E=q[3]; Ev=f(jde)[24:].reshape(8,3)[3]; d=np.linalg.norm(q[tgt]-E)
    qt=f(jde-d/c)[:24].reshape(8,3)[tgt]; v=qt-E; d=np.linalg.norm(v); v=v+Ev*d/c   # light time, then stellar aberration
    l,b,r=tosph(P@v); t=(jde-2451545)/36525; dp,de=nutation(t); l+=dp; e=R(A['_obliquity'](t)+de); s=sph(l,b,r)
    return np.array([s[0],s[1]*math.cos(e)-s[2]*math.sin(e),s[1]*math.sin(e)+s[2]*math.cos(e)])
N=[(0,0,0,0,1,-171996,-174.2,92025,8.9),(-2,0,0,2,2,-13187,-1.6,5736,-3.1),(0,0,0,2,2,-2274,-.2,977,-.5),(0,0,0,0,2,2062,.2,-895,.5),(0,1,0,0,0,1426,-3.4,54,-.1),(0,0,1,0,0,712,.1,-7,0),(-2,1,0,2,2,-517,1.2,224,-.6),(0,0,0,2,1,-386,-.4,200,0),(0,0,1,2,2,-301,0,129,-.1),(-2,-1,0,2,2,217,-.5,-95,.3),(-2,0,1,0,0,-158,0,0,0),(-2,0,0,2,1,129,.1,-70,0),(0,0,-1,2,2,123,0,-53,0),(2,0,0,0,0,63,0,0,0),(0,0,1,0,1,63,.1,-33,0),(2,0,-1,2,2,-59,0,26,0),(0,0,-1,0,1,-58,-.1,32,0),(0,0,1,2,1,-51,0,27,0)]
def nutation(t):
    D=297.85036+445267.111480*t;M=357.52772+35999.050340*t;Mp=134.96298+477198.867398*t;F=93.27191+483202.017538*t;O=125.04452-1934.136261*t; p=e=0
    for a,b,c,d,o,s,s1,k,k1 in N: g=R(a*D+b*M+c*Mp+d*F+o*O); p+=(s+s1*t)*math.sin(g); e+=(k+k1*t)*math.cos(g)
    return p/36e6,e/36e6
def gast(jd):
    t=(jd-2451545)/36525; dp,de=nutation((jd+dt(jd)-2451545)/36525); return 280.46061837+360.98564736629*(jd-2451545)+0.000387933*t*t+dp*math.cos(R(A['_obliquity'](t)+de))
def height(f,jd,lat,lon,moon,topo):
    v=ref_place(f,jd,moon); th=R(gast(jd)+lon); la=R(lat); up=np.array([math.cos(la)*math.cos(th),math.cos(la)*math.sin(th),math.sin(la)])
    if topo:   # rigorous: observer on the ellipsoid, topocentric altitude, topocentric semidiameter
        fl=1/298.257; cc=1/math.sqrt(math.cos(la)**2+(1-fl)**2*math.sin(la)**2); ob=6378.137*np.array([cc*math.cos(la)*math.cos(th),cc*math.cos(la)*math.sin(th),(1-fl)**2*cc*math.sin(la)]); w=v-ob; d=np.linalg.norm(w); alt=math.degrees(math.asin(w@up/d)); sd=math.degrees(math.asin((1737.4 if moon else 696000)/d)); return alt+34/60+sd
    d=np.linalg.norm(v); alt=math.degrees(math.asin(v@up/d))
    return alt-(0.7275*math.degrees(math.asin(6378.14/d))-34/60) if moon else alt+50/60

def refine(f,t,lat,lon,moon,topo):
    """The moment near t when the body crosses its horizon on the gravity orbit."""
    h=2/1440; g=lambda q:height(f,q,lat,lon,moon,topo); a,b=t-h,t+h; fa,fb=g(a),g(b); k=0
    while fa*fb>0 and k<4: h*=2; a,b=t-h,t+h; fa,fb=g(a),g(b); k+=1
    if fa*fb>0: return None
    while b-a>1e-8:
        m=(a+b)/2; fm=g(m)
        if fa*fm<=0: b=m
        else: a,fa=m,fm
    return (a+b)/2
same_minute=lambda a,b: math.floor(a*1440+.5)==math.floor(b*1440+.5)
if __name__=='__main__':
    if sys.argv[1:2]==['fit']:
        x,r=fit(); print('START='+repr([float(f'{v:.10g}') for v in x])); print('series against gravity, seconds of arc: sun lon lat, moon lon lat dist'); print('rms',np.sqrt((r**2).mean(0)).round(2),'largest',np.abs(r).max(0).round(2))
    else:
        n=int(sys.argv[2]) if len(sys.argv)>2 else 7; f=orbit(START,T0-1,T0+367)
        for topo,what in ((False,'same convention as almanacs (34 minutes of refraction, fixed radius of the sun, earth a sphere)'),(True,'observer on the flattened earth, true radius and parallax of the sun')):
            print(what); print(f'{"":5} {"city":12} events  mean s   95% s   max s   same minute')
            for moon in (False,True):
                for name,la,lo,off,rule in A['cities']:
                    d=[];g=[]
                    for t,up in A['crossings'](T0+1,364.0,la,lo,moon)[::n]:
                        r=refine(f,t,la,lo,moon,topo)
                        if r is not None: d.append(abs(t-r)*86400); g.append(same_minute(t,r))
                    print(f'{"moon" if moon else "sun":5} {name:12} {len(d):5} {np.mean(d):7.2f} {np.percentile(d,95):7.2f} {max(d):7.2f}   {100*np.mean(g):6.1f}%',flush=True)
