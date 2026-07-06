"""
CHECK 1: Analyze gen_leaves.py pixel output for alpha values.
CHECK 2: Analyze AtlasData.h tile (3,1) for alpha values.
"""

import random
import re

# =============================================================================
# CHECK 1: gen_leaves.py pixel analysis
# =============================================================================
random.seed(123)

alpha0 = 0
alpha_gt0 = 0
total = 0

for y in range(16):
    for x in range(16):
        cluster = ((x * 5 + y * 7) % 7) - 3
        alpha = 0xFF
        if cluster < -1:
            if random.randint(0, 3) > 1:
                alpha = 0x00
            else:
                alpha = 0x44
        elif cluster == -1:
            alpha = 0x88 if random.randint(0, 1) == 0 else 0xFF
        elif cluster == 0:
            alpha = 0xBB if random.randint(0, 3) == 0 else 0xFF
        
        total += 1
        if alpha == 0:
            alpha0 += 1
        else:
            alpha_gt0 += 1

print("=" * 60)
print("CHECK 1: gen_leaves.py pixel analysis")
print("=" * 60)
print(f"  Total pixels:     {total}")
print(f"  Alpha = 0x00:     {alpha0}")
print(f"  Alpha > 0x00:     {alpha_gt0}")
print(f"  Transparent %:    {alpha0/total*100:.1f}%")
print()

# =============================================================================
# CHECK 2: AtlasData.h tile (3,1) analysis
# =============================================================================
with open('include/AtlasData.h', 'r') as f:
    content = f.read()

# Find ATLAS_DATA array
start_marker = 'constexpr unsigned char ATLAS_DATA[16384] = {'
start_idx = content.find(start_marker)
brace_idx = content.find('{', start_idx)
end_idx = content.find('};', brace_idx)
data_section = content[brace_idx+1:end_idx]

# Parse hex values
hex_values = re.findall(r'0x([0-9A-Fa-f]{2})', data_section)
atlas_data = [int(v, 16) for v in hex_values]

print(f"AtlasData.h: parsed {len(atlas_data)} bytes")

# Tile (3,1) starts at pixel (48, 16)
tile_x = 3
tile_y = 1
pixel_offset = tile_y * 16 * 64 + tile_x * 16

tile_alpha0 = 0
tile_alpha_gt0 = 0
tile_total = 0

for ty in range(16):
    for tx in range(16):
        dst_pixel = pixel_offset + ty * 64 + tx
        dst_idx = dst_pixel * 4
        alpha = atlas_data[dst_idx + 3]
        tile_total += 1
        if alpha == 0:
            tile_alpha0 += 1
        else:
            tile_alpha_gt0 += 1

print("=" * 60)
print("CHECK 2: AtlasData.h tile (3,1) analysis")
print("=" * 60)
print(f"  Total pixels:     {tile_total}")
print(f"  Alpha = 0x00:     {tile_alpha0}")
print(f"  Alpha > 0x00:     {tile_alpha_gt0}")
print(f"  Transparent %:    {tile_alpha0/tile_total*100:.1f}%")
print()

# Show first row of tile (3,1) alpha values for visual inspection
print("First row alpha values of tile (3,1):")
for tx in range(16):
    dst_pixel = pixel_offset + 0 * 64 + tx
    dst_idx = dst_pixel * 4
    a = atlas_data[dst_idx + 3]
    print(f"  [{tx}] = 0x{a:02X}", end="")
print()
print()
