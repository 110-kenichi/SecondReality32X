import struct
R='D:/OpenCode/SecondReality-A1200/reference/SecondReality/TECHNO/'
for f,ref in (('_CIRCLE.OBK','circle.bin'),('_CIRCLE2.OBK','circle2.bin')):
    o=open(R+f,'rb').read(); i=0; out=bytearray(); types=[]
    while i<len(o):
        t=o[i]; l=struct.unpack('<H',o[i+1:i+3])[0]; body=o[i+3:i+3+l-1]
        types.append(hex(t))
        if t in (0xA0,0xA1):
            seg=body[0]; off=struct.unpack('<H',body[1:3])[0] if t==0xA0 else struct.unpack('<I',body[1:5])[0]
            d=body[3:] if t==0xA0 else body[5:]
            if len(out)<off+len(d): out+=bytes(off+len(d)-len(out))
            out[off:off+len(d)]=d
        i+=3+l
    r=open(ref,'rb').read()
    print(f,len(out),out==r,sorted(set(types)))
    open(f+'.bin','wb').write(out)
