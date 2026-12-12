#include "../src/alm_engine.hpp"
#include <cstdio>
int main(){ alm::Engine e; e.prepare(44100,1); std::vector<float> o(512); double rms=0,pk=0; 
 for(int b=0;b<400;b++){ e.process(nullptr,o.data(),512); for(float v:o){rms+=v*v;pk=std::max(pk,(double)std::fabs(v));}}
 printf("rms %.4f peak %.4f\n",std::sqrt(rms/(400*512)),pk);}
