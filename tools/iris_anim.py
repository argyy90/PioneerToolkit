"""Iris animations (easter egg): GIFs from alex -> cut out -> sprite sheets embedded in the DLL.

    python tools/iris_anim.py <gif folder> [cache folder]

The GIFs (640x360, 30 frames, 10 fps, light background) are named after what she does:
    winken, Iris sprechen, spricht und huepft vor freude, gehen, gehen gluecklich, hinsetzen muede, stolpern hinfallen,
    erschrecken springt dabei, tuer iris kommt, erwachsen klatscht
Each frame is cut out with rembg (model isnet-anime, pip install "rembg[cpu]"), the light fringe is taken off,
then the frames of one animation go into one sheet (6 columns, 2 px gap so frames do not bleed into each other),
reduced to 256 colors (palette PNG, ~270 KB per sheet) and embedded into
Source/PioneerToolkit/Private/UI/PTIrisAnimData.h. Cut frames are kept in the cache folder (cutting takes minutes).
Two scenes: she gets a fright and jumps (power outage), a door opens and she comes out.
Wave is kept at full size (she waves next to the menu window, up to the window height); the others at 60 %.
"""
import difflib, io, os, sys, glob, unicodedata
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COLS, GAP = 6, 2
# order = EPTIrisClip in SPTIrisBuddy.h
CLIPS = [  # key, GIF name (without umlauts, lower case), sheet scale
    ('wave', 'winken', 1.0),
    ('talk', 'iris sprechen', 0.6),
    ('joy', 'spricht und hupft vor freude', 0.6),
    ('walk', 'gehen', 0.6),
    ('walk_happy', 'gehen glucklich', 0.6),
    ('sit', 'hinsetzen mude', 0.6),
    ('trip', 'stolpern hinfallen', 0.6),
    ('startle', 'erschrecken springt dabei', 0.6),
    ('door', 'tur irs kommt', 0.6),  # scene: a door opens and she comes out (door kept, see SCENES)
    ('clap', 'erwachsen klatscht', 0.6),  # scene: grown-up Iris claps, balloons and confetti (game completed)
]
# GIFs with more than Iris in them: everything that differs from the light background stays (the door), the floor
# shadow stays soft. Her feet are taken from her last frame (she walks on from there).
SCENES = {'door', 'clap'}

def plain(s):
    s = unicodedata.normalize('NFKD', s).encode('ascii', 'ignore').decode().lower()
    return ''.join(c for c in s if c.isalpha())

def cut_frames(gif, key, cache):
    paths = [os.path.join(cache, '%s_%02d.png' % (key, i)) for i in range(30)]
    mask_path = os.path.join(cache, '%s_iris_last.png' % key)  # scenes: Iris alone in the last frame
    if all(os.path.exists(p) for p in paths) and (key not in SCENES or os.path.exists(mask_path)):
        return [Image.open(p) for p in paths]
    from rembg import remove, new_session
    session = new_session('isnet-anime')
    im = Image.open(gif)
    out = []
    for i in range(im.n_frames):
        im.seek(i)
        fr = im.convert('RGB')
        a = np.asarray(remove(fr, session=session, only_mask=True), dtype=np.float32) / 255.0
        rgb = np.asarray(fr, dtype=np.float32)
        border = np.concatenate([rgb[:4].reshape(-1, 3), rgb[-4:].reshape(-1, 3), rgb[:, :4].reshape(-1, 3), rgb[:, -4:].reshape(-1, 3)])
        bg = np.median(border, axis=0)
        a = np.clip((a - 0.06) / 0.88, 0, 1)
        if key in SCENES:
            if i == im.n_frames - 1: Image.fromarray((a * 255).astype(np.uint8), 'L').save(mask_path)
            import cv2
            from scipy.ndimage import binary_fill_holes, label
            d = np.sqrt(((rgb - bg) ** 2).sum(-1))
            sat = rgb.max(-1) - rgb.min(-1)
            other = np.clip((d - 26) / 30, 0, 1) * np.clip((sat - 6) / 10 + (d > 60), 0, 1)
            other = cv2.morphologyEx(other.astype(np.float32), cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
            fg = np.maximum(a, other)
            # near-white, colourless bits outside Iris herself (streamers, light gaps) are background too
            pale = np.clip((rgb.min(-1) - 200) / 25, 0, 1) * np.clip((22 - sat) / 10, 0, 1)
            fg = np.maximum(a, fg * (1 - pale * (a < 0.5)))
            # bigger patches that look exactly like the backdrop are backdrop, even where the anime mask grabbed them
            bgish = label((d < 18) & (fg > 0.1))
            if bgish[1]:
                bs = np.bincount(bgish[0].ravel()); big = bs > 60; big[0] = False
                fg = fg * (1 - big[bgish[0]])
            # light spots inside things (balloon highlights, white gloves) are not background: fill enclosed holes
            # only small holes: a big enclosed light area (open doorway, space between balloon strings) is background
            holes = binary_fill_holes(fg > 0.5) & ~(fg > 0.5)
            lab, n = label(holes)
            if n:
                sizes = np.bincount(lab.ravel())
                small = sizes < 350; small[0] = False
                fg = np.maximum(fg, small[lab].astype(np.float32))
            drop = np.clip((bg.mean() - rgb.mean(-1)) / bg.mean(), 0, 1)
            shadow = cv2.GaussianBlur((np.clip(drop * 2.2, 0, 0.45) * (1 - fg)).astype(np.float32), (5, 5), 0)
            alpha = fg + shadow * (1 - fg)
            fm = np.maximum(fg, 1e-3)[..., None]
            dec = np.clip((rgb - (1 - fm) * bg) / fm, 0, 255) * (fg / np.maximum(alpha, 1e-3))[..., None]
            a = alpha
        else:
            am = np.maximum(a, 1e-3)[..., None]
            dec = np.clip((rgb - (1 - am) * bg) / am, 0, 255)  # light fringe off
        f = Image.fromarray(np.dstack([dec, a * 255]).astype(np.uint8), 'RGBA')
        if i < len(paths): f.save(paths[i])
        out.append(f)
    return out

def main():
    src = sys.argv[1]
    cache = sys.argv[2] if len(sys.argv) > 2 else os.path.join(src, 'cut')
    os.makedirs(cache, exist_ok=True)
    gifs = {plain(os.path.splitext(os.path.basename(g))[0]): g for g in glob.glob(os.path.join(src, '*.gif'))}
    arrays, table = [], []
    for key, name, sc in CLIPS:
        # closest file name (umlauts may be lost on the way: "hupft", "h_pft")
        best = max(gifs, key=lambda n: difflib.SequenceMatcher(None, n, plain(name)).ratio())
        if difflib.SequenceMatcher(None, best, plain(name)).ratio() < 0.8: sys.exit('missing GIF: ' + name)
        gif = gifs[best]
        frames = cut_frames(gif, key, cache)
        bb = None
        for f in frames:
            cut = 40 if key in SCENES else 8  # scenes: faint floor shadow specks do not widen the frame
            b = f.split()[3].point(lambda v, c=cut: 255 if v > c else 0).getbbox()
            bb = b if bb is None else (min(bb[0], b[0]), min(bb[1], b[1]), max(bb[2], b[2]), max(bb[3], b[3]))
        # her feet in the first frame (standing; scenes: in the last frame): bottom of the solid part, middle of the figure
        feet_from = Image.open(os.path.join(cache, '%s_iris_last.png' % key)) if key in SCENES else frames[0].split()[3]
        solid = feet_from.point(lambda v: 255 if v > 128 else 0).getbbox()
        feet_x, feet_y = (solid[0] + solid[2]) / 2.0, float(solid[3])
        W, H = round(640 * sc), round(360 * sc)
        x0, y0 = int(bb[0] * sc), int(bb[1] * sc)
        x1, y1 = min(W, int(bb[2] * sc + 0.999)), min(H, int(bb[3] * sc + 0.999))
        fw, fh = x1 - x0, y1 - y0
        rows = (len(frames) + COLS - 1) // COLS
        sheet = Image.new('RGBA', (COLS * (fw + GAP) - GAP, rows * (fh + GAP) - GAP), (0, 0, 0, 0))
        for i, f in enumerate(frames):
            s = f.resize((W, H), Image.LANCZOS).crop((x0, y0, x1, y1))
            sheet.paste(s, ((i % COLS) * (fw + GAP), (i // COLS) * (fh + GAP)))
        q = sheet.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG)
        b = io.BytesIO(); q.save(b, 'PNG', optimize=True)
        data = b.getvalue()
        rows_txt = ',\n'.join('\t\t' + ','.join(str(x) for x in data[i:i + 60]) for i in range(0, len(data), 60))
        arrays.append('\tstatic const uint8 %s[] = {\n%s\n\t};\n' % (key, rows_txt))
        # frame offset and size in GIF pixels (640 x 360), feet in GIF pixels
        table.append('\t\t{ %s, sizeof(%s), %d, %d, %d, %d, %d, %d, %.4ff, %.1ff, %.1ff, %.1ff, %.1ff },' % (
            key, key, sheet.width, sheet.height, fw, fh, COLS, len(frames), sc, x0 / sc, y0 / sc, feet_x, feet_y))
        print('%-10s sheet %dx%d frame %dx%d %d KB feet %.0f,%.0f' % (key, sheet.width, sheet.height, fw, fh, len(data) // 1024, feet_x, feet_y))
    out = os.path.join(ROOT, 'Source', 'PioneerToolkit', 'Private', 'UI', 'PTIrisAnimData.h')
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('#pragma once\n// Generated by tools/iris_anim.py - Iris animation sheets (palette PNGs). Do not edit by hand.\n'
                '#include "CoreMinimal.h"\n\nnamespace PTIrisAnimData\n{\n')
        f.write('\t/** one animation: sheet of Frames pictures (Cols per row, 2 px gap), 10 fps */\n'
                '\tstruct FClip\n\t{\n\t\tconst uint8* Png; int32 PngSize;\n\t\tint32 SheetW, SheetH, FrameW, FrameH, Cols, Frames;\n'
                '\t\tfloat Scale;        // sheet pixels per GIF pixel\n'
                '\t\tfloat OffX, OffY;   // top left of every frame in GIF pixels (640 x 360)\n'
                '\t\tfloat FeetX, FeetY; // her feet in the first frame, GIF pixels\n\t};\n\n')
        f.write('\n'.join(arrays))
        f.write('\n\tstatic const FClip Clips[] =\n\t{\n%s\n\t};\n}\n' % '\n'.join(table))
    print('written', out, os.path.getsize(out) // 1024, 'KB')

if __name__ == '__main__':
    main()
