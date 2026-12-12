#include "../src/alm_engine.hpp"
#include <chrono>
#include <cstdio>
using namespace alm;
static double run(const char* name, void(*cfg)(Params&), double fs=48000){
  Engine e; cfg(e.p); e.prepare(fs,1); std::vector<float> in(512,0.1f),out(512);
  for(int i=0;i<50;i++) e.process(in.data(),out.data(),512);
  auto t0=std::chrono::steady_clock::now(); int B=2000; double worst=0;
  for(int i=0;i<B;i++){ auto a=std::chrono::steady_clock::now(); e.process(in.data(),out.data(),512); auto b=std::chrono::steady_clock::now(); worst=std::max(worst,std::chrono::duration<double>(b-a).count()); }
  double tot=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count(); double budget=512/fs;
  printf("%-14s avg CPU %5.2f%%  worst block %5.2f%% of realtime budget\n",name,100*tot/B/budget,100*worst/budget); return 0; }
int main(){ run("defaults",[](Params&){});
 run("everything on",[](Params&p){p.hsh_mix=1;p.hsh_fb=1;p.hsh_gate=1;p.hsh_crumb=1;p.hsh_bass=1;p.hsh_lofi=1;p.hsh_split=1;p.hsh_crush=1;p.scr_mix=1;p.scr_fb=1;p.gen_level=1;p.metal_level=1;p.metal_scrape=1;p.metal_hit=1;p.in_level=1;p.tape_wobble=1;p.tape_sat=1;p.tape_hiss=1;p.clk_env=1;p.clk_random=1;p.cavity_size=1;});
 run("everything @96k",[](Params&p){p.hsh_mix=1;p.hsh_fb=1;p.scr_mix=1;p.scr_fb=1;p.gen_level=1;p.metal_level=1;p.metal_scrape=1;p.tape_wobble=1;p.cavity_size=1;p.hsh_gate=1;p.hsh_crumb=1;},96000); }
