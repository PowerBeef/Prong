# wraps a raw image in a cartridge header. The boot area only copies the program, see boot.S.
import sys,struct
img=open(sys.argv[1],'rb').read(); boot=open(sys.argv[2],'rb').read(); title=sys.argv[4].encode()[:20].ljust(20)
rom=bytearray(0x1000); rom[0:4]=bytes.fromhex('80371240'); rom[4:8]=struct.pack('>I',15); rom[8:12]=struct.pack('>I',0x80000400); rom[12:16]=struct.pack('>I',0x1444)
rom[0x20:0x34]=title; rom[0x3b:0x3f]=b'NN6E'; rom[0x40:0x40+len(boot)]=boot; assert len(boot)<=0xfc0
rom+=img; rom+=b'\0'*(-len(rom)%0x10000 if len(rom)<0x101000 else -len(rom)%0x10000)
if len(rom)<0x101000: rom+=b'\0'*(0x101000-len(rom))
M=0xffffffff
t1=t2=t3=t4=t5=t6=0xF8CA4DDC # checksum of the usual CIC type
for i in range(0x1000,0x101000,4):
    d=struct.unpack_from('>I',rom,i)[0]
    if ((t6+d)&M)<t6: t4=(t4+1)&M
    t6=(t6+d)&M; t3^=d; r=((d<<(d&31))|(d>>(32-(d&31))))&M if d&31 else d; t5=(t5+r)&M
    t2^=(r if t2>d else t6^d); t1=(t1+(t5^d))&M
struct.pack_into('>II',rom,16,(t6^t4^t3)&M,(t5^t2^t1)&M)
open(sys.argv[3],'wb').write(rom); print(sys.argv[3],len(rom))
