import os; WORK=os.environ.get('MARQUEE_WORK','.')      # holds ref/<piano>/ with the recordings, and an/ for the results
import os
os.environ["OPENBLAS_NUM_THREADS"]="1"
import numpy as np, subprocess, re, os, sys, pickle
from scipy.signal import firwin, fftconvolve
from concurrent.futures import ProcessPoolExecutor
os.environ['OMP_NUM_THREADS']='1'
SR=48000
def load(p, T=9.0):
    r=subprocess.run(['ffmpeg','-v','error','-i',p,'-t',str(T+1),'-ac','2','-ar',str(SR),'-f','f32le','-'],capture_output=True).stdout
    return np.frombuffer(r,np.float32).reshape(-1,2).astype(np.float64)
def onset(x):
    m=np.abs(x).max(1); w=48; e=np.sqrt(np.convolve(m**2,np.ones(w)/w,'same')); pk=e[:SR].max(); 
    i=int(np.argmax(e>pk*0.03)); return max(0,i-24)
def clean(x):
    from scipy.signal import butter,sosfiltfilt
    return sosfiltfilt(butter(2,25,'hp',fs=SR,output='sos'),x,axis=0)
def peaks(x,key):
    N=1<<18; n=min(len(x),int(SR*1.6)); w=np.hanning(n); S=sum(np.abs(np.fft.rfft(x[:n,c]*w,N))**2 for c in (0,1))**.5; hz=SR/N
    nom=440*2**((key-69)/12); B=np.exp(np.interp(key,[21,33,45,57,69,81,93,108],np.log([3e-4,1e-4,1.2e-4,3e-4,7e-4,2e-3,5e-3,1.5e-2]))); f0=nom
    top=min(110,int(17500/nom)); LS=np.log(S+1e-7*S.max()); LS=np.maximum(LS,np.maximum(np.roll(LS,1),np.roll(LS,-1))); best=(-1e9,)
    span=130 if key>=100 else 45 if key>=90 else 30; K=np.arange(1,max(2,min(top,24 if key<50 else 12))+1); wt=1/np.sqrt(K)
    for b in B*np.geomspace(1/4,4,49):
        for c in np.arange(-span,span+.1,0.5 if key>50 else 1):
            f=K*nom*2**(c/1200)*np.sqrt(1+b*K*K); i=(f/hz).astype(int); g=i<len(LS)-2; v=(LS[i[g]]*wt[g]).sum()/wt[g].sum()
            if v>best[0]: best=(v,nom*2**(c/1200),b)
    f0,B=best[1:]
    for turn in range(4):
        ks=[];fs=[]
        for k in range(1,top+1):
            fp=k*f0*np.sqrt(1+B*k*k)
            if fp>18500: break
            r=min(max(0.004*fp,1.0),0.3*nom); a=max(1,int((fp-r)/hz));b=int((fp+r)/hz)+2; seg=S[a:b]
            i=a+int(np.argmax(seg)); ref=np.median(S[max(0,int((fp-0.5*nom)/hz)):int((fp+0.5*nom)/hz)])
            if S[i]>4*ref and a<i<b-1:
                y0,y1,y2=np.log(S[i-1:i+2]+1e-20); ks.append(k);fs.append((i+0.5*(y0-y2)/(y0-2*y1+y2))*hz)
        if len(ks)<4: break
        Kf=np.array(ks,float);F=np.array(fs); q=np.polyfit(Kf**2,(F/Kf)**2,1); g=np.abs(F/(Kf*np.sqrt(np.maximum(1e-9,q[1]+q[0]*Kf*Kf)))-1)<0.0025
        if g.sum()>=4: q=np.polyfit(Kf[g]**2,(F[g]/Kf[g])**2,1)
        if q[1]>0 and B/4<q[0]/q[1]<B*4 and abs(np.sqrt(q[1])/f0-1)<0.006: f0,B=np.sqrt(q[1]),q[0]/q[1]
    return f0,B,dict(zip(ks,fs)),top
def esprit(Y,order):   # Y: decimated complex, (n,ch)
    n=len(Y);L=n//2; H=np.concatenate([np.lib.stride_tricks.sliding_window_view(Y[:,c],L).T for c in range(Y.shape[1])],1)
    U,s,_=np.linalg.svd(H@H.conj().T); U=U[:,:order]; return np.linalg.eigvals(np.linalg.lstsq(U[:-1],U[1:],rcond=None)[0])
def poles(x,key):
    f0,B,found,top=peaks(x,key); out=[]; t=np.arange(len(x))/SR
    bw=min(0.42*f0,60.); dec=int(SR/(bw*4)); nt=int(SR/bw*1.6)|1; h=firwin(nt,bw*0.8,fs=SR)
    for k in range(1,top+1):
        f=found.get(k,k*f0*np.sqrt(1+B*k*k))
        if f>18500: break
        T=min(len(x)/SR,max(0.35,min(6.0,3.5*(300/max(f,60))**0.35))); n=int(T*SR)
        c=np.exp(-2j*np.pi*f*t[:n]); Y=np.stack([fftconvolve(x[:n,q]*c,h,'valid')[::dec] for q in (0,1)],1)
        if len(Y)<24: 
            out.append((k,f,6.9/0.15)); continue
        Y=Y[:260]; best=[]
        for order in (((3,) if k<=10 and key>40 else (2,)) if k<=40 else (1,)):
            z=esprit(Y,order); fr=np.angle(z)*SR/dec/2/np.pi; d=-np.log(np.abs(z)+1e-12)*SR/dec
            for a,b in zip(fr,d):
                if abs(a)<max(1.5,0.005*f) and 0.12<b<90: best.append((k,f+a,b))
        if not best: best=[(k,f,float(np.interp(np.log(f),np.log([50,500,2000,8000]),[0.6,1.5,4,14])))]
        out+=best
    return f0,B,out
def basis(P,n):
    t=np.arange(n)/SR; A=np.empty((n,2*len(P)),np.float32); at=1-np.exp(-t/0.0006)
    for i,(k,f,d) in enumerate(P): e=np.exp(-d*t)*at; A[:,2*i]=e*np.cos(2*np.pi*f*t); A[:,2*i+1]=e*np.sin(2*np.pi*f*t)
    return A
def solve(x,P,T,reg=1e-3):
    n=min(len(x),int(T*SR)); G=0;R=0
    A=basis(P,n); G=(A.T@A).astype(np.float64); R=(A.T@x[:n].astype(np.float32)).astype(np.float64)
    G[np.diag_indices(len(G))]+=reg*np.diag(G)+1e-9; return np.linalg.solve(G,R),A,n
BANDS=np.geomspace(40,16000,17)
def noise(res):
    w=960;hop=480; W=np.hanning(w); out=np.zeros((16,40))
    for c in (0,1):
        for j in range(40):
            s=res[max(0,j*hop-w//2):,c][:w]
            if len(s)<w: break
            S=np.abs(np.fft.rfft(s*W,4096))**2; f=np.fft.rfftfreq(4096,1/SR)
            for b in range(16): out[b,j]+=S[(f>=BANDS[b])&(f<BANDS[b+1])].sum()/4096/ (W**2).sum()   # mean power
    ps=[]
    for b in range(16):
        e=out[b]; fl=np.median(e[30:]); q=np.maximum(e-fl,1e-14); pk=int(np.argmax(q[:6])); a=q[pk]; j=pk
        while j<30 and q[j]>a*10**-1.5: j+=1
        ps.append((np.sqrt(a),max(6.9/ (max(1,j-pk)*0.01/ (1.5/6)) ,2.0)))
    return ps
def split(x,r,f0):
    f=np.fft.rfftfreq(len(x),1/SR); g=f>0.7*f0; return 10*np.log10((np.abs(np.fft.rfft(x,axis=0))[g]**2).sum()/(np.abs(np.fft.rfft(r,axis=0))[g]**2).sum())
def note(job):
    key,files=job; ref=files[-2] if len(files)>2 else files[-1]; x=clean(load(ref)); x=x[onset(x):]; 
    f0,B,P=poles(x,key); T=min(2.5,len(x)/SR)
    if key>84: T=min(T,1.2)
    C,A,n=solve(x,P,T); en=(C[0::2]**2+C[1::2]**2).sum(1); keep=np.argsort(-en)[:120]; keep=[i for i in keep if en[i]>en.max()*1e-9]; P=[P[i] for i in sorted(keep)]
    C,A,n=solve(x,P,T); res=x[:n]-A@C; nz=noise(res); snr=split(x[:n],res,f0)
    K=max(p[0] for p in P); layers=[]
    for f in files:
        y=clean(load(f,3.0));y=y[onset(y):]; Cy,Ay,m=solve(y,P,min(1.0,T)); a=np.zeros(K+1)
        rec=(Ay[:int(.4*SR)][:,:])
        for i,p in enumerate(P): 
            pass
        # energy of each partial over the first 0.4 s
        t=np.arange(int(min(.4*SR,m)))
        for k in range(1,K+1):
            ii=[i for i,p in enumerate(P) if p[0]==k]
            if ii: cols=[c for i in ii for c in (2*i,2*i+1)]; a[k]=np.sqrt(((Ay[:len(t)][:,cols]@Cy[cols])**2).mean())
        layers.append((a,np.sqrt((y[:SR//2]**2).mean()),noise(y[:m]-Ay@Cy)))
    return dict(key=key,f0=f0,B=B,P=P,C=C,noise=nz,layers=layers,snr=snr)
N={n:i for i,n in enumerate(['C','Cs','D','Ds','E','F','Fs','G','Gs','A','As','B'])}
def midi(s,off): m=re.match(r'([A-G]s?)(-?\d)',s); return N[m[1]]+12*(int(m[2])+1)+off
def jobs(which):
    d={}
    for f in sorted(os.listdir(WORK+'/ref/'+which)):
        p=f'{WORK}/ref/{which}/{f}'
        if which=='c5': m=re.match(r'(.*)v(\d+)\.flac',f); k=midi(m[1],0);v=int(m[2])
        elif which=='st': m=re.match(r'JHPiano_Sus_Close_([A-G]s?-?\d)_vl(\d)',f); k=midi(m[1],0);v=int(m[2])
        elif which=='ka': m=re.match(r'GPiano_sus_([A-G]s?-?\d)_v(\d)',f); k=midi(m[1],12);v=int(m[2])
        else: m=re.match(r'Player_vl(\d)_rr1_([A-G]s?-?\d)',f); k=midi(m[2],12);v=int(m[1])
        d.setdefault(k,{})[v]=p
    return [(k,[d[k][v] for v in sorted(d[k])]) for k in sorted(d)]
if __name__=='__main__':
    w=sys.argv[1]; J=jobs(w)
    if len(sys.argv)>2: J=[j for j in J if j[0] in map(int,sys.argv[2].split(','))]
    with ProcessPoolExecutor(4) as e: R=list(e.map(note,J))
    for r in R: print(w,r['key'],'f0 %.2f (%.1f c) B %.1e poles %d snr %.1f lev'%(r['f0'],1200*np.log2(r['f0']/(440*2**((r['key']-69)/12))),r['B'],len(r['P']),r['snr']),' '.join('%.1f'%(20*np.log10(l[1])) for l in r['layers']))
    pickle.dump(R,open(f'{WORK}/an/{w}{"_t" if len(sys.argv)>2 else ""}.pkl','wb'))
