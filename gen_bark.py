import random
random.seed(42)

pixels = []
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
        
        pixels.extend([r, g, b, 0xFF])

# Output as a single C array initializer line
result = ""
for i in range(0, 1024, 4):
    result += f"0x{pixels[i]:02X}, 0x{pixels[i+1]:02X}, 0x{pixels[i+2]:02X}, 0x{pixels[i+3]:02X}, "
print(result)
