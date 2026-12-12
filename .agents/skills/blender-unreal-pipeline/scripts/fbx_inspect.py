"""Print FBX UnitScaleFactor and the Lcl transforms of chosen nodes (binary FBX only).
Usage: python fbx_inspect.py file.fbx [file2.fbx ...] [--nodes root,Bone_A,Bone_B] [--check]
Expect UnitScaleFactor 1 and root Lcl Scaling absent (=1).

--check  Read-only gate. Lists every model node with its class, flags problems and
         predicts the Unreal bone list. Exit code 1 if any ERROR.
         ERROR: UnitScaleFactor not 1; Lcl Scaling not 1 on any node (the default
                FBX_SCALE_NONE in a meter scene hides scale 100 here); UCX_/UBX_/UCP_/USP_
                object with no render mesh of that name.
         WARN:  `_end` leaf bones; armature object that will become an extra root bone;
                bone renamed with a 1 suffix (root1).
         The bone-list prediction follows the legacy FbxFactory import measured in UE 5.8.3
         (an armature Null named exactly `Armature` is dropped, any other name becomes a bone).
Run with `python -I` so nothing next to the FBX can shadow the standard library."""
import re, struct, sys, zlib
def read_node(b, p, ver):
    if ver >= 7500:
        end, nprops, plen, nl = struct.unpack_from('<QQQB', b, p); p += 25
    else:
        end, nprops, plen, nl = struct.unpack_from('<IIIB', b, p); p += 13
    if end == 0: return None, p
    name = b[p:p+nl].decode(); p += nl
    props = []
    pe = p + plen
    for _ in range(nprops):
        t = chr(b[p]); p += 1
        if t == 'S' or t == 'R':
            l = struct.unpack_from('<I', b, p)[0]; p += 4
            v = b[p:p+l]; p += l
            props.append(v.decode('utf-8', 'replace') if t == 'S' else None)
        elif t == 'I': props.append(struct.unpack_from('<i', b, p)[0]); p += 4
        elif t == 'L': props.append(struct.unpack_from('<q', b, p)[0]); p += 8
        elif t == 'D': props.append(struct.unpack_from('<d', b, p)[0]); p += 8
        elif t == 'F': props.append(struct.unpack_from('<f', b, p)[0]); p += 4
        elif t == 'Y': props.append(struct.unpack_from('<h', b, p)[0]); p += 2
        elif t == 'C': props.append(b[p]); p += 1
        elif t in 'dilfb':
            n, enc, cl = struct.unpack_from('<III', b, p); p += 12 + cl; props.append(None)
        else: raise Exception(t)
    p = pe
    kids = []
    while p < end:
        k, p = read_node(b, p, ver)
        if k is None: break
        kids.append(k)
    return (name, props, kids), end
def parse(path):
    with open(path, 'rb') as f: b = f.read()
    if not b.startswith(b'Kaydara FBX Binary'):
        raise SystemExit(f'{path}: not a binary FBX (ASCII FBX is not supported)')
    ver = struct.unpack_from('<I', b, 23)[0]
    p = 27; top = []
    while p < len(b):
        n, p = read_node(b, p, ver)
        if n is None: break
        top.append(n)
    return top
def find(nodes, name):
    for n in nodes:
        if n[0] == name: yield n
        yield from find(n[2], name)
def unit_scale(top):
    out = {}
    for g in find(top, 'GlobalSettings'):
        for p70 in g[2]:
            for P in p70[2]:
                if P[1] and P[1][0] in ('UnitScaleFactor', 'OriginalUnitScaleFactor'): out[P[1][0]] = P[1][4]
    return out
def models(top):
    """id -> dict(name, cls, trs) for every Model node."""
    out = {}
    for m in find(top, 'Model'):
        trs = {}
        for p70 in m[2]:
            if p70[0] == 'Properties70':
                for P in p70[2]:
                    if P[1] and P[1][0] in ('Lcl Scaling', 'Lcl Translation', 'Lcl Rotation'):
                        trs[P[1][0]] = P[1][4:7]
        out[m[1][0]] = dict(name=m[1][1].split('\x00')[0], cls=m[1][2], trs=trs)
    return out
def parents(top, ids):
    """child model id -> parent model id (0 = scene root), from object-object connections."""
    par = {}
    for c in find(top, 'C'):
        # Bones are also linked to skin clusters; keep only model-to-model (or scene root) links.
        if c[1] and c[1][0] == 'OO' and c[1][1] in ids and (c[1][2] in ids or c[1][2] == 0):
            par[c[1][1]] = c[1][2]
    return par
COLL = re.compile(r'^(UCX|UBX|UCP|USP)_(.+?)(_\d+)?$')
def check(path, top):
    errors, warns = [], []
    us = unit_scale(top).get('UnitScaleFactor')
    if us is None or abs(us - 1.0) > 1e-4:
        errors.append(f'UnitScaleFactor {us} (expected 1: author in cm, Unit Scale 0.01)')
    ms = models(top); par = parents(top, ms)
    kids = {}
    for i, p in par.items(): kids.setdefault(p, []).append(i)
    print('  nodes:')
    for i, m in ms.items():
        s = m['trs'].get('Lcl Scaling')
        flag = ''
        if s is not None and any(abs(v - 1.0) > 1e-4 for v in s):
            errors.append(f"{m['name']} ({m['cls']}) Lcl Scaling {list(s)}"); flag = '  <- scale'
        print(f"    {m['cls']:9} {m['name']}{flag}")
    names = {m['name'] for m in ms.values() if m['cls'] != 'LimbNode'}
    for m in ms.values():
        g = COLL.match(m['name'])
        if m['cls'] == 'Mesh' and g and g.group(2) not in names:
            errors.append(f"{m['name']}: no render mesh named '{g.group(2)}' (collision would import as geometry or be dropped)")
    # Predict the Unreal skeleton per armature: a Null whose children are LimbNodes.
    for i, m in ms.items():
        bones = [k for k in kids.get(i, []) if ms[k]['cls'] == 'LimbNode']
        if m['cls'] != 'Null' or not bones: continue
        seq = [] if m['name'] == 'Armature' else [m['name']]
        if seq: warns.append(f"armature object '{m['name']}' becomes the root bone (only 'Armature' is dropped); "
                             "fine for Layout B (object 'root', no bone 'root'), otherwise an extra bone")
        def walk(k):
            seq.append(ms[k]['name'])
            for c in kids.get(k, []):
                if ms[c]['cls'] == 'LimbNode': walk(c)
        for k in bones: walk(k)
        seen, pred = set(), []
        for n in seq:
            if n in seen:
                warns.append(f"bone '{n}' duplicates the armature object name and will become '{n}1'"); n += '1'
            seen.add(n); pred.append(n)
        leaf = [n for n in pred if n.endswith('_end')]
        if leaf: warns.append(f'{len(leaf)} `_end` leaf bones: export with add_leaf_bones=False')
        print(f"  predicted Unreal bones ({len(pred)}): {pred}")
    for e in errors: print('  ERROR', e)
    for w in warns: print('  WARN ', w)
    print('  RESULT', 'FAIL' if errors else 'OK')
    return not errors
def main(args):
    nodes = ('root',)
    do_check = '--check' in args
    if do_check: args.remove('--check')
    if '--nodes' in args:
        i = args.index('--nodes'); nodes = tuple(args[i+1].split(',')); del args[i:i+2]
    ok = True
    for path in args:
        top = parse(path)
        print('==', path)
        for k, v in unit_scale(top).items(): print('  ', k, v)
        for m in models(top).values():
            if m['name'] in nodes:
                for k in ('Lcl Translation', 'Lcl Rotation', 'Lcl Scaling'):
                    if k in m['trs']: print('  ', m['name'], k, list(m['trs'][k]))
        if do_check: ok = check(path, top) and ok
    return 0 if ok else 1
if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
