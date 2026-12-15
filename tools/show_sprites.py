import sys
sys.path.insert(0, '/opt/data/megamania-ios/tools')
import scan_asm as S
from scan_asm import blocks, parse_bytes

names = ['Hamburgers_0','Hamburgers_1','Hamburgers_2','Cookies_0','Cookies_1','Cookies_2','Bugs_0','Bugs_1','Bugs_2',
         'RadialTires_0','RadialTires_1','RadialTires_2','Diamonds_0','SteamIrons_0','BowTies_0','SpaceDice','BlasterGraphics']
for n in names:
    b, ok = parse_bytes(blocks[n])
    print('==', n, len(b), 'rows')
    for v in b:
        print('   ' + ''.join('#' if (v >> (7 - i)) & 1 else '.' for i in range(8)))
