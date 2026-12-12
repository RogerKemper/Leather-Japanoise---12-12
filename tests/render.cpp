// render [--det] [--sec S] [--seed N] [--blk B] [--fs F] [--out file] key=value ...  -> raw float32 mono
#include "../src/alm_engine.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace alm;
int main(int argc,char**argv){
  Engine e; double sec=5,fs=44100; int blk=512; uint64_t seed=1; const char* outp="out.f32"; bool det=false;
  std::vector<std::pair<std::string,double>> kv;
  for(int i=1;i<argc;i++){ std::string a=argv[i];
    if(a=="--det")det=true; else if(a=="--sec")sec=atof(argv[++i]); else if(a=="--seed")seed=atoll(argv[++i]);
    else if(a=="--blk")blk=atoi(argv[++i]); else if(a=="--fs")fs=atof(argv[++i]); else if(a=="--out")outp=argv[++i];
    else { auto q=a.find('='); if(q!=std::string::npos) kv.push_back({a.substr(0,q),atof(a.c_str()+q+1)}); } }
  for(auto&p:kv){ const char*k=p.first.c_str(); double v=p.second; bool ok=false;
#define ALM_X(id,lo,hi,df,lg) if(!strcmp(k,#id)){e.p.id=v;ok=true;}
    ALM_PARAMS(ALM_X)
#undef ALM_X
    if(!strcmp(k,"master")){e.p.master=v;ok=true;} if(!strcmp(k,"noise_mode")){e.p.noise_mode=(int)v;ok=true;}
    if(!strcmp(k,"oversample")){e.p.oversample=v!=0;ok=true;}
    if(!ok){fprintf(stderr,"unknown %s\n",k);return 2;} }
  e.deterministic=det; e.prepare(fs,seed);
  long N=(long)(sec*fs); std::vector<float> o(N); for(long d=0;d<N;d+=blk) e.process(nullptr,o.data()+d,(int)std::min<long>(blk,N-d));
  FILE*f=fopen(outp,"wb"); fwrite(o.data(),4,N,f); fclose(f); return 0; }
