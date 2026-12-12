#include "../src/alm_engine.hpp"
#include <cstdio>
#include <functional>
using namespace alm;
static int fails=0; static void ok(bool c,const char*m){printf("%s %s\n",c?"PASS":"FAIL",m); if(!c)++fails;}
static void base(Engine&e){ e.p.mode=1; e.p.filter_cut=0.99; e.p.drive=0.8; e.p.tension=0; e.p.stress=0; e.p.fatigue=0; e.p.mood=0; e.p.feedback=0; e.p.cavity_size=0; e.p.noise_mix=0; e.p.master=1; e.p.fx_in=1; e.p.fx_wet=1; e.p.hsh_mix=0; e.p.in_level=0; e.p.gen_level=0; e.p.metal_level=0; e.deterministic=true; }
static void pedals(Engine&e,double a=1){ e.p.rt_mix=a; e.p.rt_dist=0.9; e.p.wl_mix=a; e.p.wl_drive=0.8; e.p.hm_mix=a; e.p.bm_mix=a; e.p.fw_mix=a; }
static std::vector<float> run(Engine&e,const std::vector<float>&in,int blk){ std::vector<float> o(in.size()); for(size_t i=0;i<in.size();i+=blk){int m=(int)std::min<size_t>(blk,in.size()-i); e.process(in.data()+i,o.data()+i,m);} return o; }
static std::vector<float> sine(double fs,double f,double a,double s){ std::vector<float> v((size_t)(fs*s)); for(size_t i=0;i<v.size();i++) v[i]=(float)(a*sin(2*alm::kPi*f*i/fs)); return v; }
int main(){ { Engine e; base(e); pedals(e); e.prepare(48000,4); auto o=run(e,sine(48000,200,0.3,1),512); double a=0; for(size_t i=24000;i<o.size();i++) a+=o[i]*o[i]; printf("DBG rms %.4f\n",sqrt(a/24000)); Engine f; base(f); f.prepare(48000,4); auto q=run(f,sine(48000,200,0.3,1),512); a=0; for(size_t i=24000;i<q.size();i++) a+=q[i]*q[i]; printf("DBG clean rms %.4f\n",sqrt(a/24000)); }
 const double fs=48000;
 { // block-size independence
  auto in=sine(fs,300,0.3,2); std::vector<float> ref; double worst=0;
  for(int b:{64,333,512,1024}){ Engine e; base(e); pedals(e); e.prepare(fs,4); auto o=run(e,in,b); if(ref.empty()) ref=o; else for(size_t i=0;i<o.size();i++) worst=std::max(worst,(double)fabs(o[i]-ref[i])); }
  char m[100]; snprintf(m,100,"block-size independence with 5 pedals (worst diff %.2e)",worst); ok(worst<1e-4,m); }
 { // toggle click: Amount 0->1 mid stream, max sample step vs steady-state max step
  auto in=sine(fs,200,0.3,2); Engine e; base(e); e.p.rt_mix=0; e.p.wl_mix=0; e.prepare(fs,4); std::vector<float> o(in.size());
  for(size_t i=0;i<in.size();i+=256){ if(i>=48000){e.p.rt_mix=1;e.p.wl_mix=1;} e.process(in.data()+i,o.data()+i,256); }
  double st=0,sw=0; for(size_t i=1;i<o.size();i++){ double d=fabs(o[i]-o[i-1]); if(i>60000) st=std::max(st,d); else if(i>48000&&i<60000) sw=std::max(sw,d);} 
  { double a=0,b=0; for(size_t i=20000;i<40000;i++) a+=o[i]*o[i]; for(size_t i=80000;i<96000;i++) b+=o[i]*o[i]; printf("DBG toggle rms before %.3f after %.3f\n",sqrt(a/20000),sqrt(b/16000)); }
  char m[120]; snprintf(m,120,"switching on: max step %.3f during switch vs %.3f later (a hard click would be ~2)",sw,st); ok(sw<=std::max(1.0,st*1.5),m); }
 { // state leak: loud, then pedals off for a while, then on with silence -> silent
  Engine e; base(e); pedals(e); e.prepare(fs,4); run(e,sine(fs,200,0.9,1),512); pedals(e,0); run(e,std::vector<float>(48000,0.f),512); pedals(e,1);
  auto o=run(e,std::vector<float>(48000,0.f),512); double mx=0; for(float v:o) mx=std::max(mx,(double)fabs(v)); char m[100]; snprintf(m,100,"no state leaks out of a switched-off pedal (max %.2e)",mx); ok(mx<1e-6,m); }
 { // DC input: output decays
  Engine e; base(e); pedals(e); e.prepare(fs,4); auto o=run(e,std::vector<float>(96000,0.5f),512); double mx=0; for(size_t i=80000;i<o.size();i++) mx=std::max(mx,(double)fabs(o[i])); char m[100]; snprintf(m,100,"constant DC input: output settles (late max %.3f)",mx); ok(mx<0.2,m); }
 { // loud then silence: tail reaches exactly silence
  Engine e; base(e); pedals(e); e.prepare(fs,4); run(e,sine(fs,150,0.9,1),512); auto o=run(e,std::vector<float>(5*48000,0.f),512); double mx=0; for(size_t i=4*48000;i<o.size();i++) mx=std::max(mx,(double)fabs(o[i])); char m[100]; snprintf(m,100,"tail after loud input ends in silence (max %.2e)",mx); ok(mx==0.0,m); }
 { // sample-rate sweep, hot, with each new pedal alone and everything
  bool all=true; for(double r:{8000.,11025.,22050.,32000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}) for(int w=0;w<3;w++){ Engine e; base(e); if(w==0){e.p.rt_mix=1;e.p.rt_dist=1;} if(w==1){e.p.wl_mix=1;e.p.wl_drive=1;e.p.wl_split=1;} if(w==2){pedals(e);e.p.rt_dist=1;e.p.wl_split=0;}
    e.prepare(r,4); auto in=sine(r,r>20000?3000:800,1.0,0.5); for(auto&v:in) v*=4.f; auto o=run(e,in,(int)(r/100)); double mx=0; for(float v:o){ if(!std::isfinite(v)) all=false; mx=std::max(mx,(double)fabs(v)); } if(mx>1.0001){all=false; printf("  over %g w%d %.3f\n",r,w,mx);} }
  ok(all,"11 sample rates x (RAT, Wall, all): finite and <= 1 with a 4x overdriven input"); }
 { // extreme params including out-of-range and NaN directly
  bool all=true; for(double v:{ -5.0, 0.0, 1.0, 7.0, (double)NAN, (double)INFINITY}){ Engine e; base(e); e.p.rt_mix=1; e.p.rt_dist=v; e.p.rt_filter=v; e.p.rt_clip=v; e.p.rt_level=v; e.p.wl_mix=1; e.p.wl_drive=v; e.p.wl_low=v; e.p.wl_high=v; e.p.wl_split=v; e.p.wl_level=v; e.prepare(fs,4); auto o=run(e,sine(fs,200,0.5,0.5),300); for(float x:o) if(!std::isfinite(x)||fabs(x)>1.0001) all=false; }
  ok(all,"out-of-range / NaN / inf values on every new control: finite and <= 1"); }
 { // NaN in the audio input
  Engine e; base(e); pedals(e); e.prepare(fs,4); auto in=sine(fs,200,0.3,1); in[1000]=NAN; in[5000]=INFINITY; auto o=run(e,in,512); bool f=true; for(float x:o) if(!std::isfinite(x)) f=false; auto o2=run(e,sine(fs,200,0.3,1),512); double r=0; for(size_t i=24000;i<o2.size();i++) r+=o2[i]*o2[i]; ok(f&&r>1,"NaN/inf in the input: output stays finite and recovers"); }
 { // mono-sum symmetry: positive/negative polarity gives (nearly) mirrored output for symmetric clippers (RAT silicon, wall)
  Engine a,b; base(a); base(b); for(Engine* e:{&a,&b}){ e->p.rt_mix=1; e->p.rt_dist=0.8; e->p.wl_mix=1; } a.prepare(fs,4); b.prepare(fs,4); auto in=sine(fs,200,0.3,1); auto in2=in; for(auto&v:in2) v=-v; auto oa=run(a,in,512), ob=run(b,in2,512); double d=0; for(size_t i=24000;i<oa.size();i++) d=std::max(d,(double)fabs(oa[i]+ob[i])); char m[100]; snprintf(m,100,"polarity symmetry of RAT + Wall (max asymmetry %.2e)",d); ok(d<1e-3,m); }
 { // sample rate change while running (host changes rate): prepare again with pedals on
  Engine e; base(e); pedals(e); bool good=true; for(double r:{48000.,96000.,44100.,192000.,22050.,48000.}){ e.prepare(r,4); auto o=run(e,sine(r,200,0.5,0.4),512); for(float v:o) if(!std::isfinite(v)||fabs(v)>1.0001) good=false; }
  ok(good,"changing the sample rate while pedals are on: finite, <= 1"); }
 { // ADAA stages survive NaN/inf fed straight in
  TanhAdaa a; Clip4Adaa b; KneeAdaa c; bool good=true; for(double v:{0.3,(double)NAN,0.2,(double)INFINITY,-1e30,1e30,0.1}){ if(!std::isfinite(a.tick(v))||!std::isfinite(b.tick(v,0.5))||!std::isfinite(c.tick(v))) good=false; } ok(good,"anti-aliasing helpers return finite values for NaN/inf/huge input"); }
 { // every pedal must actually make sound (a silent pedal passes the "finite and <= 1" tests)
  const char* nm[]={"Turbo RAT","Wall","HM-2","Big Muff","Fuzz wah"}; for(int w=0;w<5;w++){ Engine e; base(e); if(w==0){e.p.rt_mix=1;e.p.rt_dist=0.9;} if(w==1){e.p.wl_mix=1;e.p.wl_drive=0.8;} if(w==2)e.p.hm_mix=1; if(w==3)e.p.bm_mix=1; if(w==4)e.p.fw_mix=1; e.prepare(fs,4);
   auto o=run(e,sine(fs,200,0.3,1),512); double a=0; for(size_t i=24000;i<o.size();i++) a+=o[i]*o[i]; a=sqrt(a/24000); char m[100]; snprintf(m,100,"%s makes sound (rms %.3f)",nm[w],a); ok(a>0.05,m); } }
 printf("%s (%d failures)\n",fails?"FAILED":"ALL PASSED",fails); return fails; }
