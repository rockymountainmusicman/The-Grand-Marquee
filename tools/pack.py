# Packs the measurements into Source/dsp/Measured.h
import os; WORK=os.environ.get('MARQUEE_WORK','.')      # holds ref/<piano>/ with the recordings, and an/ for the results
import pickle,numpy as np,sys
U8=lambda v:int(np.clip(round(v),0,255))
db=lambda a:U8((20*np.log10(a+1e-9)+110)/0.45)
rate=lambda d:U8(np.log(np.clip(d,.1,100)/.1)/np.log(1000)*255)
C5=pickle.load(open(WORK+'/an/c5.pkl','rb'))
lk=np.array([r['key'] for r in C5]); lv=np.array([[20*np.log10(l[1]) for l in r['layers']] for r in C5])
level=np.polyfit(lk,lv[:,2],3)     # one smooth loudness from key to key, for every piano
def pack(w,touch):
    R=pickle.load(open(f'{WORK}/an/{w}.pkl','rb')); out=bytearray(); seen={}
    good=[r for r in R if r['snr']>1.5 and not (r['snr']<3 and r['key']>86) and r['key']<=106 and len(r['P'])>=3 and len(r['layers'])==len(touch)]
    out+=bytes([len(good),len(touch)])+bytes(U8(t*255) for t in touch)
    for r in good:
        ref=max(len(touch)-2,0) if len(touch)>2 else len(touch)-1; P=r['P'];C=r['C']; g=10**(np.polyval(level,r['key'])/20)/r['layers'][ref][1]; K=max(p[0] for p in P)
        out+=bytes([r['key'],len(P),K])
        base=np.median([p[1]/(p[0]*np.sqrt(1+r['B']*p[0]**2)) for p in P if p[0]<=6]) if len(P)>5 else r['f0']
        for i,(k,f,d) in enumerate(P):
            c=int(np.clip(round(12000*np.log2(f/(k*base))),-32000,32000))&0xffff; z=C[2*i]-1j*C[2*i+1]      # z*exp(jwt): real part is the sound
            out+=bytes([k,c&255,c>>8,rate(d),db(abs(z[0])*g),U8((np.angle(z[0])%(2*np.pi))/2/np.pi*255),db(abs(z[1])*g),U8((np.angle(z[1])%(2*np.pi))/2/np.pi*255)])
        A=[np.array(l[0])/l[1] for l in r['layers']]
        for a in A:
            q=20*np.log10((a+1e-7)/(A[ref]+1e-7)); 
            for k in range(1,K+1): out.append(U8(np.clip(q[k],-50,50)*2.5+128))
        for b in range(16): out+=bytes([db(r['noise'][b][0]*g),rate(r['noise'][b][1])])
    return bytes(out),len(good)
S='#pragma once\n\n// Made by tools/pack.py. What was measured on four real pianos: no sound, only how each string rings. For every measured key: its\n// partials (pitch, time to die, strength and phase on the left and right), how they change with touch, and the knock of the hammer.\n//   yamaha    Yamaha C5, from Salamander Grand Piano V3 by Alexander Holm (CC BY 3.0)\n//   steinway  Steinway B; kawai: Kawai grand; upright: Knight upright. All from the Versilian Community Sample Library (CC0)\nnamespace marquee { namespace measured\n{\n'
for w,n,t in (('c5','yamaha',(.30,.44,.66,.92)),('st','steinway',(.42,.66,.92)),('ka','kawai',(.25,.45,.68,.92)),('kn','upright',(.45,.85))):
    try: b,g=pack(w,t)
    except FileNotFoundError: print('no',w); continue
    print(n,g,'notes',len(b),'bytes'); S+=f'inline constexpr unsigned char {n}[] = {{\n'+'\n'.join(','.join(map(str,b[i:i+48]))+',' for i in range(0,len(b),48))+'\n};\n'
open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','Source','dsp','Measured.h'),'w').write(S+'} }\n')
