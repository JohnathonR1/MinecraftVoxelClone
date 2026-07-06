#!/usr/bin/env python3
"""Replace tile (2,1) in AtlasData.h with solid magenta (255,0,255,255)."""

import re

with open('include/AtlasData.h', 'r') as f:
    content = f.read()

# Parse the ATLAS_DATA array
# Find the array content between the braces
match = re.search(r'constexpr unsigned char ATLAS_DATA\[16384\] = \{(.*?)\};', content, re.DOTALL)
if not match:
    print("ERROR: Could not find ATLAS_DATA array")
    exit(1)

array_text = match.group(1)
# Split into individual hex values
values = re.findall(r'0x[0-9A-Fa-f]{2}', array_text)
print(f"Found {len(values)} values in ATLAS_DATA")

if len(values) != 16384:
    print(f"ERROR: Expected 16384 values, got {len(values)}")
    exit(1)

# Tile (2,1) starts at pixel (32, 16) in a 64x64 atlas
# Each pixel is 4 bytes (RGBA)
# Byte offset = (row * 64 + col) * 4
# For tile (2,1): start_col = 32, start_row = 16
# Tile is 16x16 pixels = 256 pixels = 1024 bytes

start_col = 2 * 16  # 32
start_row = 1 * 16  # 16
tile_size = 16

for ty in range(tile_size):
    for tx in range(tile_size):
        pixel_col = start_col + tx
        pixel_row = start_row + ty
        byte_offset = (pixel_row * 64 + pixel_col) * 4
        # Replace R, G, B, A with 255, 0, 255, 255
        values[byte_offset + 0] = '0xFF'  # R
        values[byte_offset + 1] = '0x00'  # G
        values[byte_offset + 2] = '0xFF'  # B
        values[byte_offset + 3] = '0xFF'  # A

# Rebuild the array text
# Format: 8 values per line, matching original style
new_lines = []
for i in range(0, len(values), 8):
    chunk = values[i:i+8]
    line = '    ' + ', '.join(chunk) + ','
    new_lines.append(line)

new_array = '\n'.join(new_lines)

# Replace in content
old_array_text = match.group(1)
new_content = content.replace(old_array_text, '\n' + new_array + '\n')

with open('include/AtlasData.h', 'w') as f:
    f.write(new_content)

print("Successfully patched tile (2,1) to magenta in AtlasData.h")
