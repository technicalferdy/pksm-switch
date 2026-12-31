// Makes thousands of Pokémon with PKHeX, for tests/compare_pkhex.cpp: dotnet run -c Release -- samples.bin samples.txt
// Run "Legality Checker.command" once first, because this uses the copy of PKHeX it downloads.
using PKHeX.Core; using System.Text;
var st=GameInfo.GetStrings("en"); var r=new Random(5); using var o=File.Create(args[0]); var w=new StreamWriter(args[1]);
foreach (var (ext,table,mk,v) in new (string,IPersonalTable,Func<PKM>,GameVersion)[]{("pk3",PersonalTable.FR,()=>new PK3(),GameVersion.FR),("pb7",PersonalTable.GG,()=>new PB7(),GameVersion.GP),("pk8",PersonalTable.SWSH,()=>new PK8(),GameVersion.SW),("pa8",PersonalTable.LA,()=>new PA8(),GameVersion.PLA),("pk9",PersonalTable.SV,()=>new PK9(),GameVersion.VL),("pa9",PersonalTable.ZA,()=>new PA9(),GameVersion.ZA)})
for (int round=0;round<3;round++) for (ushort s=1;s<=table.MaxSpeciesID;s++) for (byte f=0;f<(ext=="pk3"?1:Math.Max((byte)1,table[s].FormCount));f++) {
  if(!table.IsPresentInGame(s,f)) continue;
  var p=mk(); p.Species=s; p.Form=f; p.Version=v; p.Language=2; p.EncryptionConstant=(uint)r.Next(); p.PID=(uint)r.Next(); p.TID16=(ushort)r.Next(65536); p.SID16=(ushort)r.Next(65536);
  p.Nature=(Nature)r.Next(25); ((dynamic)p).GetHashCode(); foreach(var pr in new[]{"StatNature","StatAlignment"}) { var z=p.GetType().GetProperty(pr); if(z is {CanWrite:true}) z.SetValue(p,p.Nature); }
  p.IV_HP=r.Next(32);p.IV_ATK=r.Next(32);p.IV_DEF=r.Next(32);p.IV_SPA=r.Next(32);p.IV_SPD=r.Next(32);p.IV_SPE=r.Next(32);
  if(ext=="pb7"){var b=(PB7)p;b.AV_HP=(byte)r.Next(200);b.AV_ATK=(byte)r.Next(200);b.AV_SPE=(byte)r.Next(200);b.AV_SPD=(byte)r.Next(200);} else {p.EV_HP=r.Next(80);p.EV_ATK=r.Next(80);p.EV_DEF=r.Next(80);p.EV_SPA=r.Next(80);p.EV_SPD=r.Next(80);p.EV_SPE=r.Next(80);}
  if(p is IHyperTrain h) h.HyperTrainFlags=(byte)r.Next(64);
  p.CurrentLevel=(byte)r.Next(1,101); p.CurrentFriendship=(byte)r.Next(256); p.Gender=table[s,f].Genderless?(byte)2:table[s,f].OnlyFemale?(byte)1:table[s,f].OnlyMale?(byte)0:(byte)r.Next(2);
  p.RefreshAbility(r.Next(ext=="pk3"?1:3)); p.HeldItem=0; p.Ball=(byte)r.Next(1,12); p.SetNickname("Test"); p.OriginalTrainerName="Ann"; 
  ushort M(){ while(true){ var m=(ushort)r.Next(1,p.MaxMoveID+1); if(p.GetMovePP(m,0)>0) return m; } }
  p.Move1=M(); p.Move2=M(); p.Move3=M(); p.Move4=0; if(ext!="pa8"){p.Move1_PPUps=r.Next(4); p.Move2_PPUps=r.Next(4);} p.Move4_PPUps=0; p.HealPP(); if(ext!="pk3"){p.RelearnMove1=M();p.RelearnMove4=M();}
  p.OriginalTrainerGender=(byte)r.Next(2); p.MetLevel=(byte)r.Next(0,101); p.MetLocation=(ushort)r.Next(1,200); if(ext is not ("pb7" or "pa8")) p.HeldItem=r.Next(1,200); if(p is PK9 t9) t9.TeraTypeOverride=(MoveType)r.Next(18); p.ResetPartyStats(); if(p is PB7 q) q.ResetCP(); p.RefreshChecksum();
  var d=p.Data.ToArray(); o.Write(Encoding.ASCII.GetBytes(ext)); o.Write(BitConverter.GetBytes(d.Length)); o.Write(d);
  var pi=p.PersonalInfo; string T(int t)=>st.Types[t]; int t1=pi.Type1,t2=pi.Type2; if(ext=="pk3"){ }
  w.WriteLine(string.Join("|",ext,s,f,st.Species[s],p.CurrentLevel,(int)p.Nature,st.Ability[p.Ability],p.Gender,p.Ball,p.IsShiny?1:0,T(t1),T(t2),string.Join(",",p.Stat_HPMax,p.Stat_ATK,p.Stat_DEF,p.Stat_SPA,p.Stat_SPD,p.Stat_SPE),string.Join(",",p.IV_HP,p.IV_ATK,p.IV_DEF,p.IV_SPA,p.IV_SPD,p.IV_SPE),string.Join(",",p.EV_HP,p.EV_ATK,p.EV_DEF,p.EV_SPA,p.EV_SPD,p.EV_SPE),p.CurrentFriendship,p is PB7 c?c.Stat_CP:0,p.TID16,p.SID16,p.Move1_PP,p.Move2_PP,p.Move3_PP,string.Join(",",p.Move1,p.Move2,p.Move3,p.Move4),p.OriginalTrainerGender,p.MetLevel,p.Language,ext=="pk3"?0:p.RelearnMove1,ext=="pk3"?0:p.RelearnMove4,p.HeldItem,p.Nickname,p.OriginalTrainerName,p is PK9 z9?(int)z9.TeraTypeOverride:0,(p is IHyperTrain hh)?hh.HyperTrainFlags:0,p.IsNicknamed?1:0));
} w.Flush();
