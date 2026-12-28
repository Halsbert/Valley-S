// Los trozos de Resample de ORIGIN: orden, inversión, repeticiones y bordes sin saltos.
#include "../../Source/Engine/Effects/OriginSlices.h"
#undef NDEBUG       // las comprobaciones cuentan también en Release
#include <cassert>
#include <numeric>
#include <cstdio>
using namespace valley::origin;
int main(){
 SliceEdit s;
 std::vector<float> signal(192001);std::iota(signal.begin(),signal.end(),0.f);
 s.fadeMs=0;
 assert(s.render(signal,48000)==signal);
 s.order=1;s.reverse=1;signal.pop_back();
 auto out=s.render(signal,48000);
 assert(std::equal(out.begin(),out.end(),signal.rbegin()));
 s.left=.25;s.right=.75;s.fadeMs=3;
 for(int n:{1,2,4,8,16,32})for(int order=0;order<4;++order)for(int rev=0;rev<3;++rev)for(int repeats:{1,2,4,8}){
  s.count=n;s.order=order;s.reverse=rev;s.repeats=repeats;
  out=s.render(signal,48000);assert(out.size()==96000 && out==s.render(signal,48000));
  for(int j=0;j<n*repeats;++j)assert(out[j*out.size()/(n*repeats)]==0);
  assert(out.back()==0);
  for(auto v:out)assert(std::isfinite(v)&&v>=0&&v<144000);
 }
 assert(s.render({},48000).empty());
 s.left=.749999;assert(s.render(signal,48000).empty());
 s.left=NAN;assert(s.render(signal,48000).empty());
 puts("288 cases OK");
}
