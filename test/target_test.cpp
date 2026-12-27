#include "../src/target.h"
#include <cstdio>
#include <random>
using geom::P; int bad=0;
#define NEAR(a,b,t) do{double x_=(a),y_=(b);if(!(std::fabs(x_-y_)<=(t))){printf("FAIL line %d: %.4f want %.4f\n",__LINE__,x_,y_);bad++;}}while(0)
#include "owen_road.h"
int main(){
  double d[]={9.7,8.1,7.4,7.0,6.9,8.9,8.2,10.3,6.7},h[]={1.58,1.12,.88,.62,.14,.06,-.14,2.2,1.38},want[]={0,-.54,-.79,-.88,-.75,-.15,.74,1.76,.66,0}; // the road in his screenshot
  std::vector<P> p{{0,0,0}}; for(int i=0;i<9;i++){P q=p.back();q.z+=d[i];q.y+=h[i];p.push_back(q);} auto t=target::Road(p,target::Steady,0); NEAR(t.slope,10.71,.01); for(int i=0;i<10;i++)NEAR(t.goal[i].move,want[i],.006); NEAR(t.endOff,0,1e-9);
  t=target::Road(p,target::Set,8); NEAR(t.endOff,-1.98,.01); NEAR(t.slope,8,1e-9);
  for(int k=0;k<2;k++){ auto q=p; if(k)for(auto&z:q)z.y=-z.y; auto g=target::Road(q,target::Set,8); NEAR(g.slope,k?-8:8,1e-9); for(size_t i=0;i<q.size();i++)q[i].y+=g.goal[i].move; for(size_t i=0;i+1<q.size();i++)NEAR(geom::Measure(q[i],q[i+1]).pct,k?-8:8,1e-9);}
  // do what it says on his real pad: every section must come out at the one slope, ends untouched, and it must not chase you
  auto pl=survey::Find(owen); auto o=owen; auto r=survey::Measure(o,pl); auto g=target::Pad(o,pl,r,target::Steady,0,false); printf("his pad, steady %.1f%%:",g.slope); for(size_t i=0;i<pl.pairs.size();i++)printf(" [%+.2f %+.2f]",g.goal[pl.pairs[i].l.a].move,g.goal[pl.pairs[i].r.a].move); puts("");
  std::mt19937 rn(1); std::vector<int> ord(24); for(int i=0;i<24;i++)ord[i]=i; std::shuffle(ord.begin(),ord.end(),rn);
  for(int i:ord){ auto now=target::Pad(o,pl,survey::Measure(o,pl),target::Steady,0,false); NEAR(now.slope,g.slope,1e-9); NEAR(now.goal[i].y,g.goal[i].y,.03); o[i].y=now.goal[i].y; }
  auto e=survey::Measure(o,pl); double worst=0; for(auto&s:e.to)worst=std::max(worst,std::fabs(s.pct-g.slope)); printf("after doing it, one stick at a time in any order: sections within %.2f%% of the target, length %.1f\n",worst,e.run); if(worst>.6)bad++;
  NEAR(o[0].y,owen[0].y,1e-9); NEAR(o[1].y,owen[1].y,1e-9); NEAR(o[11].y,owen[11].y,1e-9); NEAR(o[12].y,owen[12].y,1e-9);
  { auto o2=owen; auto g2=target::Pad(o2,pl,survey::Measure(o2,pl),target::Set,8,false); NEAR(g2.slope,-8,1e-9); double chase=0; for(int i:ord){auto now=target::Pad(o2,pl,survey::Measure(o2,pl),target::Set,8,false); chase=std::max(chase,std::fabs(now.goal[i].y-g2.goal[i].y)); o2[i].y=now.goal[i].y;} auto e2=survey::Measure(o2,pl); double w2=0; for(auto&s:e2.to)w2=std::max(w2,std::fabs(s.pct+8)); printf("8%% from the start: far end %+.2f m, sections within %.2f%%, targets drift at most %.3f m while you work\n",g2.endOff,w2,chase); if(w2>.3||chase>.05)bad++; }
  // level: flat across, the ends' reference sticks never move, and no number moves while you work, in any order
  for(int lean=0;lean<3;lean++)for(int mode:{(int)target::Steady,(int)target::Set})for(int seed=0;seed<20;seed++){ auto o3=owen; if(lean==1){o3[pl.pairs[0].l.a].y+=.6;o3[pl.pairs.back().l.a].y+=.6;} if(lean==2){o3[pl.pairs[0].r.a].y+=.5;o3[pl.pairs.back().l.a].y+=.4;}
    auto st=o3; auto g3=target::Pad(o3,pl,survey::Measure(o3,pl),mode,12,true); std::mt19937 r3(seed); std::shuffle(ord.begin(),ord.end(),r3); int fx=0; for(auto&q:g3.goal)fx+=q.fixed; if(fx!=(mode==target::Steady?2:1)){printf("FAIL fixed %d\n",fx);bad++;}
    for(int i:ord){auto now=target::Pad(o3,pl,survey::Measure(o3,pl),mode,12,true); NEAR(now.goal[i].y,g3.goal[i].y,1e-9); o3[i].y=now.goal[i].y;}
    auto e3=survey::Measure(o3,pl); for(auto&s:e3.to)NEAR(s.pct,g3.slope,.01); for(auto&q:e3.at)NEAR(q.cross,0,.05); for(int i=0;i<24;i++)if(g3.goal[i].fixed)NEAR(o3[i].y,st[i].y,1e-12);
    auto again=target::Pad(o3,pl,e3,mode,12,true); for(auto&q:again.goal)NEAR(q.move,0,1e-6); }
  puts("level: flat across within 0.05%, numbers never move while you work");
  target::Road({},1,0); target::Road({{1,1,1}},1,0); target::Road({{1,1,1},{1,1,2}},1,0);
  // pairing by hand
  auto has=[](const survey::Plan&q,int a,int b){for(auto&k:q.pairs)if((k.l.a==a&&k.l.b==a&&k.r.a==b&&k.r.b==b)||(k.r.a==a&&k.r.b==a&&k.l.a==b&&k.l.b==b))return true;return false;};
  for(auto&k:pl.pairs) if(!has(survey::Find(owen,{{k.l.a,k.r.a}}),k.l.a,k.r.a)){puts("FAIL confirming a right pair");bad++;}
  int tries=0,obey=0; for(int i=0;i<24;i++)for(int j=i+1;j<24;j++){tries++;auto q=survey::Find(owen,{{i,j}});obey+=has(q,i,j);survey::Measure(owen,q);} printf("any pair you give it: kept %d of %d\n",obey,tries); if(obey!=tries)bad++;
  std::uniform_real_distribution<double> u(-1,1); int n=0,fixed=0,wrong=0; double steps=0; int most=0;
  for(int T=0;T<2500;T++){ int m=20+T%30; double w=5+4*(u(rn)+1),hd=0,x=0,z=0,c=0; std::vector<P> v(2*m); std::vector<P> L; for(int i=0;i<m;i++){double sp=5+5*(u(rn)+1)/2;if(i){c=std::clamp(c+u(rn)*.12,-.32,.32);hd+=c*std::min(1.,sp/(w*1.1));x+=std::sin(hd)*sp;z+=std::cos(hd)*sp;}double co=std::cos(hd),s=std::sin(hd);v[2*i]={x+co*w/2+u(rn)*.5,z-s*w/2+u(rn)*.5,0};v[2*i+1]={x-co*w/2+u(rn)*.5,z+s*w/2+u(rn)*.5,0};L.push_back({x,z,0});}
    bool self=false;for(int i=0;i<m;i++)for(int j=i+4;j<m;j++)if(survey::D(L[i],L[j])<2*w)self=true;if(self)continue; n++; std::vector<std::pair<int,int>> hand; auto q=survey::Find(v); auto miss=[&](){for(int i=0;i<m;i++)if(!has(q,2*i,2*i+1))return i;return -1;}; int k=miss(); if(k<0)continue; wrong++; int s=0; while(k>=0&&s<m){hand.push_back({2*k,2*k+1});q=survey::Find(v,hand);k=miss();s++;} if(k<0)fixed++; steps+=s; most=std::max(most,s); }
  printf("hard long roads: %d, wrong by itself %d, put right by hand %d, %.1f fixes on average, %d at most\n",n,wrong,fixed,steps/std::max(1,wrong),most); if(fixed!=wrong)bad++;
  printf(bad?"%d FAILED\n":"target and hand pairing: all passed\n",bad); return bad; }
