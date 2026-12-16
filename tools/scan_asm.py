import re, json, sys
import os
SRC = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'ref', 'megamania.asm')
lines = open(SRC, 'rb').read().decode('latin-1').split('\n')

# strip comments, keep label lines and data lines
blocks = {}   # label -> list of raw data strings
order = []
cur = None
for raw in lines:
    line = raw.split(';')[0].rstrip()
    if not line.strip():
        continue
    if not line[0].isspace() and re.match(r'^[A-Za-z_][A-Za-z0-9_]*\s*$', line.strip()):
        cur = line.strip()
        order.append(cur)
        blocks[cur] = []
        continue
    if cur is not None and re.match(r'^\s*\.byte\b', line):
        blocks[cur].append(line.split('.byte', 1)[1].strip())

# parse .byte operands
def parse_bytes(exprs):
    out = []
    ok = True
    for e in exprs:
        for tok in e.split(','):
            tok = tok.strip()
            if not tok:
                continue
            if re.fullmatch(r'\$[0-9A-Fa-f]{1,2}', tok):
                out.append(int(tok[1:], 16))
            elif re.fullmatch(r'[0-9]+', tok):
                out.append(int(tok))
            else:
                ok = False
    return out, ok

if __name__ == '__main__':
    for lab in order:
        if not blocks[lab]:
            continue
        b, ok = parse_bytes(blocks[lab])
        if len(sys.argv) > 1 and sys.argv[1] not in lab:
            continue
        print(f"{lab:28s} {len(b):3d} {'ok' if ok else 'EXPR: ' + ' | '.join(blocks[lab])[:80]}")
