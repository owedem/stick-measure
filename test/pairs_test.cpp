#include "../src/pairs.h"
#define CK(c) do{if(!(c)){printf("FAIL line %d: %s\n",__LINE__,#c);bad++;}}while(0)
int main(){ int bad=0; std::vector<geom::P> p; std::vector<uint32_t> id; for(int i=0;i<8;i++){p.push_back({i*3.3,(double)(i%2)*6,1});id.push_back(10+i);}
 hand::Book b; CK(b.Join(2,p[0],10,p[3],13)); CK(b.Join(2,p[1],11,p[2],12)); CK(b.Of(2,p,id).size()==2); CK(b.Of(3,p,id).empty());
 CK(b.Join(2,p[0],10,p[1],11)); CK(b.all.size()==1);                      // a stick has one partner: both old pairs go
 CK(!b.Join(2,p[1],11,p[0],10)); CK(b.all.empty());                       // the same two again: back to Auto
 b.Join(2,p[0],10,p[3],13); b.dirty=false; p[0].x+=4; CK(b.Of(2,p,id).size()==1); CK(b.dirty);   // follows a moved stick
 std::string t=b.Text(); hand::Book c; c.Read(t); CK(c.all.size()==1); auto q=p; auto j=id; std::swap(q[0],q[5]); for(auto&x:j)x+=100; auto r=c.Of(6,q,j); CK(r.size()==1&&((r[0].first==5&&r[0].second==3)));   // reloaded: found by place, whatever the numbers
 c.dirty=false; c.Of(6,q,j); CK(!c.dirty);
 { auto z=q; auto k=j; z.erase(z.begin()+3); k.erase(k.begin()+3); CK(c.Of(6,z,k).empty()); CK(c.Of(6,q,j).size()==1); }  // deleted, then undone
 { auto z=q; for(auto&x:z)x.x+=500; CK(c.Of(6,z,j).empty()); CK(c.Of(6,q,j).size()==1); }   // another site with the same numbers
 c.Read("junk\n1 2 3\n# x\n1 2 3 nan\n1e99 0 0 0\n1 2 3 4\n"); CK(c.all.size()==1); c.Read(""); CK(c.all.empty());
 CK(b.Clear(2)); CK(b.all.empty()); printf(bad?"%d FAILED\n":"pair memory: all passed\n",bad); return bad; }
