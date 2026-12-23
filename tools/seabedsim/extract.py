#!/usr/bin/env python3
"""Copies the seabed's tile layout and commit code out of LyudSeabed.cpp / LyudSeabed.h as it is (run.sh builds it
against mock.h). Each piece is found by its first line and taken to its closing brace at the same indentation."""
import re
import sys

src, hdr, out = sys.argv[1], sys.argv[2], sys.argv[3]
cpp = open(src).read().split('\n')
h = open(hdr).read().split('\n')


def block(lines, pattern, what):
    for i, line in enumerate(lines):
        if re.match(pattern, line):
            indent = line[:len(line) - len(line.lstrip('\t'))]
            if line.rstrip().endswith(';'):
                return [line]
            for j in range(i + 1, len(lines)):
                if lines[j] in (indent + '}', indent + '};'):
                    return lines[i:j + 1]
    sys.exit('seabedsim: could not find %s' % what)


parts = ['// copied out of LyudSeabed.cpp by extract.py: do not edit']
decl = []
for name in ('enum EKind', 'static constexpr int32 Variants', 'struct FBedCtx', 'struct FBedPiece', 'struct FBedTile', 'struct FBedSlot'):
    decl += block(h, r'\t' + re.escape(name) + r'\b', name)
open(out + '/seabed_decl.inc', 'w').write('\n'.join(['// copied out of LyudSeabed.h by extract.py: do not edit'] + decl) + '\n')
for name in ('uint32 TileHash(', 'struct FSeabedRng', 'float SeabedPatch(', 'const FVector2D SeabedHatch', 'constexpr double KeepClear',
             'constexpr int32 BedCacheHardMax'):
    parts += block(cpp, r'\t' + re.escape(name), name)
open(out + '/seabed_extract_ns.inc', 'w').write('\n'.join(parts) + '\n')
parts = ['// copied out of LyudSeabed.cpp by extract.py: do not edit']
for fn in ('HabitatAt', 'GroundZ', 'TileNear', 'FlatTopNow', 'LayTile', 'ReleaseTile', 'CommitBedFull', 'CommitBed'):
    parts += block(cpp, r'[A-Za-z].* ULyudSeabedComponent::' + fn + r'\(', fn)
    parts.append('')
open(out + '/seabed_extract_fn.inc', 'w').write('\n'.join(parts) + '\n')
