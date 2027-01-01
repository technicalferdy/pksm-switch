using PKHeX.Core; using System.Text;
// args: save seed opsfile out
var s=new SAV8BS(File.ReadAllBytes(args[0])); var r=new Random(int.Parse(args[1])); var w=new StreamWriter(args[2]); var t=PersonalTable.BDSP; string H(ReadOnlySpan<byte> b)=>Convert.ToHexString(b);
PB8 Make(bool party){ var p=new PB8(); p.Species=(ushort)r.Next(1,494); p.Form=(byte)r.Next(Math.Max((byte)1,t[p.Species].FormCount)); p.EncryptionConstant=(uint)r.NextInt64(1L<<32); p.PID=(uint)r.NextInt64(1L<<32); p.Version=new[]{GameVersion.BD,GameVersion.SP,GameVersion.SW}[r.Next(3)]; p.Language=new[]{1,2,3,4,5,7,8,9,10}[r.Next(9)];
 if(r.Next(2)==0){p.ID32=s.ID32;p.OriginalTrainerName=s.OT;p.OriginalTrainerGender=s.Gender;} else {p.ID32=(uint)r.Next();p.OriginalTrainerName="Ann";p.OriginalTrainerGender=(byte)r.Next(2);} if(r.Next(4)==0){p.HandlingTrainerName="Zed";p.CurrentHandler=1;p.HandlingTrainerFriendship=77;p.HandlingTrainerMemory=3;p.HandlingTrainerMemoryIntensity=2;} if(r.Next(6)==0){p.HandlingTrainerName=s.OT;p.HandlingTrainerGender=s.Gender;p.CurrentHandler=(byte)r.Next(2);}
 if(r.Next(4)==0) p.SetShiny(); p.Gender=t[p.Species].Genderless?(byte)2:t[p.Species].OnlyFemale?(byte)1:t[p.Species].OnlyMale?(byte)0:(byte)r.Next(2); p.Nature=(Nature)r.Next(25); p.StatAlignment=(Nature)r.Next(25); p.IV32=(uint)r.Next(1<<30); p.EV_HP=r.Next(85); p.EV_SPE=r.Next(85); p.HyperTrainFlags=(byte)r.Next(64); p.CurrentLevel=(byte)r.Next(1,101); p.RefreshAbility(r.Next(3)); p.SetNickname("Tést"); p.Move1=(ushort)r.Next(1,800); p.Ball=4; if(!party&&r.Next(8)==0) p.IsEgg=true; p.ResetPartyStats(); p.RefreshChecksum(); return p; }
var types=new[]{InventoryType.Items,InventoryType.KeyItems,InventoryType.TMHMs,InventoryType.Medicine,InventoryType.Berries,InventoryType.Balls,InventoryType.BattleItems,InventoryType.Treasure};
for(int n=0;n<400;n++) switch(r.Next(11)) {
 case 0: case 1: case 2: { var p=Make(false); int i=r.Next(1200); w.WriteLine($"P {i/30} {i%30} {H(p.Data)}"); s.SetBoxSlotAtIndex(p,i); break; }
 case 3: { int i=r.Next(1200); w.WriteLine($"C {i/30} {i%30}"); {var bl=s.BlankPKM; bl.RefreshChecksum(); s.SetBoxSlotAtIndex(bl,i,EntityImportSettings.None);}; break; }
 case 4: { var p=Make(true); int i=r.Next(s.PartyCount); w.WriteLine($"Y {i} {H(p.Data)}"); s.SetPartySlotAtIndex(p,i); break; }
 case 5: { uint m=(uint)r.Next(1000000); w.WriteLine($"M {m}"); s.Money=m; break; }
 case 6: { int b=r.Next(40); var nm="Bóx"+r.Next(999); w.WriteLine($"B {b} {nm}"); s.SetBoxName(b,nm); break; }
 case 7: case 8: { int k=r.Next(8); var l=ItemStorage8BDSP.GetLegal(types[k]); int j=r.Next(l.Length); int c=types[k]==InventoryType.KeyItems?1:r.Next(1,1000); w.WriteLine($"I {k} {j} {c}"); s.Items.SetItemQuantity(l[j],c); break; }
 case 9: { int h=r.Next(1000),mi=r.Next(60); w.WriteLine($"H {h} {mi}"); s.PlayedHours=h; s.PlayedMinutes=mi; break; }
 case 10: if(r.Next(5)==0){ uint id=(uint)r.Next(); var nm="Bo"+r.Next(999); w.WriteLine($"T {id&0xFFFF} {id>>16} {nm}"); s.ID32=id; s.OT=nm; } else { uint bp=(uint)r.Next(9999); w.WriteLine($"X {bp}"); s.BattleTower.BP=bp; } break; }
w.Flush(); for(int i=0;i<3000;i++) s.Data.Slice(0x563C+16*i+14,2).Clear(); s.Data.Slice(0x8F3DC,0x5A0).Clear(); File.WriteAllBytes(args[3],s.Write().ToArray()); Console.WriteLine($"ok={new SAV8BS(File.ReadAllBytes(args[3])).ChecksumsValid} seen {s.SeenCount} caught {s.CaughtCount}");
