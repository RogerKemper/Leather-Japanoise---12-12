// Hostile-input fuzz: random params (incl. NaN/inf/out of range), block sizes 1..20000, live input, resets.
#include "../src/alm_engine.hpp"
#include <cstdio>
#include <chrono>
using namespace alm;
int main(){
  Rng r; r.seed(7); long bad=0, blocks=0; double mx=0;
  for(int run=0; run<60; ++run){
    Engine e; double fs = (run%3==0)?48000.0:(run%3==1?44100.0:96000.0); e.prepare(fs, run+1);
    std::vector<float> in(20000), out(20000);
    for(int step=0; step<120; ++step){
      auto rnd=[&](double lo,double hi)->double{ double u=r.uniform(); if(u<0.03) return std::nan(""); if(u<0.05) return (double)INFINITY; if(u<0.07) return -(double)INFINITY;
        if(u<0.15) return lo-(hi-lo)*3; if(u<0.2) return hi+(hi-lo)*3; return r.uniform(lo,hi);};
#define ALM_X(id,lo,hi,df,lg) if(r.uniform()<0.3) e.p.id=rnd(lo,hi);
      ALM_PARAMS(ALM_X)
#undef ALM_X
      if(r.uniform()<0.2) e.p.master=rnd(0,1);
      if(r.uniform()<0.2) e.p.noise_mode=(int)r.uniform(-2,9);
      if(r.uniform()<0.1) e.p.oversample=r.coin();
      if(r.uniform()<0.2) e.p.mode=r.coin()?1:0;
      if(r.uniform()<0.3) e.p.fx_in=rnd(0,8);
      if(r.uniform()<0.3) e.p.fx_wet=rnd(0,1); if(r.uniform()<0.3) e.p.eq_mode=(int)r.uniform(-2,6);
      // push hot: occasionally max everything harsh
      if(r.uniform()<0.15){ e.p.hsh_mix=1; e.p.hsh_gain=1; e.p.hsh_fb=1; e.p.hsh_gate=1; e.p.hsh_crumb=1; e.p.drive=3; e.p.feedback=0.95; e.p.scr_mix=1; e.p.scr_fb=1; e.p.gen_level=1; e.p.metal_level=1; e.p.in_level=1; e.p.out_db=24; e.p.fw_mix=1; e.p.fw_fuzz=1; e.p.fw_pedal=1; e.p.bm_mix=1; e.p.bm_sustain=1; e.p.hm_mix=1; e.p.hm_dist=1; e.p.hm_low=1; e.p.hm_high=1; e.p.hm_level=1; e.p.rt_mix=1; e.p.rt_dist=1; e.p.ana_amt=1; e.p.ct_mix=1; e.p.ct_decim=64; e.p.ct_bits=2; e.p.ana_sag=1; e.p.ana_warm=1; e.p.ana_soft=1; e.p.rt_clip=1; e.p.wl_mix=1; e.p.wl_drive=1; e.p.wl_low=1; e.p.wl_high=1; e.p.eq_16k=12; e.p.eq_31=12; e.p.metal_scrape=1; e.p.metal_hit=1; }
      int n = (r.uniform()<0.3)? (1+int(r.uniform()*8)) : (r.uniform()<0.2? 20000 : 1+int(r.uniform()*3000));
      bool useIn = r.coin(); for(int i=0;i<n;i++) in[i]=useIn? (float)r.uniform(-4,4):0.f;
      if(r.uniform()<0.03) in[0]=NAN;
      if(r.uniform()<0.05) e.requestReset();
      e.process(useIn?in.data():nullptr, out.data(), n); ++blocks;
      for(int i=0;i<n;i++){ float v=out[i]; if(!std::isfinite(v)||std::fabs(v)>(e.p.mode==1?5.0f:1.0001f)){ if(bad<5) printf("BAD run %d step %d n %d i %d v %g\n",run,step,n,i,v); ++bad; } mx=std::max(mx,(double)std::fabs(v)); }
    }
  }
  printf("blocks %ld, bad samples %ld, max |out| %.4f\n",blocks,bad,mx); return bad?1:0; }
