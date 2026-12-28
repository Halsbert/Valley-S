// Las tablas del Forge de ORIGIN: análisis de un audio, edición y exportar sin perder amplitud ni fase.
#include "../../Source/Engine/Effects/OriginForge.h"
#undef NDEBUG       // las comprobaciones cuentan también en Release
#include <cassert>
#include <iostream>
using valley::origin::Forge;
int main(){
 Forge bank;
 assert(!bank.load({},0,false));
 assert(!bank.load(std::vector<float>(2048),2048,true));
 for(int sr:{44100,48000,96000}){
  std::vector<float> sample(sr);
  for(int j=0;j<sr;++j)sample[j]=float(.5*std::sin(Forge::tau*220*j/sr+.3)+.2*std::sin(Forge::tau*660*j/sr+1.5));
  assert(bank.load(sample,sr/220.,false));
  for(auto& f:bank.bank){
   assert(std::abs(f.amplitude[0]-.5)<.001 && std::abs(f.amplitude[2]-.2)<.001);
   assert(std::abs(f.phase[2]-.6)<.002);
  }
  std::cout<<sr<<" Hz OK"<<std::endl;
 }
 bank.bank.front().phase[0]=3.1f;
 bank.bank.back().phase[0]=-3.1f;
 bank.bridge();
 assert(std::abs(bank.bank[8].phase[0])>3.1);
 for(int i=0;i<16;++i){bank.deform(i,true);bank.deform(i,false);}
 auto table=bank.exportTable();
 assert(table.size()==32768);
 for(auto x:table)assert(std::isfinite(x)&&std::abs(x)<.941);
 Forge other;
 assert(other.load(table,2048,true));
 auto roundTrip=other.exportTable();
 for(size_t i=0;i<table.size();++i)assert(std::abs(table[i]-roundTrip[i])<.0001);
 float error=0;
 for(int i=0;i<16;++i){
  auto& f=other.bank[i];
  for(int k=0;k<48;++k)if(f.amplitude[k]>.01f)
   error=std::max(error,float(std::abs(std::remainder(f.phase[k]-bank.bank[i].phase[k],Forge::tau))));
 }
 std::cout<<"phase error "<<error<<std::endl;
 assert(error<.001);
}
