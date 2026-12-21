"""Read three tightly packed DX12 RGBA32F images. Standard library only.
Run: python Kerr-Auftrag/check_gpu.py <directory with s0.bin, s94.bin, disk.bin>
The data must come from the live geodesic shader, not an image or the CPU oracle.
"""
import argparse
import array
import json
import math
import statistics
import sys
from pathlib import Path

W,H = 960,540
# Engineering acceptance limits for this regression set only, in r_g, rad, 1, t_g.
LIMITS = (0.003, 0.003, 0.0001, 0.003)
REF = Path(__file__).resolve().parent / "Referenz" / "referenz.json"
F = H * math.sqrt(3) / 2
SINE, COSINE = math.sin(math.radians(74)), math.cos(math.radians(74))
A = 0.94
SIG = 400 + A*A*COSINE*COSINE
DEL = 360 + A*A
AREA = (400 + A*A)**2 - A*A*DEL*SINE*SINE
UH = 1/(1+math.sqrt(1-A*A))
RSQ = (F*math.tan(math.asin(3*math.sqrt(3*.9)/20)))**2

def kerr_escape(dx, dy):
    # Independent FP64 radial-potential test, for this inward ZAMO camera only.
    d = math.sqrt(F*F + dx*dx + dy*dy)
    L = -SINE * math.sqrt(AREA/SIG)*dx/d
    E = math.sqrt(SIG*DEL/AREA) + 40*A*L/AREA
    xi = L/E
    eta = (math.sqrt(SIG)*dy/(d*E))**2 + COSINE**2*(xi*xi/SINE**2 - A*A)
    B = xi*xi + eta
    K = (xi-A)**2 + eta
    disc = 9*K*K + 8*A*A*eta*(A*A-B)
    if disc < 0:
        return False
    denom = 3*K + math.sqrt(disc)
    if denom <= 0:
        return False
    u = 2*(B-A*A)/denom
    return .05 < u < UH and 1 + u*u*(A*A-B+u*(2*K-A*A*eta*u)) < 0

def load(path):
    if path.stat().st_size != W*H*16:
        raise ValueError(f"{path.name}: expected {W*H*16} bytes, top row first, remove row padding")
    pixels = array.array('f')
    if pixels.itemsize != 4:
        raise ValueError("32-bit IEEE floats required")
    with path.open('rb') as f:
        pixels.fromfile(f,W*H*4)
    if sys.byteorder != "little":
        pixels.byteswap()
    return pixels

def check_frame(name, data):
    nbad = nopen = ninvalid = cap = 0
    examples = []
    for y in range(H):
        dy = H/2 - y - .5
        for x in range(W):
            dx = x + .5 - W/2
            j = 4*(W*y+x)
            r, phi, g, dt = data[j:j+4]
            cap += r == 0
            if r == -2:
                nopen += 1
            invalid = (not all(map(math.isfinite,(r,phi,g,dt)))
                       or (r<0 and r not in (-1,-2))
                       or (r>0 and not (2.02359-1e-4 <= r <= 12.0001 and g>0 and dt>0))
                       or (r == -1 and abs(g) > math.pi/2 + 1e-4))
            ninvalid += invalid
            if name == 'disk':
                continue
            escape = dx*dx+dy*dy > RSQ if name=='s0' else kerr_escape(dx,dy)
            want = -1 if escape else 0
            if r != want:
                nbad += 1
                if len(examples)<5:
                    examples.append((x,y,r,want))
    print(f"{name}: shadow={cap}, unresolved={nopen}, invalid={ninvalid}",end="")
    print(f", mask_mismatch={nbad}/{W*H}" if name!='disk' else "")
    if examples:
        print("  first mask errors (x,y,actual,expected)", examples)
    return not (nbad or nopen or ninvalid)

def check_pixels(data):
    refs = json.loads(REF.read_text(encoding="utf-8"))
    if len(refs)!=36 or len({(p['x'],p['y']) for p in refs})!=36:
        raise ValueError("Expected 36 distinct reference rays")
    errors = []
    hits = 0
    for p in refs:
        x,y = p["x"],p["y"]
        j=4*(W*y+x)
        r,phi,g,dt = data[j:j+4]
        kind = 'disk' if r>0 else 'sky' if r==-1 else 'shadow' if r==0 else 'invalid'
        if kind != p["kind"]:
            print(f"  ({x},{y}) got {kind}, expected {p['kind']}")
            continue
        hits += 1
        if kind == 'disk':
            diff=(abs(r-p["r"]),abs(math.remainder(phi-p["phi"],2*math.pi)),
                  abs(g-p["g"]),abs(dt-p["dt"]))
            errors.append((x,y,diff))
    print(f"disk: class matches {hits}/36, common disk hits {len(errors)}/27")
    passed = hits==36 and len(errors)==27
    if errors:
        for i,k in enumerate(['r','phi','g','dt']):
            vals=[t[2][i] for t in errors]
            x,y,_=errors[vals.index(max(vals))]
            print(f"  abs({k} error) median {statistics.median(vals):.6g}, max {max(vals):.6g} at ({x},{y}), limit {LIMITS[i]}")
            passed = passed and all(v <= LIMITS[i] for v in vals)
    return passed

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('captures',type=Path)
    folder=parser.parse_args().captures
    passed = True
    for name in ['s0','s94','disk']:
        data=load(folder/(name+'.bin'))
        passed = check_frame(name,data) and passed
        if name=='disk':
            passed = check_pixels(data) and passed
    print("PASS" if passed else "FAIL")
    return 0 if passed else 1

if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,KeyError,EOFError) as e:
        print(f"Invalid test input: {e}",file=sys.stderr)
        sys.exit(2)
