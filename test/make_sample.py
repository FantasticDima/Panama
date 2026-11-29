import zipfile, os
os.makedirs(r"C:\3ds\j2me-3ds\test\data", exist_ok=True)
p = r"C:\3ds\j2me-3ds\test\data\sample.jar"
mf = """Manifest-Version: 1.0
MIDlet-Name: Snake Deluxe
MIDlet-Vendor: Example Games
MIDlet-Version: 1.2.3
MIDlet-1: Snake Deluxe, /icon.png, com.example.snake.SnakeMidlet
MIDlet-2: Snake Options, , com.example.snake.OptionsMidlet
MicroEdition-Profile: MIDP-2.0
MicroEdition-Configuration: CLDC-1.1
Long-Attribute: first part
 second part
 third part

"""
with zipfile.ZipFile(p, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("META-INF/MANIFEST.MF", mf)
    z.writestr("com/example/snake/SnakeMidlet.class", b"\xca\xfe\xba\xbe" + b"\0"*200)
    z.writestr("res/data.bin", bytes(range(256))*40)
print("wrote", p, os.path.getsize(p))
