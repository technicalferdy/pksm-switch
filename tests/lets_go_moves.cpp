// Random moves on a Let's Go save, following every Pokemon: none lost or doubled, no gaps, party and partner right. lets_go_moves folder rounds
#include "session.hpp"
#include "sav/SavLGPE.hpp"
#include "utils/i18n.hpp"
#include <filesystem>
#include <random>
#include <map>
#include <set>
#include <fstream>
#include <cstdio>
namespace fs=std::filesystem; using namespace pksm; int bad=0; long checks=0;
#define CHECK(x) do{checks++; if(!(x)){if(bad++<12)printf("FAILED line %d: %s [%s]\n",__LINE__,#x,ctx.c_str());}}while(0)
std::string ctx;
int main(int c,char**v){ fs::remove_all("work"); fs::create_directories("work"); fs::current_path(v[1]); i18n::init(Language::ENG); fs::remove_all("data"); fs::create_directories("data/banks"); fs::create_directories("data/backups");
 for(int seed=1;seed<=atoi(v[2]);seed++){ const std::string f="work/s.bin"; fs::remove(f); fs::copy_file("save.bin",f); fs::permissions(f,fs::perms::owner_all); fs::remove_all("data/banks"); fs::create_directories("data/banks");
  SaveEntry e; e.title="Eevee"; e.path=f; Session s; ctx="open"; CHECK(s.open(e)==""); auto& L=static_cast<SavLGPE&>(s.sav()); std::mt19937 r(seed); auto R=[&](int n){return int(r()%n);};
  const int PB=s.partyBox(); auto id=[&](Place p)->u32{auto k=s.get(p);return k?k->encryptionConstant():0;}; const u32 partner=id({false,0,0});
  auto all=[&]{std::multiset<u32> m; for(int i=0;i<1000;i++) if(u32 x=id({false,i/30,i%30})) m.insert(x); for(int b=0;b<3;b++) for(int i=0;i<30;i++) if(u32 x=id({true,b,i})) m.insert(x); return m;};
  auto party=[&]{std::vector<u32> m; for(int i=0;i<6;i++) if(u32 x=id({false,PB,i})) m.push_back(x); return m;};
  auto sane=[&]{ int n=0,end=0; for(int i=0;i<1000;i++) if(id({false,i/30,i%30})){n++; end=i+1;} CHECK(n==end); CHECK(L.boxedPkm()==n); CHECK(L.partyBoxSlot(6)<n&&id({false,L.partyBoxSlot(6)/30,L.partyBoxSlot(6)%30})==partner); auto p=party(); CHECK(p.size()>=1&&int(p.size())==L.partyCount()); CHECK(std::set<u32>(p.begin(),p.end()).size()==p.size()); CHECK(std::count(p.begin(),p.end(),partner)==1); for(int k=0;k<6;k++) CHECK(k<int(p.size())?L.partyBoxSlot(k)<n:L.partyBoxSlot(k)==1001);
    for(int i=0;i<n;i++){auto k=s.get({false,i/30,i%30}); bool in=s.inParty({false,i/30,i%30}); if(!in&&k->encryptionConstant()!=partner) CHECK(k->rawData()[0xAC]==100&&k->rawData()[0xAD]==100);} };
  sane(); auto sp=s.species(); for(int i=0;i<70;i++){auto k=s.create(sp[R(sp.size())]); if(int(k->species())==0)continue; Place p{i%2==0,i%2?R(3):R(3),R(30)}; if(!p.bank&&i%5==0)p={false,PB,s.sav().partyCount()}; if(s.canCreate(p)=="") CHECK(s.edit(p,*k)=="");} sane();
  int refused=0; std::map<std::string,int> why;
  for(int n=0;n<250;n++){ auto A=all(); auto P=party(); auto place=[&]{int q=R(10); return q<4?Place{true,R(3),R(30)}:q<8?Place{false,R(3),R(30)}:Place{false,PB,R(6)};}; Place a=place(),b=place(); int op=R(20); auto before=s.view->exportFile(); std::string er; u32 x=id(a),y=id(b); char t[99]; snprintf(t,99,"seed %d step %d op %d %d/%d/%d>%d/%d/%d",seed,n,op,a.bank,a.box,a.slot,b.bank,b.box,b.slot); ctx=t;
   if(op<11){ er=s.move(a,b); if(er==""&&a!=b){CHECK(all()==A); if(b.bank) CHECK(id(b)==x); auto Q=party(); if(!b.bank&&b.box==PB) CHECK(std::count(Q.begin(),Q.end(),x)==1); if(!b.bank&&!a.bank&&b.box!=PB&&a.box!=PB){CHECK(Q==P); if(y)CHECK(id(b)==x&&id(a)==y);} if(a.bank&&!b.bank&&b.box!=PB&&!y) CHECK(Q==P);} }
   else if(op<13){ er=s.copy(a,b); if(er==""&&!(a==b)) CHECK(all().size()==A.size()+1); /* copies share an id: drop it again */ if(er==""){ if(b.bank) CHECK(s.release(b)==""); else { int z=L.boxedPkm()-1; CHECK(id({false,z/30,z%30})==x); CHECK(s.release({false,z/30,z%30})==""); CHECK(all()==A); CHECK(party()==P);} } }
   else if(op<15){ er=s.release(a); if(er==""&&x){auto B=all(); CHECK(B.size()==A.size()-1&&!B.count(x));} }
   else if(op==15){ bool g=R(2); er=s.sort(!g,R(3)-1,R(20),R(2)); CHECK(er==""); CHECK(all()==A); CHECK(party()==P);}
   else if(op==16){ er=s.swapBoxes(R(3),R(3)); if(er=="") CHECK(all()==A);}
   else if(op==17){ std::vector<Place> F,T; a.slot=R(20);b.slot=R(20); if(a.box==PB)a.box=0; if(b.box==PB)b.box=0; int m=1+R(9); for(int i=0;i<m;i++){F.push_back({a.bank,a.box,a.slot+i});T.push_back({b.bank,b.box,b.slot+i});} er=s.moveGroup(F,T,false); if(er=="") CHECK(all()==A);}
   else if(op==18){ if(x){auto k=s.get(a); Session::setNickname(*k,"Ab"); er=s.edit(a,*k); CHECK(er==""); CHECK(all()==A); CHECK(party()==P); CHECK(id(a)==x);} }
   else { int w=0; er=""; if(R(4)==0){er=s.clearBox(false,R(3)); CHECK(er==""); CHECK(party()==P);} else if(R(3)==0){ w=s.batch(false,-1,[](PKX& k){k.currentFriendship(77);}); CHECK(w>0); CHECK(party()==P); CHECK(all()==A);} }
   if(er!=""){refused++;why[er]++; CHECK(s.view->exportFile()==before); CHECK(all()==A);} sane(); }
  ctx="save"; std::string b; CHECK(s.save(b)==""); if(!b.empty()){} Session z; CHECK(z.open(e)==""); CHECK(z.view->exportFile()==s.view->exportFile()); fs::copy_file(f,"work/o"+std::to_string(seed)+".bin"); if(seed==1) for(auto&[k,n]:why) printf("  %d %s\n",n,k.c_str()); }
 { ctx="dex"; SaveEntry e; e.title="Eevee"; e.path="work/s.bin"; Session s; s.open(e); int n; CHECK(s.livingDex(n)==""); printf("living dex %d, boxed %d\n",n,static_cast<SavLGPE&>(s.sav()).boxedPkm()); std::string b; CHECK(s.save(b)=="");
   // for PKHeX: release these and compare
   std::mt19937 r(5); std::ofstream o("work/del.txt"); fs::copy_file("work/s.bin","work/base.bin"); auto& L=static_cast<SavLGPE&>(s.sav()); for(int i=0;i<40;i++){int k=r()%L.boxedPkm(); if(s.inParty({false,k/30,k%30}))continue; o<<k<<"\n"; CHECK(s.release({false,k/30,k%30})=="");} CHECK(s.save(b)==""); }
 printf("%ld checks, %d failed\n",checks,bad); }
