import sys,types,random,subprocess,numpy as np
sys.modules['sounddevice']=types.ModuleType('sounddevice'); sys.path.insert(0,'/home/claude')
import ALM_DSP_5_4 as A
import json
SPEC=json.load(open('/home/claude/vst/ALM_plugin_spec.json'))
DEF={p['id']:p['default'] for p in SPEC['parameters']}
ZERO0=dict(noise_mix=0,gen_level=0,metal_level=0,in_level=0,hsh_mix=0,scr_mix=0,tape_wobble=0,tape_sat=0,tape_hiss=0,clk_env=0,clk_cut=0)
ZERO=dict(DEF);ZERO.update(ZERO0)
def py(sec=3,det=True,blk=512,noise_mode="brown",state=None,**kw):
    random.seed(SEED);np.random.seed(SEED);m=A.LeatherSoundModuleCMD()
    for k,v in {**ZERO,**kw}.items():
        if k in("tension","stress","fatigue","mood","elasticity"): m.leather_state[k]=v
        elif k in("drive","noise_slope","master"): setattr(m,k,v)
        else: m.leather_params[k]=v
    m.noise_mode=noise_mode
    if det: np.random.uniform=lambda *a,**k:0.0
    o=np.zeros((blk,2),np.float32);r=[]
    for i in range(int(sec*44100)//blk): m.audio_callback(o,blk,None,None); r.append(o[:,0].copy())
    return np.concatenate(r)
SEED=1
MODE={"brown":0,"pink":1,"white":2,"blue":3,"violet":4,"grey":5}
def cpp(sec=3,det=True,blk=512,noise_mode="brown",**kw):
    d=dict(ZERO);d.update(kw);a=["./build/alm_render","--sec",str(sec),"--blk",str(blk),"--out","./build/c.f32","--seed",str(SEED)]+(["--det"] if det else [])
    a+=["noise_mode=%d"%MODE[noise_mode]]+["%s=%s"%(k,v) for k,v in d.items()]
    subprocess.check_call(a); return np.fromfile("./build/c.f32",np.float32)
if __name__=="__main__":
    tests={"default (no noise)":{}, "high drive+cavity":dict(drive=2.5,cavity_size=0.9,feedback=0.8,stress=0.7,fatigue=0.5,tension=0.9),
      "mood/creep/tex":dict(mood=0.8,creep=0.9,texture_wave=1.8,asymmetry=0.9,filter_cut=0.7),"oversample off":None}
    for name,kw in tests.items():
        if kw is None: continue
        a=py(**kw);b=cpp(**kw);n=min(len(a),len(b));d=np.abs(a[:n-155]-b[155:n]).max()
        print("%-22s max|diff| %.2e  (peak %.3f)"%(name,d,np.abs(a).max()))
