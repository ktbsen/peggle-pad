import sys,pefile,capstone,struct,collections
pe=pefile.PE(sys.argv[1]); base=pe.OPTIONAL_HEADER.ImageBase
t=[s for s in pe.sections if s.Name.startswith(b'.text')][0]; T=t.get_data(); TV=base+t.VirtualAddress
md=capstone.Cs(capstone.CS_ARCH_X86,capstone.CS_MODE_32); md.detail=False
def dis(a,n):
    return list(md.disasm(T[a-TV:a-TV+n],a))
cmd=sys.argv[2]
if cmd=='calls':  # all call rel32 targets from range lo..hi
    lo,hi=int(sys.argv[3],16),int(sys.argv[4],16); c=collections.Counter()
    for i in dis(lo,hi-lo):
        if i.mnemonic=='call' and i.op_str.startswith('0x'): c[i.op_str]+=1
    for k,v in c.most_common(80): print(k,v)
elif cmd=='callers':
    tgt=int(sys.argv[3],16); r=[]
    for o in range(len(T)-5):
        if T[o]==0xe8 and TV+o+5+struct.unpack('<i',T[o+1:o+5])[0]==tgt: r.append(hex(TV+o))
    print(len(r), r[:80])
elif cmd=='d':
    for i in dis(int(sys.argv[3],16),int(sys.argv[4])): print(hex(i.address),i.mnemonic,i.op_str)
