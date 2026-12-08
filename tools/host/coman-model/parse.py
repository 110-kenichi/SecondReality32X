import re
REF='D:/OpenCode/SecondReality-A1200/reference/SecondReality/COMAN/THELOOP.INC'
lines=[l.strip() for l in open(REF,encoding='latin-1')]
i=lines.index('theloop PROC FAR')
pre=lines[i+1:i+12]
print(pre)
body=lines[i+12:]
blocks=[]
k=0
def tmpl(j,m,bxa,dxa,inc):
    s=[f'_@seek{j}:',f'add si,ds:theloop_xsina{m}','mov bx,fs:[si]',f'add di,ds:theloop_ysina{m}','add bx,gs:[di]',f'add bx,{bxa}','cmp ax,bx',f'jge short _@seeko{j}',f'lea dx,[bx+{dxa}]','shr dl,1',f'_@hit{j}:']
    for w in range(3):
        s+=[f'add eax,0{inc:08X}h','adc ax,0',f'mov es:[bp{"" if w==0 else "-%d"%(160*w)}],dl']
        if w<2: s+=['cmp ax,bx',f'jge short _@seek{w+1}a{j}']
    s+=['add ecx,01E000000h','adc cx,0','sub bp,160*3','cmp ax,bx',f'jge short _@seeko{j}',f'jmp _@hit{j}',f'_@seek2a{j}:','sub bp,160','add ecx,00A000000h',f'_@seek1a{j}:','adc ecx,00A000000h','adc cx,0','sub bp,160',f'_@seeko{j}:','add eax,ecx']
    if m==2: s+=['adc eax,ecx']
    s+=['adc ax,-1']
    return s
while True:
    m=re.match(r'_@seek(\d+):',body[k]); j=int(m.group(1))
    if j==192: break
    mm=int(body[k+1][-1])
    bxa=int(re.match(r'add bx,(-?\d+)',body[k+5]).group(1))
    dxa=int(re.match(r'lea dx,\[bx\+(-?\d+)\]',body[k+8]).group(1))
    inc=int(re.match(r'add eax,0([0-9A-F]+)h',body[k+11]).group(1),16)
    t=tmpl(j,mm,bxa,dxa,inc)
    assert body[k:k+len(t)]==t,(j,[(a,b) for a,b in zip(body[k:k+len(t)],t) if a!=b])
    blocks.append((mm,bxa,dxa,inc))
    k+=len(t)
assert body[k:k+4]==['_@seek192:','_@seekr192:','ret','theloop ENDP'],body[k:k+4]
print(len(blocks), blocks[:3], blocks[60:68])
# C++ kBlocks
s=open('../cpp/COMAN_Data.cpp',encoding='latin-1').read()
a=s.index('kBlocks[] = {'); b=s.index('};',a)
cb=[tuple(int(x,0) for x in re.findall(r'-?0x[0-9A-Fa-f]+|-?\d+',e)) for e in re.findall(r'\{([^{}]*)\}',s[a:b])]
print('cpp',len(cb),cb[:2])
cb2=[(m,bx,dx,inc&0xffffffff) for m,bx,dx,inc in cb]
print('same as cpp:',cb2==blocks)
with open('blocks.h','w') as f:
    f.write('/* THELOOP.INC blocks: mode, bx add, dx add, eax inc */\n')
    for bl in blocks: f.write('{%d,%d,%d,0x%08Xu},\n'%bl)
