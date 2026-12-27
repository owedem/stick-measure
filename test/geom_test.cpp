#include "../src/geom.h"
#include <cstdio>
#include <random>
using namespace geom; int bad=0;
#define CK(a,b,t) do{double _a=(a),_b=(b);if(!(std::fabs(_a-_b)<=(t))){printf("FAIL %s = %.6f want %.6f\n",#a,_a,(double)_b);bad++;}}while(0)
int main(){
  Seg s=Measure({0,0,10},{3,4,10.5}); CK(s.run,5,1e-9);CK(s.rise,.5,1e-9);CK(s.pct,10,1e-9);CK(s.deg,5.7106,1e-4);CK(s.along,5.02494,1e-5);
  s=Measure({0,0,0},{0,10,-10}); CK(s.pct,-100,1e-9); CK(s.deg,-45,1e-9);
  // forward is +z, left is +x (the game's model docs): turning toward -x is right
  CK(Turn({0,0,0},{0,10,0},{-10,10,0}),90,1e-9); CK(Turn({0,0,0},{0,10,0},{10,10,0}),-90,1e-9); CK(Turn({0,0,0},{0,10,0},{0,20,0}),0,1e-9);
  CK(Turn({0,0,0},{0,10,0},{-5,10+5*std::sqrt(3.),0}),30,1e-9);
  std::vector<P> q{{0,0,0},{20,10,1},{20,0,1},{0,10,0},{10,5,.5},{10,0,.5}}; auto h=Hull(q);
  CK(h.size(),4,0); CK(Area(q,h),200,1e-9); Plane f=Fit(q); CK(f.pct,5,1e-9); CK(f.off,0,1e-9);
  for(size_t i=0;i<4;i++) CK(180-std::fabs(Turn(q[h[i]],q[h[(i+1)%4]],q[h[(i+2)%4]])),90,1e-9);
  std::vector<P> l{{0,0,0},{10,10,0},{5,5,0},{20,20,0}}; CK(Hull(l).size()<3,1,0); auto o=Along(l); for(int i=1;i<4;i++) CK(l[o[i]].x>l[o[i-1]].x||l[o[0]].x>l[o[3]].x,1,0);
  CK(Hull({}).size(),0,0); CK(Hull({{1,1,1}}).size(),1,0); CK(Fit(l).ok,0,0);
  std::mt19937 r(3); std::uniform_real_distribution<double> u(-900,900);
  for(int t=0;t<2000;t++){ std::vector<P> p; int n=3+t%60; for(int i=0;i<n;i++)p.push_back({u(r),u(r),u(r)/50}); auto H=Hull(p); double sum=0;
    for(size_t i=0;i<H.size();i++) sum+=180-std::fabs(Turn(p[H[i]],p[H[(i+1)%H.size()]],p[H[(i+2)%H.size()]])); CK(sum,180.0*(H.size()-2),1e-6);}
  // camera: looking along +z from the origin; up is up, +x (left) lands on the left
  Cam c{{0,2,0},{0,0,1},60}; double v[3]; float x,y; View(c,{0,10,2},v);Screen(c,v,1600,900,x,y);CK(x,800,.01);CK(y,450,.01);
  View(c,{0,10,3},v);Screen(c,v,1600,900,x,y);CK(y<450,1,0); View(c,{1,10,2},v);Screen(c,v,1600,900,x,y);CK(x<800,1,0);
  View(c,{0,10,2+10*std::tan(30/kDeg)},v);Screen(c,v,1600,900,x,y);CK(y,0,.01);
  printf(bad?"%d FAILED\n":"geometry: all passed\n",bad); return bad; }
