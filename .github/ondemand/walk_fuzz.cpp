#include "simdjson.cpp"
#include "simdjson.h"
#include <cstdio>
#include <random>
#include <string>
using namespace simdjson;
static std::mt19937_64 g(99);
static uint64_t h=1469598103934665603ull;
static void mix(uint64_t v){h=(h^v)*1099511628211ull;}
static void gen(std::string&o,int d){int k=d>4?2+int(g()%5):int(g()%7);
 if(k<2){int n=int(g()%7);o+=k?'[':'{';for(int i=0;i<n;i++){if(i)o+=(g()%4?",":" , ");if(!k)o+="\"k"+std::to_string(i%4)+"\":";gen(o,d+1);}o+=k?']':'}';}
 else o+=k==2?"12.5":k==3?"\"a]}[{,\"":k==4?"true":k==5?"null":"-7";}
static void walk(ondemand::value v,int d){ondemand::json_type t;auto e=v.type().get(t);mix(e);if(e)return;mix(uint64_t(t));
 if(t==ondemand::json_type::array){ondemand::array a;e=v.get_array().get(a);mix(e);if(e)return;
  for(auto x:a){ondemand::value y;e=x.get(y);mix(100+e);if(e)return;unsigned c=g()%5;if(c<2)continue;if(c==2&&g()%8==0)break;walk(y,d+1);}}
 else if(t==ondemand::json_type::object){ondemand::object o;e=v.get_object().get(o);mix(e);if(e)return;
  ondemand::value y;const char*ks[]={"k0","k1","k2","k3","no"};e=o[ks[g()%5]].get(y);mix(200+e);if(!e&&g()%2)walk(y,d+1);}
 else if(t==ondemand::json_type::string){std::string_view s;e=v.get_string().get(s);mix(e);if(!e)mix(s.size());}
 else if(t==ondemand::json_type::number){double x=0;e=v.get_double().get(x);mix(e);mix(uint64_t(int64_t(x*2)));}
 else if(t==ondemand::json_type::boolean){bool b=false;e=v.get_bool().get(b);mix(e*2+b);}}
int main(){ondemand::parser p;size_t errs=0;
 for(int i=0;i<250000;i++){std::string s="[";int n=int(g()%6);for(int j=0;j<n;j++){if(j)s+=',';gen(s,1);}s+=']';
  int m=g()%4;if(m==0&&s.size()>2)s=s.substr(0,1+g()%s.size());if(m==1)s[g()%s.size()]=",]}[{:1\" x"[g()%10];
  padded_string j(s);uint64_t seed=g();g.seed(seed);ondemand::document d;auto e=p.iterate(j).get(d);mix(e);
  if(!e){ondemand::array a;e=d.get_array().get(a);mix(e);if(!e){size_t lim=0;for(auto x:a){if(++lim>500)break;ondemand::value y;e=x.get(y);mix(300+e);if(e)break;if(g()%3==0)continue;walk(y,0);}}
   const char*loc=nullptr;auto le=d.current_location().get(loc);mix(le);if(!le)mix(uint64_t(loc-j.data()));}
  errs+=e!=SUCCESS;g.seed(seed+1);}
 printf("hash %016llx, documents with an error %zu of 250000\n",(unsigned long long)h,errs);}
