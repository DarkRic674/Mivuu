#!/usr/bin/env python3
# Baut home.c und packt es als 3GX-Datei nach romfs/home.3gx. Aufruf: build.py <gcc-Prefix>
import os, struct, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
pre, out = (sys.argv[1] if len(sys.argv) > 1 else 'arm-none-eabi-'), '/tmp/home'
subprocess.check_call([pre + 'gcc', '-march=armv6k', '-mfloat-abi=soft', '-marm', '-Os', '-Wall', '-ffreestanding', '-fno-builtin', '-fno-tree-loop-distribute-patterns', '-nostdlib',
                       '-Wl,-T,' + here + '/home.ld', '-Wl,--build-id=none', here + '/home.c', '-o', out + '.elf', '-lgcc'])
subprocess.check_call([pre + 'objcopy', '-O', 'binary', out + '.elf', out + '.bin'])
code = open(out + '.bin', 'rb').read()
code += bytes(-len(code) % 4)
syms = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.check_output([pre + 'nm', out + '.elf'], text=True).splitlines() if len(l.split()) == 3}
bss = 0 # liegt in den eigenen Seiten
strings = [b'Z1qwer\0', b'Mivuu HOME-Taste\0', b'HOME fuehrt zu Mivuu\0', b'\0']
HEAD, at, refs = 148, 148, [] # Format 0002: das lesen alle Luma-Versionen ab 13.0, 0003 nur die Entwicklerversion
for s in strings: refs += [len(s), at]; at += len(s)
at += -at % 16
load = struct.pack('<32I', 0xE3A00000, 0xE12FFF1E, *[0xE320F000] * 30) # Luma verlangt eine Ladefunktion: hier nur "return 0"
loadAt, codeAt = at, at + len(load)
flags = 1 | 1 << 1 | 1 << 2 | 1 << 6 | 2 << 4 # eigene Lade- und Auslagerfunktion, 2 MiB, Ereignisse egal, Konsole und Emulator
h = b'3GX$0002' + struct.pack('<II', 1, 0) + struct.pack('<8I', *refs) + struct.pack('<10I', flags, 0, *[0] * 8)
h += struct.pack('<10I', codeAt, codeAt + len(code), codeAt + len(code), len(code), 0, 0, max(bss, 0), loadAt, loadAt, loadAt) + struct.pack('<5I', *[0] * 5)
assert len(h) == HEAD
f = (h + b''.join(strings)).ljust(loadAt, b'\0') + load + code
open(here + '/../romfs/home.3gx', 'wb').write(f)
print('home.3gx:', len(f), 'Bytes, Code', len(code), ', bss', bss)
