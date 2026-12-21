"""Small arrow to the top right (card titles of the Active page, "open its page"): white, the menu tints it.
-> Resources/Icons/open_arrow.png, embedded as open_arrow.
    python tools/open_arrow.py
"""
import os, sys
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from iris import embed, ROOT

def main():
    big = Image.new('L', (256, 256), 0)
    d = ImageDraw.Draw(big)
    d.line((48, 208, 190, 66), fill=255, width=32)
    d.line((84, 52, 220, 52), fill=255, width=32)
    d.line((204, 36, 204, 172), fill=255, width=32)
    icon = Image.new('RGBA', (32, 32), (255, 255, 255, 0))
    icon.putalpha(big.resize((32, 32), Image.LANCZOS))
    out = os.path.join(ROOT, 'Resources', 'Icons', 'open_arrow.png')
    icon.save(out, optimize=True)
    embed('open_arrow', open(out, 'rb').read())

if __name__ == '__main__':
    main()
