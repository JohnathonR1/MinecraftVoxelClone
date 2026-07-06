"""
Embed leaves texture into AtlasData.h at tile position (3,1).

The atlas is 64x64 pixels, 4x4 grid of 16x16 tiles.
Tile (3,1) starts at pixel (48, 16) in the atlas.
Each pixel is 4 bytes (RGBA).
Total atlas: 64 * 64 * 4 = 16384 bytes.

Tile (3,1) was previously marked as "reserved" - unused.
"""

import random
random.seed(123)

# Generate leaves texture (16x16)
leaves_pixels = []
for y in range(16):
    for x in range(16):
        # Dark green base
        r = 0x2A
        g = 0x6E
        b = 0x1A
        
        # Create leaf-cluster pattern using noise and position
        cluster = ((x * 5 + y * 7) % 7) - 3
        noise = random.randint(-4, 4)
        
        # Lighter green highlights on some clusters
        if cluster > 1:
            r = min(255, r + 20 + noise)
            g = min(255, g + 35 + noise)
            b = min(255, b + 10 + noise)
        elif cluster < -1:
            # Darker shadow areas
            r = max(0, r - 10 + noise)
            g = max(0, g - 15 + noise)
            b = max(0, b - 8 + noise)
        else:
            # Mid-tone with noise
            r = max(0, min(255, r + noise))
            g = max(0, min(255, g + noise))
            b = max(0, min(255, b + noise))
        
        # Add some small bright spots (leaf highlights)
        if random.randint(0, 10) > 8:
            r = min(255, r + 25)
            g = min(255, g + 40)
            b = min(255, b + 15)
        
        # Clamp all values
        r = max(0, min(255, r))
        g = max(0, min(255, g))
        b = max(0, min(255, b))
        
        # --- Alpha channel: transparent gaps in shadow areas ---
        # cluster < -1 (shadow areas) → transparent gaps
        # cluster > 1 (highlights) → fully opaque
        # Mid-tones → semi-transparent edge
        alpha = 0xFF
        if cluster < -1:
            # Shadow areas: mostly transparent with some variation
            if random.randint(0, 3) > 1:
                alpha = 0x00  # Fully transparent gap
            else:
                alpha = 0x44  # Semi-transparent
        elif cluster == -1:
            # Edge of shadow: partially transparent
            alpha = 0x88 if random.randint(0, 1) == 0 else 0xFF
        elif cluster == 0:
            # Mid-tone: mostly opaque with some transparency
            alpha = 0xBB if random.randint(0, 3) == 0 else 0xFF
        # cluster > 0: fully opaque (highlights and bright areas)
        
        leaves_pixels.extend([r, g, b, alpha])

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

# Tile (3,1) starts at pixel (48, 16) in the 64x64 atlas
# Pixel offset = 16 * 64 + 48 = 1024 + 48 = 1072 pixels
# Byte offset = 1072 * 4 = 4288
tile_x = 3
tile_y = 1
pixel_offset = tile_y * 16 * 64 + tile_x * 16
byte_offset = pixel_offset * 4

print(f"Embedding leaves texture at tile ({tile_x},{tile_y})")
print(f"Pixel offset: {pixel_offset}, Byte offset: {byte_offset}")

# Replace the pixels at tile (3,1) with leaves texture
for ty in range(16):
    for tx in range(16):
        src_idx = (ty * 16 + tx) * 4
        dst_pixel = pixel_offset + ty * 64 + tx
        dst_idx = dst_pixel * 4
        
        atlas_data[dst_idx + 0] = leaves_pixels[src_idx + 0]     # R
        atlas_data[dst_idx + 1] = leaves_pixels[src_idx + 1]     # G
        atlas_data[dst_idx + 2] = leaves_pixels[src_idx + 2]     # B
        atlas_data[dst_idx + 3] = leaves_pixels[src_idx + 3]     # A

# Verify: check a few pixels at tile (3,1)
check_pixel = pixel_offset + 0 * 64 + 0
check_idx = check_pixel * 4
print(f"Pixel at tile(3,1) top-left: R={atlas_data[check_idx]}, G={atlas_data[check_idx+1]}, B={atlas_data[check_idx+2]}, A={atlas_data[check_idx+3]}")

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

print("Done! Leaves texture embedded into AtlasData.h")
