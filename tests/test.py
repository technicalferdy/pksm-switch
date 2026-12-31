"""Checks the Brilliant Diamond / Shining Pearl reader against made-up saves.
  g++ -std=c++20 -I../src bdsp_check.cpp -o bdsp_check
  python3 test.py <PKHeX folder>/PKHeX.Core/PKM/Util/PokeCrypto.cs"""
import hashlib,struct,random,subprocess,sys,itertools
random.seed(8)
P=[[0,1,2,3],[0,1,3,2],[0,2,1,3],[0,3,1,2],[0,2,3,1],[0,3,2,1],[1,0,2,3],[1,0,3,2],[2,0,1,3],[3,0,1,2],[2,0,3,1],[3,0,2,1],[1,2,0,3],[1,3,0,2],[2,1,0,3],[3,1,0,2],[2,3,0,1],[3,2,0,1],[1,2,3,0],[1,3,2,0],[2,1,3,0],[3,1,2,0],[2,3,1,0],[3,2,1,0]]
src=open(sys.argv[1]).read()
import re
t=[int(x) for x in re.findall(r'\d+',re.sub(r'//.*','',src.split('BlockPosition =>')[1].split(']')[0]))]
assert [t[i:i+4] for i in range(0,96,4)]==P and t[96:]==t[:32],'block table differs from PKHeX'
def cr(b,s):
    o=bytearray(b)
    for i in range(0,len(o),2):
        s=(s*0x41C64E6D+0x6073)&0xffffffff;o[i]^=s>>16&255;o[i+1]^=s>>24
    return bytes(o)
def mon(sp,lv,nick,ec,ot='Dawn'):
    d=bytearray(0x158);struct.pack_into('<I',d,0,ec);struct.pack_into('<H',d,8,sp);d[0x148]=lv
    d[0x58:0x58+len(nick.encode('utf-16le'))]=nick.encode('utf-16le');d[0xF8:0xF8+2*len(ot)]=ot.encode('utf-16le')
    struct.pack_into('<H',d,6,sum(struct.unpack('<160H',d[8:0x148]))&0xffff)
    B=[bytes(d[8+80*i:88+80*i]) for i in range(4)];S=[None]*4
    for i,o in enumerate(P[(ec>>13&31)%24]):S[o]=B[i]
    return bytes(d[:8])+cr(b''.join(S),ec)+cr(d[0x148:],ec)
def make(size,rev):
    f=bytearray(random.randbytes(size));struct.pack_into('<I',f,0,rev)
    for i in range(1200):f[0x14EF4+i*0x158:0x14EF4+(i+1)*0x158]=mon(0,0,'',0,'')
    want=[]
    for k in range(64):  # every shuffle order twice
        sp=k+387;f[0x14EF4+k*0x158:0x14EF4+(k+1)*0x158]=mon(sp,k%100+1,f'Mon{k}',(k%32)<<13|random.getrandbits(13)|random.getrandbits(14)<<18);want.append((sp,f'Mon{k}'))
    f[0x14EF4+1199*0x158:0x14EF4+1200*0x158]=mon(493,100,'Señor日本',random.getrandbits(32));want.append((493,'Señor日本'))
    for i in range(6):f[0x14098+i*0x158:0x14098+(i+1)*0x158]=mon(25 if i<2 else 0,50 if i<2 else 0,'Pika' if i<2 else '',7+i)
    f[0x14098+6*0x158]=2;f[0x148AA:0x148AA+0x22*40]=bytes(0x22*40);f[0x148AA:0x148AA+10]='First'.encode('utf-16le');f[0x148AA+0x61D]=40;f[0x148AA+0x61E]=3
    f[0x79BB4:0x79BB4+0x1A]='Dawn'.encode('utf-16le').ljust(0x1A,b'\0');struct.pack_into('<II',f,0x79BB4+0x1C,1123456,98765);f[0x79BB4+0x29]=8;f[0x79BB4+0x2B]=1;struct.pack_into('<H',f,0x79C04,77)
    f[0xE9818:0xE9828]=bytes(16);f[0xE9818:0xE9828]=hashlib.md5(f).digest();return f,want
def run(b):
    open('/tmp/s.bin','wb').write(b);r=subprocess.run(['./bdsp_check','/tmp/s.bin'],capture_output=True,text=True);assert open('/tmp/s.bin','rb').read()==bytes(b);return r.returncode,r.stdout
for size,rev,n in((0xE9828,0x25,'1.0'),(0xEDC20,0x2C,'1.1'),(0xEED8C,0x32,'1.2'),(0xEF0A4,0x34,'1.3')):
    b,w=make(size,rev);c,o=run(b)
    assert c==0 and f'Shining Pearl, save version {n}' in o and 'Checksum: valid' in o and 'ID 123456' in o and 'Hours 77' in o and 'First' in o and '67 Pokemon, 0' in o,o
    for sp,nk in w: assert f'#{sp}  ' in o and f'"{nk}"' in o,(sp,nk)
    x=bytearray(b);x[0x5000]^=1;assert run(x)[0]==1 and 'Checksum: BAD' in run(x)[1]
    x=bytearray(b);x[0x14EF4+40]^=1;assert '1 with bad checksums' in run(x)[1]
    x=bytearray(b);x[0]^=1;assert 'Not a Brilliant' in run(x)[1]
    print('version',n,'passed')
assert 'Not a Brilliant' in run(b'abc')[1] and 'Not a Brilliant' in run(b[:-1])[1]
print('wrong files rejected')
