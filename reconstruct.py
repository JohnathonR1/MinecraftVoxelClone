import os
with open("c:/Everything/CodeProjects/Minecraft/src/main.cpp", "r") as f:
    content = f.read()
lines = content.split(chr(10))
base = chr(10).join(lines[:-1])
tail = """
