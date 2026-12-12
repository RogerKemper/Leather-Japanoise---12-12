import cmp,numpy as np,sys
def bands(x,fs=44100):
    X=np.abs(np.fft.rfft(x*np.hanning(len(x))))**2;f=np.fft.rfftfreq(len(x),1/fs);e=[]
    for lo in [30,60,125,250,500,1000,2000,4000,8000,16000]:
        m=(f>=lo)&(f<lo*2);e.append(10*np.log10(X[m].sum()+1e-20))
    return np.array(e)
def run(name,sec=12,**kw):
    cmp_det=False
    a=cmp.py(sec=sec,det=False,**kw);b=cmp.cpp(sec=sec,det=False,**{k:v for k,v in kw.items() if k!="noise_mode"},**({"noise_mode":kw["noise_mode"]} if "noise_mode" in kw else {}))
    n=min(len(a),len(b));a=a[:n];b=b[:n]
    ra,rb=a.std(),b.std();ba,bb=bands(a),bands(b);
    # band energy normalised to total so seeds/length cancel; compare shapes
    d=ba-bb
    print("%-26s rms py %.3f cpp %.3f (%+.2f dB) | band diff max %.1f dB mean|.| %.1f dB"%(name,ra,rb,20*np.log10((rb+1e-12)/(ra+1e-12)),np.abs(d).max(),np.abs(d).mean()))
if __name__=="__main__":
    for nm in ["brown","pink","white","blue","violet","grey"]: run("noise "+nm,sec=8,noise_mix=.7,noise_mode=nm)
    run("generator",gen_level=.8,gen_freq=180,gen_inst=.6,gen_fb=.5,gen_clock=40)
    run("generator random clock",gen_level=.8,gen_clock=30,clk_random=.8,gen_inst=.3)
    run("env+S&H",clk_env=1,clk_random=.8,clk_rate=5,clk_cut=.8,noise_mix=.5)
    run("metal hits",metal_level=.8,metal_hit=.6,metal_size=.5)
    run("metal scrape",metal_level=.8,metal_scrape=.8,metal_damp=.3)
    run("tape wobble+hiss",tape_wobble=.7,tape_hiss=.8,noise_mix=.3)
    run("harsh gate",hsh_mix=1,hsh_gate=1,hsh_rate=8,hsh_duty=.5,hsh_fb=0,noise_mix=.4)
    run("harsh crumble",hsh_mix=1,hsh_crumb=.8,hsh_crate=300,hsh_fb=0,noise_mix=.4)
    run("harsh full noise",hsh_mix=1,hsh_fb=.4,hsh_gate=.7,hsh_crumb=.5,hsh_bass=.5,hsh_lofi=.4,hsh_split=.4,noise_mix=.6)
