import subprocess
import time
import sys

# Start the game with input piped in
# We'll select world 0 (first available) and then let it run
proc = subprocess.Popen(
    [r'c:\Everything\CodeProjects\Minecraft\MinecraftVoxelEngine.exe'],
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=subprocess.STDOUT,
    cwd=r'c:\Everything\CodeProjects\Minecraft',
    text=True,
    bufsize=1
)

# Wait for the world selection prompt
time.sleep(1)

# Send "0" to select the first world
proc.stdin.write("0\n")
proc.stdin.flush()

# Wait for the game to start and run for a bit
time.sleep(5)

# Try to terminate gracefully
proc.terminate()

# Get all output
output = proc.stdout.read()
print(output)
