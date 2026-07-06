"""
Generate a procedural leaves texture (16x16) for the atlas.

Produces a dark green base with lighter green highlights
and an irregular leaf-cluster appearance.
Outputs a C array initializer line for embedding.

Now includes alpha transparency: darker/shadow areas become
transparent for a cutout foliage effect.
"""

import random
random.seed(123)  # Fixed seed for reproducibility

pixels = []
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
        
        pixels.extend([r, g, b, alpha])

# Output as a single C array initializer line
result = ""
for i in range(0, 1024, 4):
    result += f"0x{pixels[i]:02X}, 0x{pixels[i+1]:02X}, 0x{pixels[i+2]:02X}, 0x{pixels[i+3]:02X}, "
print(result)
