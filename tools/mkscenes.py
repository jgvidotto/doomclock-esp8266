"""Art of the "Ranger" and "Convoy" clock faces -> firmware/src/scenes_art.h (all of it drawn here, nothing external).
  python tools/mkscenes.py firmware/src/scenes_art.h [preview.png]"""
import sys, os, numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageChops
from math import sin, cos, pi, tau
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mkcyberfont.py')).read()
ns = {}; exec(src[src.index('def P(s)'):src.index('def mask(')], ns); G = dict(ns['G']); G['1'] = [[(1,1),(2,0),(2,6)]]
T = 6.0; Y, X = np.mgrid[0:240, 0:240].astype(np.float32)
R8=[[(0.3,0),(3.7,0),(3.7,3),(0.3,3),(0.3,0)],[(0,3),(4,3),(4,6),(0,6),(0,3)]]
def chaikin(p,n=3):
    closed=p[0]==p[-1] and len(p)>2
    p=[np.array(q,float) for q in p]
    for _ in range(n):
        if closed:
            q=p[:-1]; o=[]
            for a,b in zip(q,q[1:]+q[:1]): o+=[a*.75+b*.25,a*.25+b*.75]
            p=o+[o[0]]
        else:
            o=[p[0]]
            for a,b in zip(p,p[1:]): o+=[a*.75+b*.25,a*.25+b*.75]
            p=o+[p[-1]]
    return p
def text(s,cx,y,w,h,st,gap,rnd=False,align='c',colon=None):
    """mascara 0..1 na tela inteira"""
    colon=colon or w*.45; adv=[]; 
    for c in s: adv.append({':':colon,' ':w*.6,'°':w*.45}.get(c,w)+gap)
    tot=sum(adv)-gap; x=cx-tot/2 if align=='c' else cx if align=='l' else cx-tot
    K=4; im=Image.new('L',(240*K,240*K)); d=ImageDraw.Draw(im); r=st*K/2
    def dot(px,py,rr): d.ellipse([px-rr,py-rr,px+rr,py+rr],fill=255) if rnd else d.rectangle([px-rr,py-rr,px+rr,py+rr],fill=255)
    for c,a in zip(s,adv):
        if c==':':
            for f in (.3,.72): dot((x+(a-gap)/2)*K,(y+h*f)*K,r*1.15)
        elif c=='°':
            q=w*.17; d.ellipse([x*K,y*K,(x+2*q)*K,(y+2*q)*K],outline=255,width=max(int(st*K*.6),K))
        elif c!=' ':
            for l in (R8 if rnd and c=='8' else G[c]):
                p=chaikin(l) if rnd else l
                p=[((x+q[0]*w/4)*K,(y+q[1]*h/6)*K) for q in p]
                if rnd:
                    for a0,b0 in zip(p,p[1:]):
                        n=max(1,int(np.hypot(b0[0]-a0[0],b0[1]-a0[1])))
                        for i in range(n+1): dot(a0[0]+(b0[0]-a0[0])*i/n,a0[1]+(b0[1]-a0[1])*i/n,r)
                else:
                    d.line(p,fill=255,width=int(st*K),joint='curve')
                    for q in p: dot(q[0],q[1],r)
        x+=a
    return np.asarray(im.resize((240,240),Image.BOX),np.float32)/255
def blur(m,s): return np.asarray(Image.fromarray((np.clip(m,0,1)*255).astype('u1')).filter(ImageFilter.GaussianBlur(s)),np.float32)/255
def over(c,m,col): m=np.clip(m,0,1)[...,None]; return c*(1-m)+np.array(col,np.float32)*m
class Lay:
    K=3
    def __init__(s,c): s.im=Image.fromarray(np.clip(c,0,255).astype('u1')).resize((720,720),0); s.d=ImageDraw.Draw(s.im,'RGBA')
    def p(s,pts): return [(x*3,y*3) for x,y in pts]
    def poly(s,pts,f,ol=None,w=2):
        q=s.p(pts); s.d.polygon(q,fill=f)
        if ol: s.line(pts+[pts[0]],ol,w)
    def line(s,pts,f,w=1):
        q=s.p(pts); s.d.line(q,fill=f,width=max(1,int(w*3)),joint='curve')
        if w>=2:
            r=w*1.5
            for x,y in q: s.d.ellipse([x-r,y-r,x+r,y+r],fill=f)
    def ell(s,x,y,rx,ry,f,ol=None,w=2): s.d.ellipse([(x-rx)*3,(y-ry)*3,(x+rx)*3,(y+ry)*3],fill=f,outline=ol,width=int(w*3))
    def rect(s,a,b,c,e,f,ol=None,w=2): s.d.rectangle([a*3,b*3,c*3,e*3],fill=f,outline=ol,width=int(w*3))
    def out(s): return np.asarray(s.im.resize((240,240),Image.BOX),np.float32).copy()
def smooth(seed,n=6):
    r=np.random.RandomState(seed); g=np.zeros((240,240))
    for _ in range(40):
        a,b=r.randint(1,n),r.randint(-n,n); g+=np.sin(X/240*tau*a+Y/240*tau*b+r.uniform(0,6))/(a+abs(b))
    g-=g.min(); return (g/g.max()).astype(np.float32)
CL2=smooth(8,14)
SX0,SY0,SX1,SY1=13,34,197,203
def rr(L,a,b,c,d,r,f,ol=None,w=1): L.d.rounded_rectangle([a*3,b*3,c*3,d*3],int(r*3),fill=f,outline=ol,width=int(w*3))
def case():
    c=np.zeros((240,240,3),np.float32)+np.array((14,13,11)); L=Lay(c); M=(150,92,54); HI=(216,160,108); LO=(80,44,26); DK=(34,20,14)
    rr(L,1,3,238,237,20,LO); rr(L,2,2,236,233,19,HI); rr(L,4,5,237,235,18,M)
    rr(L,7,27,203,210,15,LO); rr(L,9,30,205,212,15,HI); rr(L,8,28,204,211,15,(110,64,36)); rr(L,11,31,200,207,13,DK)
    # topo: medidor, grade, placa
    rr(L,18,8,66,25,4,DK,HI,1); rr(L,20,10,64,23,3,(226,212,160))
    for k in range(9): x=78+k*7; rr(L,x,10,x+3.4,23,1.5,DK)
    rr(L,150,9,196,24,3,(36,70,58),DK,1)
    # lado direito: trilho do dial, botao grande
    rr(L,209,30,232,112,5,DK,HI,1); rr(L,212,33,229,109,3,(226,212,160))
    for k in range(13): y=38+k*5.4; L.line([(213,y),(213+(9 if k%3==0 else 5),y)],(50,44,30),.9)
    L.ell(220.5,142,17,17,DK); L.ell(220,141,16,16,LO)
    for y in (184,200): L.ell(220.5,y,6.5,6.5,DK)
    for x in (30,86,142): rr(L,x,214,x+38,229,4,DK); 
    for x,y in ((11,14),(228,14),(11,226),(228,226)): L.ell(x,y,3.4,3.4,LO); L.ell(x-.4,y-.4,2.6,2.6,HI); L.line([(x-2,y-1.4),(x+1.4,y+1)],DK,.8)
    c=L.out(); r=np.random.RandomState(6); L=Lay(c)
    for _ in range(46):
        x,y=r.uniform(2,236),r.uniform(3,234); 
        if 9<x<204 and 28<y<211: continue
        if 206<x<235 and 28<y<210: continue
        a=r.uniform(0,3); q=r.uniform(2,8); L.line([(x,y),(x+cos(a)*q,y+sin(a)*q)],(236,190,140,120) if r.rand()<.6 else (74,40,24,190),.6)
    c=L.out(); g=(CL2-.5)*26; m=((X<8)|(X>204)|(Y<28)|(Y>211)); c+= (g*m)[...,None]; return over(c,text('RANGER',173,13,4,7,1.3,2),(255,226,170))
SM=np.asarray((lambda im:(ImageDraw.Draw(im).rounded_rectangle([SX0*3,SY0*3,SX1*3,SY1*3],33,fill=255),im.resize((240,240),Image.BOX))[1])(Image.new('L',(720,720))),np.float32)/255
def ranger(ph, kind):
    # kind: 0 day, 1 night (lantern), 2 rain (umbrella), 3 snow (lantern, thick scarf, snow on the hat)
    """ranger original (chapeu largo, bigode, poncho listrado, lampiao) e o tatu dele"""
    K=6; im=Image.new('L',(240*K,240*K)); d=ImageDraw.Draw(im); by=178
    def el(x,y,a,b,f): d.ellipse([(x-a)*K,(y-b)*K,(x+a)*K,(y+b)*K],fill=f)
    def ln(q,w,f=255):
        d.line([(a*K,b*K) for a,b in q],fill=f,width=max(1,int(w*K)),joint='curve')
        if w>1.2:
            for a,b in q: el(a,b,w/2,w/2,f)
    def po(q,f): d.polygon([(a*K,b*K) for a,b in q],fill=f)
    cx=69; bob=abs(cos(ph))*1.6; hy=by-22-bob; sy=hy-19; sw=sin(ph)
    def leg(o,f):
        a=.5*sin(ph+o); k=.7*max(0,cos(ph+o)); kx,ky=cx+sin(a)*11,hy+cos(a)*11; fx,fy=kx+sin(a-k)*11,min(ky+cos(a-k)*11,by-1.5)
        ln([(cx,hy),(kx,ky)],4.6,f); ln([(kx,ky),(fx,fy)],5,f); ln([(fx,fy),(fx+4.5,fy)],3.4,f)
    leg(pi,115)
    if kind == 2:                                                        # arm up, umbrella
        lx,ly=cx+13,sy+4; ln([(cx+3,sy+5),(cx+10,sy+10),(lx,ly)],3.6,150); ln([(lx,ly+4),(lx,sy-21)],1.5,200); el(lx,ly,2.3,2.3,255)
    elif kind:
        lx,ly=cx+17,sy+13; ln([(cx+3,sy+5),(cx+11,sy+11),(lx,ly)],3.6,150); el(lx,ly,2.3,2.3,255); q=.28*sin(ph+.6); gx,gy=lx-sin(q)*11,ly+cos(q)*11
        for rr_,f in ((13,22),(11,34),(9,48),(7,66),(5.4,88)):
            m=Image.new('L',im.size); ImageDraw.Draw(m).ellipse([(gx-rr_)*K,(gy-rr_)*K,(gx+rr_)*K,(gy+rr_)*K],fill=f); im.paste(ImageChops.lighter(im,m)); d=ImageDraw.Draw(im)
        ln([(lx,ly),(gx,gy-5)],1,200); po([(gx-4,gy-3),(gx,gy-7),(gx+4,gy-3)],200); d.rectangle([(gx-3.2)*K,(gy-3)*K,(gx+3.2)*K,(gy+4)*K],fill=110); el(gx,gy+.6,1.8,2.8,255); d.rectangle([(gx-4)*K,(gy+4)*K,(gx+4)*K,(gy+6)*K],fill=200)
    else:                                                                # free arm swinging
        a=.6*sin(ph+pi); lx,ly=cx+6+sin(a)*14,sy+7+cos(a)*13; ln([(cx+4,sy+5),(cx+8+sin(a)*5,sy+12),(lx,ly)],3.6,150); el(lx,ly,2.3,2.3,255)
    leg(0,215)
    # poncho com barra balancando
    e=[(cx-13-1.5*sw+k*27/8,hy+5+1.8*sin(ph*1+k*1.1)+(1.6 if k%2 else -1)) for k in range(9)]
    po([(cx-6,sy)]+[(cx-10,sy+6)]+e+[(cx+10,sy+7),(cx+6,sy)],165)
    for u,f in ((.42,70),(.6,235),(.78,70)):
        a=[(cx+(x-cx)*(.45+.55*u),sy+(y-sy)*u) for x,y in e]; ln(a,1.9,f)
    for x,y in e: ln([(x,y),(x-sw*.8,y+2.6)],.8,210)
    # lenco, rosto, bigode, chapeu
    fw=2.5*sin(ph*2); po([(cx-3,sy+1),(cx-15,sy-1+fw),(cx-13,sy+4+fw*.6),(cx-3,sy+4)],215); po([(cx-7,sy-2),(cx+8,sy-2),(cx+3,sy+6),(cx-4,sy+5)],240)
    hx,hh=cx+1,sy-8; el(hx,hh,7.2,7.6,205); el(hx+7.2,hh+1,2.4,2,205); el(hx-3,hh+.6,1.7,2.3,110)
    el(hx+3.8,hh-1,1.1,1.7,18)
    po([(hx+7.5,hh+2.6),(hx+9.6,hh+6+.4*sw),(hx+3,hh+5),(hx-2.5,hh+7.4+.5*sw),(hx+1,hh+3)],20)
    po([(hx-7,hh-5),(hx-6,hh-15),(hx-1,hh-13),(hx+4,hh-15.5),(hx+7.5,hh-5)],230); po([(hx-7.2,hh-8.4),(hx+7,hh-8.4),(hx+7.6,hh-5),(hx-7.2,hh-5)],70)
    ln([(hx-17,hh-6.5),(hx-9,hh-3.8),(hx+9,hh-3.8),(hx+17,hh-7)],2.6,255); po([(hx-2,hh-6.6),(hx+.2,hh-10.4),(hx+2.4,hh-6.6)],255)
    if kind == 3:
        po([(hx-7,hh-13),(hx-5.6,hh-16.6),(hx-1,hh-14.6),(hx+4,hh-17),(hx+6,hh-13)],255); ln([(hx-16,hh-8),(hx-9,hh-5.6)],1.8,255); ln([(hx+9,hh-5.6),(hx+16,hh-8.4)],1.8,255); ln([(cx-8,sy+1),(cx+7,sy+1)],4.4,235); ln([(cx-8,sy+1),(cx-9,sy+13+sw)],3.4,235)
    if kind == 2:
        ux,uy=cx+9,sy-17; d.pieslice([(ux-25)*K,(uy-11)*K,(ux+25)*K,(uy+15)*K],180,360,fill=190)
        for k in (-1,1): d.pieslice([(ux+k*8-8.4)*K,(uy-11)*K,(ux+k*8+8.4)*K,(uy+15)*K],180,360,fill=235 if k < 0 else 150)
        for k in range(4): d.pieslice([(ux-25+k*12.5)*K,(uy)*K,(ux-12.5+k*12.5)*K,(uy+5)*K],180,360,fill=0)
        ln([(ux+4,uy-11),(ux+4,uy-14)],1.4,255)
    return np.asarray(im.resize((240,240),Image.BOX),np.float32)/255
def tatu(ph, roll):                                                      # armadillo, 48x24, feet on row 21
    K=6; im=Image.new('L',(48*K,24*K)); d=ImageDraw.Draw(im); tx,by=22,21
    def el(x,y,a,b,f): d.ellipse([(x-a)*K,(y-b)*K,(x+a)*K,(y+b)*K],fill=f)
    def ln(q,w,f): d.line([(a*K,b*K) for a,b in q],fill=f,width=max(1,int(w*K)),joint='curve')
    if roll:
        y=by-8; el(tx,y,7.6,7.6,190)
        for k in range(5): u=ph+k*tau/5; ln([(tx+cos(u)*2,y+sin(u)*2),(tx+cos(u+.5)*7,y+sin(u+.5)*7)],1.1,50)
    else:
        y=by-7-abs(sin(ph))*1.2
        for k,o in ((-6,0),(-3,pi),(4,pi),(7,0)): ln([(tx+k,y+3),(tx+k+2.2*sin(ph+o),by-1)],2,150)
        ln([(tx-9,y+2),(tx-15,y+3),(tx-19,y+1+sin(ph))],1.8,170); el(tx+13,y+1.2,4,3,215); d.polygon([(a*K,b*K) for a,b in ((tx+14,y-1),(tx+21,y+3),(tx+14,y+4))],fill=215); el(tx+11,y-3,1.7,2.8,235); el(tx+14.4,y+.2,.9,.9,18)
        d.pieslice([(tx-11)*K,(y-9)*K,(tx+11)*K,(y+11)*K],180,360,fill=200)
        for k in (-6,-2.5,1,4.5): ln([(tx+k,y-8+abs(k)*.45),(tx+k*1.25,y+.6)],1.1,50)
        ln([(tx-10.5,y+1),(tx+10.5,y+1)],1.4,240)
    return np.round(np.asarray(im.resize((48,24),Image.BOX),np.float32)/255*14)
def words(name, v, bits):
    """packs values (low bits first) into uint32 words"""
    v = np.asarray(v, np.uint32).ravel(); n = 32 // bits; v = np.concatenate([v, np.zeros(-len(v) % n, np.uint32)]).reshape(-1, n)
    w = np.zeros(len(v), np.uint32)
    for i in range(n): w |= v[:, i] << np.uint32(i * bits)
    OUT.append(f'static const uint32_t {name}[] PROGMEM = {{\n' + '\n'.join(','.join(hex(x) for x in w[i:i+16]) + ',' for i in range(0, len(w), 16)) + '\n};\n'); print(name, len(w) * 4, 'bytes')
OUT = ['// Generated by tools/mkscenes.py: original art of the Ranger and Convoy faces.\n#pragma once\n']
def font(name, chars, cw, ch, w, h, st, rnd=False, glow=0, wide=0):
    r = []
    for c in chars:
        if c == '-': m = np.zeros((240, 240), np.float32); y = 120; m[y-1:y+1, int(120-w/2+1):int(120+w/2)] = 1
        else: m = text(c, 120 + (wide if c == ':' else 0), 120 - ch/2 + (ch - h)/2, w, h, st, 0, rnd)
        if glow: m = np.clip(blur(m, glow)*.55 + m, 0, 1)
        r.append(np.round(m[120-ch//2:120-ch//2+ch, 120-cw//2:120-cw//2+cw] * 15))
    OUT.append(f'#define {name}_W {cw}\n#define {name}_H {ch}\n'); words(name, r, 4)
AZ = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-°'
# ---------- Ranger: case (8 bits, 255 = screen), fixed screen lines and labels (4 bits), looping animation (runs)
def finish(c):
    L = Lay(c); DK = (50, 44, 30)
    for k in range(7): q = pi*k/6; L.line([(42+cos(q)*16, 24-sin(q)*11), (42+cos(q)*19, 24-sin(q)*13)], DK, .7)
    L.rect(19, 22.6, 65, 24.4, (80, 44, 26)); L.ell(220, 141, 15, 15, (52, 38, 28))
    for k in range(18): q = k*tau/18; L.line([(220+cos(q)*12.5, 141+sin(q)*12.5), (220+cos(q)*15, 141+sin(q)*15)], (28, 28, 22), 1.3)
    L.ell(219.6, 140.4, 10.5, 10.5, (226, 206, 160)); L.ell(220, 141, 9.4, 9.4, (196, 174, 128))
    for i, x in enumerate((30, 86, 142)):
        on = i == 1; rr(L, x+1.5, 215.5, x+36.5, 227 if on else 226, 3, (140, 226, 130) if on else (226, 214, 180)); rr(L, x+3, 216.5, x+35, 219, 1.5, (214, 255, 200) if on else (250, 242, 216))
    b = text('DAY', 49, 218.6, 4, 5.6, 1.2, 1.9) + text('TIME', 105, 219, 4, 5.6, 1.2, 1.9) + text('SKY', 161, 218.6, 4, 5.6, 1.2, 1.9)
    return over(L.out(), b, (30, 36, 22))
CS = finish(case())
im = Image.fromarray(np.clip(CS, 0, 255).astype('u1')); k = np.asarray(im).copy(); k[SM > .5] = k[5, 100]
q = Image.fromarray(k).quantize(250, dither=0); pal = np.array(q.getpalette()[:750] + [0]*18, np.uint32).reshape(-1, 3)[:256]; ix = np.asarray(q).copy(); ix[SM > .5] = 255
words('CASE', ix, 8); words('CASE_PAL', pal[:, 0] | pal[:, 1] << 8 | pal[:, 2] << 16, 32)
lab = sum(text(s, x, 40, 4.6, 7, 1.4, 2.3) for s, x in (('DAY', 32), ('SKY', 68), ('TIME', 105), ('SUN', 141), ('TUNE', 175)))
lab = lab*.9 + blur(lab, 2)*.35 + text('SEC', 22, 188, 5, 8, 1.6, 2.6, False, 'l')*.8 + (np.abs(Y-180) < .6)*(X > 22)*(X < 100)*.6
lab = lab + (np.abs(Y-51) < .6)*((X < 91) | (X > 119))*.6*(X > 19)*(X < 191) + ((np.abs(X-91) < .6) | (np.abs(X-119) < .6))*(Y > 44)*(Y <= 51)*.6
lab = lab + ((X >= 48) & (X <= 190) & ((np.abs(Y-187) < .6) | (np.abs(Y-197) < .6)) | ((X == 48) | (X == 190)) & (Y >= 187) & (Y <= 197))*.7
words('LABELS', np.round(np.clip(lab[32:208, 8:200], 0, 1)*15), 4)             # x 8..199, y 32..207
font('RBIG', '0123456789:', 48, 64, 28, 42, 5.4, glow=4); font('RMID', '0123456789-°', 16, 24, 10, 15, 2.4); font('RSM', AZ, 16, 16, 5.6, 9, 1.7)
AX, AY, AW, AH, AN = 48, 96, 56, 84, 12                                # 4 variants x 12 steps, 100 ms each
runs, off, fr = [], [], []
for f in range(AN*4):
    m = np.round(ranger(f%AN*tau/AN, f//AN)[AY:AY+AH, AX:AX+AW]*14).astype(int); fr.append(m); off.append(len(runs))
    for row in m:
        x = 0
        while x < AW:
            n = 1
            while x+n < AW and n < 16 and row[x+n] == row[x]: n += 1
            runs.append(row[x] << 4 | n-1); x += n
OUT.append(f'#define ANIM_X {AX}\n#define ANIM_Y {AY}\n#define ANIM_W {AW}\n#define ANIM_H {AH}\n#define ANIM_N {AN}\n')
words('ANIM', runs, 8); words('ANIM_OFF', off, 32); words('TATU', [tatu(i*tau/6, 0) for i in range(6)] + [tatu(i*tau/20, 1) for i in range(4)], 4)
# ---------- Convoy: an armoured estate car rendered in 3D (tools/render_wagon.py -> tools/wagon/*.png), 4 frames per
# wheel period, and two distant vehicles kept as silhouettes
import os
WAG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wagon')
def shot(n, w, h):
    a = np.asarray(Image.open(os.path.join(WAG, n+'.png')).convert('RGBA'), np.float32)/255; k = a.shape[0]//h
    a[..., :3] = np.where(a[..., :3] <= .04045, a[..., :3]/12.92, ((a[..., :3]+.055)/1.055)**2.4); a[..., :3] *= a[..., 3:]
    a = a.reshape(h, k, w, k, 4).mean((1, 3)); al = a[..., 3:]; c = a[..., :3]/np.maximum(al, 1e-4); c = np.where(c <= .0031308, c*12.92, 1.055*np.clip(c, 0, 1)**(1/2.4)-.055)
    l = c @ [.3, .59, .11]; b = np.pad(l, 1, 'edge'); soft = (b[:-2, 1:-1]+b[2:, 1:-1]+b[1:-1, :-2]+b[1:-1, 2:])/4; c = np.clip(c+(l-soft)[..., None]*.45, 0, 1)      # crisper at this size
    return c*255, al[..., 0]
cars = [shot(f'wagon_{i}', 176, 104) for i in range(4)]; lampm = [(c.min(-1) > 205) & (a > .45) for c, a in cars]; solid = [a > .45 for _, a in cars]
px = np.concatenate([c[m & ~q] for (c, _), m, q in zip(cars, solid, lampm)]); qq = Image.fromarray(px.astype('u1')[None]).quantize(14, method=Image.MEDIANCUT, kmeans=6, dither=0); P14 = np.array(qq.getpalette()[:42], np.float32).reshape(-1, 3)
BAY = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]])/16-.47; idx = []
for (c, _), m, q in zip(cars, solid, lampm):
    d = ((c+np.tile(BAY, (26, 44))[..., None]*13)[..., None, :]-P14); idx.append(np.where(m, np.where(q, 15, (d**2).sum(-1).argmin(-1)+1), 0))
words('S_CAR', np.concatenate(idx), 4)
ys, xs = np.nonzero(lampm[0]); print('lamps', sorted({(int(x)//6*6, int(y)//6*6) for x, y in zip(xs, ys)}), 'bottom', np.nonzero(solid[0].any(1))[0].max())
for k in (0, 1): words(f'S_FAR{k}', (shot(f'far_{k}', 56, 36)[1] > .4).astype(int), 4)
p = P14.astype(np.uint32); words('S_PAL', np.concatenate([[0], p[:, 0] | p[:, 1] << 8 | p[:, 2] << 16, [0xffffff]]), 32)
font('CBIG', '0123456789:', 56, 64, 34, 50, 10)
open(sys.argv[1], 'w', newline='\n').write(''.join(OUT))
