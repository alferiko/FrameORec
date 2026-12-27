"""Bake the FrameORec interface glyphs. The SteamVR icon is a separate PNG asset."""
from pathlib import Path
import struct
from PIL import Image, ImageDraw, ImageFont

out = Path(__file__).resolve().parents[1] / "recorder/ui"
out.mkdir(exist_ok=True)
letters = ''.join(chr(i) for i in [*range(32,127),*range(1040,1104)]) + 'ЁёÄÖÜäöüß°·…−—–×→←↑↓✓'
sizes = [14,16,18,20,22,24,26,30,34,40,52,68]
with (out/'type.bin').open('wb') as file:
    for size in sizes:
        font = ImageFont.truetype('Inter-SemiBold.ttf', size)
        for char in letters:
            x,y,r,b = font.getbbox(char, anchor='lm')
            w,h = r-x,b-y
            image=Image.new('L',(w,h))
            ImageDraw.Draw(image).text((-x,-y),char,font=font,anchor='lm',fill=255)
            file.write(struct.pack('<IHbbBBB',ord(char),size,x,y,w,h,round(font.getlength(char))))
            file.write(image.tobytes())
