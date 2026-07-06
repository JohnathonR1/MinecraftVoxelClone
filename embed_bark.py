"""
Embed bark texture into AtlasData.h at tile position (2,1).

The atlas is 64x64 pixels, 4x4 grid of 16x16 tiles.
Tile (2,1) starts at pixel (32, 16) in the atlas.
Each pixel is 4 bytes (RGBA).
Total atlas: 64 * 64 * 4 = 16384 bytes.
"""

import random
random.seed(42)

# Generate bark texture (16x16)
bark_pixels = []
for y in range(16):
    for x in range(16):
        r = 0x3D
        g = 0x28
        b = 0x14
        
        streak = ((x * 7 + y * 3) % 5) - 2
        noise = random.randint(-3, 3)
        
        r = max(0, min(255, r + streak * 4 + noise))
        g = max(0, min(255, g + streak * 3 + noise))
        b = max(0, min(255, b + streak * 2 + noise))
        
        if x % 4 == 0 or x % 4 == 1:
            r = max(0, r - 8)
            g = max(0, g - 6)
            b = max(0, b - 4)
        
        bark_pixels.extend([r, g, b, 0xFF])

# Read the current AtlasData.h
with open('include/AtlasData.h', 'r') as f:
    content = f.read()

# Find the ATLAS_DATA array
start_marker = 'constexpr unsigned char ATLAS_DATA[16384] = {'
start_idx = content.find(start_marker)
if start_idx == -1:
    print("ERROR: Could not find ATLAS_DATA array")
    exit(1)

# Find the opening brace
brace_idx = content.find('{', start_idx)
if brace_idx == -1:
    print("ERROR: Could not find opening brace")
    exit(1)

# Find the closing brace
end_idx = content.find('};', brace_idx)
if end_idx == -1:
    print("ERROR: Could not find closing brace")
    exit(1)

# Extract the data section
data_section = content[brace_idx+1:end_idx]

# Parse all hex values
import re
hex_values = re.findall(r'0x([0-9A-Fa-f]{2})', data_section)
if len(hex_values) != 16384:
    print(f"ERROR: Expected 16384 bytes, found {len(hex_values)}")
    exit(1)

# Convert to integers
atlas_data = [int(v, 16) for v in hex_values]

# Tile (2,1) starts at pixel (32, 16) in the 64x64 atlas
# Pixel offset = 16 * 64 + 32 = 1024 + 32 = 1056 pixels
# Byte offset = 1056 * 4 = 4224
tile_x = 2
tile_y = 1
pixel_offset = tile_y * 16 * 64 + tile_x * 16
byte_offset = pixel_offset * 4

print(f"Embedding bark texture at tile ({tile_x},{tile_y})")
print(f"Pixel offset: {pixel_offset}, Byte offset: {byte_offset}")

# Replace the pixels at tile (2,1) with bark texture
for ty in range(16):
    for tx in range(16):
        src_idx = (ty * 16 + tx) * 4
        dst_pixel = pixel_offset + ty * 64 + tx
        dst_idx = dst_pixel * 4
        
        atlas_data[dst_idx + 0] = bark_pixels[src_idx + 0]     # R
        atlas_data[dst_idx + 1] = bark_pixels[src_idx + 1]     # G
        atlas_data[dst_idx + 2] = bark_pixels[src_idx + 2]     # B
        atlas_data[dst_idx + 3] = bark_pixels[src_idx + 3]     # A

# Verify: check a few pixels at tile (2,1) are no longer magenta
check_pixel = pixel_offset + 0 * 64 + 0
check_idx = check_pixel * 4
print(f"Pixel at tile(2,1) top-left: R={atlas_data[check_idx]}, G={atlas_data[check_idx+1]}, B={atlas_data[check_idx+2]}, A={atlas_data[check_idx+3]}")

# Rebuild the data section
# Format as lines of 8 pixels (32 bytes) each for readability
new_data = ""
for i in range(0, 16384, 32):
    line = "    "
    for j in range(32):
        line += f"0x{atlas_data[i+j]:02X}"
        if i + j < 16383:
            line += ", "
    new_data += line + "\n"

# Rebuild the file
new_content = content[:brace_idx+1] + "\n" + new_data + content[end_idx:]

with open('include/AtlasData.h', 'w') as f:
    f.write(new_content)

print("Done! Bark texture embedded into AtlasData.h")
