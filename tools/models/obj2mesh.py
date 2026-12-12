#!/usr/bin/env python3
"""Convert a triangulated or convex-polygon OBJ into a Render3D mesh header.

Welds matching positions, computes area-weighted smooth normals and normalises
the bounding sphere. Use --flip-y for source meshes with downward Y.
Only vertex positions and faces are read, materials and texture coordinates
are ignored. Non-convex faces should be triangulated before conversion.
"""
import argparse
import math
import re
from pathlib import Path

def convert(source, output, name, flip_y=False):
    raw, faces = [], []
    for line in Path(source).read_text(encoding='utf-8', errors='replace').splitlines():
        parts = line.split()
        if not parts or parts[0].startswith('#'): continue
        if parts[0] == 'v':
            v = tuple(float(x) for x in parts[1:4])
            raw.append((v[0], -v[1] if flip_y else v[1], v[2]))
        elif parts[0] == 'f':
            f = []
            for value in parts[1:]:
                i = int(value.split('/')[0])
                if i == 0: raise ValueError('OBJ indices start at 1')
                i = i-1 if i>0 else len(raw)+i
                if i<0 or i>=len(raw): raise ValueError('Invalid face index')
                f.append(i)
            for i in range(1,len(f)-1):
                faces.append((f[0],f[i+1],f[i]) if flip_y else (f[0],f[i],f[i+1]))
    if not raw or not faces: raise ValueError('OBJ needs vertices and faces')
    unique, lookup, remap = [], {}, []
    for v in raw:
        key = tuple(round(x,6) for x in v)
        if key not in lookup: lookup[key] = len(unique); unique.append(v)
        remap.append(lookup[key])
    faces = [tuple(remap[i] for i in f) for f in faces]
    faces = [f for f in faces if len(set(f))==3]
    if len(unique)>65535: raise ValueError('Mesh exceeds 16-bit index limit')
    low=[min(v[i] for v in unique) for i in range(3)]
    high=[max(v[i] for v in unique) for i in range(3)]
    center=[(a+b)/2 for a,b in zip(low,high)]
    scale=max(math.dist(v,center) for v in unique)
    if not scale: raise ValueError('Zero-size mesh')
    verts=[tuple((v[i]-center[i])/scale for i in range(3)) for v in unique]
    normals=[[0.,0.,0.] for _ in verts]
    for a,b,c in faces:
        ab=[verts[b][i]-verts[a][i] for i in range(3)]
        ac=[verts[c][i]-verts[a][i] for i in range(3)]
        n=(ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0])
        for i in (a,b,c):
            for j in range(3): normals[i][j]+=n[j]
    identifier=re.sub(r'\W','_',name)
    if not identifier or identifier[0].isdigit(): identifier='mesh_'+identifier
    lines=['// Generated from '+Path(source).name+' by tools/models/obj2mesh.py', '#pragma once', '#include <Render3D.h>', '',f'static const render3d::Vertex {identifier}Vertices[] = {{']
    for v,n in zip(verts,normals):
        length=math.sqrt(sum(x*x for x in n)) or 1
        fmt=lambda x:f'{x:.6f}f'
        lines.append('    {{'+','.join(map(fmt,v))+'},{'+','.join(fmt(x/length) for x in n)+'}},')
    lines+=['};',f'static const render3d::Triangle {identifier}Triangles[] = {{']
    lines+=['    {'+','.join(map(str,f))+'},' for f in faces]
    lines+=['};',f'static const render3d::Mesh {identifier} = {{{identifier}Vertices, {len(verts)}, {identifier}Triangles, {len(faces)}}};','']
    Path(output).write_text('\n'.join(lines),encoding='utf-8')
    print(f'{name}: {len(verts)} vertices, {len(faces)} triangles')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input'); parser.add_argument('output'); parser.add_argument('--name',default='model')
    parser.add_argument('--flip-y',action='store_true')
    args=parser.parse_args(); convert(args.input,args.output,args.name,args.flip_y)
