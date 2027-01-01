// Makes the edits listed by tests/bdsp_edits (PKHeX) with PKSM, to compare the two results byte for byte:
//   bdsp_edits save.bin edits.txt out.bin     and before it: dotnet run --project tests/bdsp_edits save.bin seed edits.txt pkhex.bin
#include "session.hpp"
#include "sav/SavBDSP.hpp"
#include "details.hpp"
#include "pkx/PB8.hpp"
#include "utils/i18n.hpp"
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstring>
using namespace pksm;
int main(int c,char**v){ i18n::init(Language::ENG); std::vector<uint8_t> d; readFile(v[1],d); std::string e; auto w=SaveView::open(d,e); if(!w){puts(e.c_str());return 1;}
 printf("%s '%s' tid %u money %u seen %d caught %d party %d lang %d box0 '%s' v51='%s'\n",w->game.c_str(),w->trainer.c_str(),w->tid,w->money,w->dexSeen,w->dexCaught,w->core()->partyCount(),int(u8(w->core()->language())),w->boxName(0).c_str(),i18n::game(Language::ENG,GameVersion::VL).c_str());
 if(w->exportFile()!=d){puts("ROUNDTRIP DIFFERS");return 1;} puts("roundtrip same"); if(c<4) return 0;
 auto& s=*w->core(); std::ifstream in(v[2]); std::string l; using P=Sav::Pouch; const P pch[]={P::NormalItem,P::KeyItem,P::TM,P::Medicine,P::Berry,P::Ball,P::Battle,P::Treasure};
 auto un=[](std::string h){std::vector<uint8_t> o; for(size_t i=0;i+1<h.size();i+=2)o.push_back(strtoul(h.substr(i,2).c_str(),0,16));return o;};
 auto arrive=[&](PKX& p){details::arrive(p,{s.otName(),s.TID(),s.SID(),s.gender(),s.language(),s.version(),0,0});p.refreshChecksum();};
 while(std::getline(in,l)){ std::stringstream t(l); char o; t>>o; int a,b,n; std::string h;
  if(o=='P'){t>>a>>b>>h;auto x=un(h);auto p=Bank::make("pb8",x.data(),x.size());arrive(*p);s.pkm(*p,a,b,false);s.dex(*p);}
  if(o=='C'){t>>a>>b;s.pkm(*s.emptyPkm(),a,b,false);}
  if(o=='Y'){t>>a>>h;auto x=un(h);auto p=Bank::make("pb8",x.data(),x.size());arrive(*p);s.pkm(*p,a);s.dex(*p);}
  if(o=='M'){t>>n;s.money(n);} if(o=='B'){t>>a>>h;s.boxName(a,h);} if(o=='X'){t>>n;s.BP(n);}
  if(o=='I'){t>>a>>b>>n;auto i=s.item(pch[a],b);i->count(n);s.item(*i,pch[a],b);}
  if(o=='H'){t>>a>>b;s.playedHours(a);s.playedMinutes(b);} if(o=='T'){t>>a>>b>>h;s.TID(a);s.SID(b);s.otName(h);} }
 for(int i=0;i<3000;i++) std::memset(&s.rawData()[0x563C+16*i+14],0,2);
 std::memset(&s.rawData()[0x8F3DC],0,0x5A0); auto out=w->exportFile(); std::ofstream(v[3],std::ios::binary).write((char*)out.data(),out.size()); }
