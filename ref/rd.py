import sys
p='/opt/data/megamania-ios/ref/megamania.asm'
a=int(sys.argv[1]); b=int(sys.argv[2])
L=open(p,'rb').read().decode('latin-1').split('\n')
for i in range(a-1, min(b, len(L))):
    print(f"{i+1}: {L[i]}")
