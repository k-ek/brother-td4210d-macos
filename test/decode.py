"""Strictly parse rastertotd4 output and draw each label as it should look, leading edge up. Needs pymupdf only for PNG."""
import sys
def unpack(d):
    o=bytearray(); i=0
    while i<len(d):
        n=d[i]; i+=1
        if n<128: assert i+n+1<=len(d); o+=d[i:i+n+1]; i+=n+1
        elif n>128: o+=bytes([d[i]])*(257-n); i+=1
        else: raise ValueError('0x80 in packbits')
    assert len(o)==104,len(o); return bytes(o)
def parse(b):
    assert b[:350]==bytes(350) and b[350:352]==b'\x1b@','bad start'
    i=352; pages=[]; info=None; rows=[]; done=False; last=None
    while i<len(b):
        c=b[i]
        if c==0x1b:
            assert b[i+1]==0x69; k=b[i+2]
            n={0x61:1,0x21:1,0x7a:10,0x4d:1,0x64:2,0x53:0}[k]; a=b[i+3:i+3+n]; i+=3+n
            if k==0x7a: info=a
            if k==0x61: last=a[0]
        elif c==0x4d: assert b[i+1]==2; i+=2
        elif c==0x5a: rows.append(bytes(104)); i+=1
        elif c==0x67:
            assert b[i+1]==0; n=b[i+2]; rows.append(unpack(b[i+3:i+3+n])); i+=3+n
        elif c in(0x0c,0x1a):
            assert len(rows)==int.from_bytes(info[4:8],'little'),'line count'
            assert info[8]==(1 if pages else 0)
            pages.append((info,rows)); rows=[]; i+=1; done=c==0x1a
        else: raise ValueError(f'byte {c:02x} at {i}')
    assert done and not rows and last==0xff,'bad end'
    return pages
if __name__=='__main__':
    import pymupdf
    for n,(info,rows) in enumerate(parse(open(sys.argv[1],'rb').read()),1):
        px=bytearray()
        for r in rows:                       # first byte = right edge, so un-mirror
            s=''.join(f'{x:08b}' for x in r)[::-1]; px+=bytes(0 if q=='1' else 255 for q in s)
        pymupdf.Pixmap(pymupdf.csGRAY,832,len(rows),bytes(px),False).save(f'{sys.argv[2]}-{n}.png')
        used=[j for r in rows for j,x in enumerate(r) if x]
        print(f'page {n}: media {info[2]}x{info[3]} mm type {info[1]:02x}, {len(rows)} lines, inked bytes {min(used)}..{max(used)}')
