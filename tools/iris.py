"""Menu mascot Iris (easter egg, shows up with the blue rose).

Source: image alex generated with Gemini (background already transparent).
Crops it to the figure, scales it to 512 px height -> Resources/Icons/iris.png and embeds it into
Source/PioneerToolkit/Private/UI/PTIconData.h (replacing an older iris entry), same way as the rose layers.
    Also makes the soft sparkle iris_spark.png for her entrance.
    python tools/iris.py <source.png>
"""
import io, os, re, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEIGHT = 512

def main():
    src = Image.open(sys.argv[1]).convert('RGBA')
    l, t, r, b = src.split()[3].getbbox()
    pad = 6
    im = src.crop((max(0, l - pad), max(0, t - pad), min(src.width, r + pad), min(src.height, b + pad)))
    im = im.resize((round(im.width * HEIGHT / im.height), HEIGHT), Image.LANCZOS)
    out = os.path.join(ROOT, 'Resources', 'Icons', 'iris.png')
    im.save(out, optimize=True)
    embed('iris', open(out, 'rb').read())
    print('iris %dx%d' % (im.width, im.height))

    # soft round glow for the sparkles of her entrance (white, tinted in code)
    n = 64
    spark = Image.new('RGBA', (n, n))
    px = spark.load()
    for y in range(n):
        for x in range(n):
            d = (((x + 0.5 - n / 2) ** 2 + (y + 0.5 - n / 2) ** 2) ** 0.5) / (n / 2)
            a = max(0.0, 1.0 - d) ** 2.2
            px[x, y] = (255, 255, 255, round(255 * a))
    out = os.path.join(ROOT, 'Resources', 'Icons', 'iris_spark.png')
    spark.save(out, optimize=True)
    embed('iris_spark', open(out, 'rb').read())

def embed(name, data):
    p = os.path.join(ROOT, 'Source', 'PioneerToolkit', 'Private', 'UI', 'PTIconData.h')
    s = open(p, encoding='utf-8').read()
    s = re.sub(r'\t// %s \(tools/iris\.py\)\n.*?\t// end %s\n' % (name, name), '', s, flags=re.S)
    s = re.sub(r'\t\tif \(Name == TEXT\("%s"\)\) return [^\n]*\n' % name, '', s)
    rows = [', '.join(str(x) for x in data[i:i + 40]) for i in range(0, len(data), 40)]
    arr = '\t// %s (tools/iris.py)\n\tstatic const uint8 %s[] = {\n%s\n\t};\n\t// end %s\n' % (name, name, ',\n'.join('\t\t' + r for r in rows), name)
    find = '\t\tif (Name == TEXT("%s")) return TArrayView<const uint8>(%s, sizeof(%s));\n' % (name, name, name)
    s = s.replace('\tinline TArrayView<const uint8> Find(', arr + '\n\tinline TArrayView<const uint8> Find(', 1)
    s = s.replace('\t\treturn TArrayView<const uint8>();', find + '\t\treturn TArrayView<const uint8>();', 1)
    b = s.encode('utf-8')
    with open(p, 'r+b') as f:  # r+ (the file can be held open on Windows)
        f.write(b); f.truncate(len(b))
    print('%s: %d bytes embedded' % (name, len(data)))

if __name__ == '__main__':
    main()
