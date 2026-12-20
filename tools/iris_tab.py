"""(Not used right now: the Iris page has no sidebar button, alex 19.12.2026.) Sidebar icon of the Iris page: her head (from Resources/Icons/iris.png) in white with soft shading,
the menu tints it grey / white like the other tab icons. -> Resources/Icons/iris_tab.png, embedded as iris_tab.
    python tools/iris_tab.py
"""
import os, sys
from PIL import Image, ImageOps
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from iris import embed, ROOT

def main():
    im = Image.open(os.path.join(ROOT, 'Resources', 'Icons', 'iris.png')).convert('RGBA')
    head = im.crop((15, 0, 315, 300))
    alpha = head.split()[3]
    gray = ImageOps.grayscale(head)
    # alpha * (0.25 + 1.2 * brightness): dark lines (eyes, hair) stay visible inside the white shape
    mask = Image.eval(gray, lambda v: min(255, int(0.25 * 255 + 1.2 * v)))
    mask = Image.composite(mask, Image.new('L', head.size, 0), alpha)
    mask = Image.frombytes('L', head.size, bytes(int(a * m / 255) for a, m in zip(alpha.tobytes(), mask.tobytes())))
    icon = Image.new('RGBA', head.size, (255, 255, 255, 0))
    icon.putalpha(mask)
    icon = icon.resize((64, 64), Image.LANCZOS)
    out = os.path.join(ROOT, 'Resources', 'Icons', 'iris_tab.png')
    icon.save(out, optimize=True)
    embed('iris_tab', open(out, 'rb').read())

if __name__ == '__main__':
    main()
