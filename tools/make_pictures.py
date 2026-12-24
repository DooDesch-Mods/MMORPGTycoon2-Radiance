"""Makes docs/before-after.png and listing/cover.png from pairs of the lab. make_pictures.py FOLDER TAG   Needs TAG_mushroom, TAG_hill and TAG_coast, each _off and _on, in 1920x1080."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
folder, tag = Path(sys.argv[1]), sys.argv[2]
FREE = (16, 215, 1540, 947)      # the part of the picture without panels of the game
FONTS = Path('C:/Windows/Fonts')


def picture(view, side):
    return Image.open(folder / f'{tag}_{view}_{side}.png').convert('RGB')


def before_after():
    width, height, gap = 960, 461, 6
    sheet = Image.new('RGB', (2 * width + gap, 2 * height + gap), (255, 255, 255))
    for row, view in enumerate(('mushroom', 'hill')):
        for column, side in enumerate(('off', 'on')):
            part = picture(view, side).crop(FREE).resize((width, height), Image.LANCZOS)
            sheet.paste(part, (column * (width + gap), row * (height + gap)))
    (ROOT / 'docs').mkdir(exist_ok=True)
    sheet.save(ROOT / 'docs/before-after.png', optimize=True)


def cover():
    size, split = (1280, 720), 850
    part = (16, 215, 1318, 947)
    without, lit = (picture('mushroom', side).crop(part).resize(size, Image.LANCZOS) for side in ('off', 'on'))
    image = lit.copy()
    image.paste(without.crop((0, 0, split, 720)), (0, 0))
    shade = Image.linear_gradient('L').rotate(-90)      # bright on the left
    shade = shade.resize((160, 720)).point(lambda v: v * 238 // 255)
    dark = Image.new('RGB', size, (13, 27, 38))
    mask = Image.new('L', size, 0)
    mask.paste(238, (0, 0, 400, 720))
    mask.paste(shade, (400, 0))
    image = Image.composite(dark, image, mask)
    draw = ImageDraw.Draw(image)
    font = lambda name, points: ImageFont.truetype(str(FONTS / name), points)
    draw.line((split, 0, split, 720), fill=(255, 255, 255), width=4)
    draw.text((60, 60), 'MMORPG TYCOON 2', font=font('segoeui.ttf', 26), fill=(160, 180, 195))
    draw.text((56, 100), 'RADIANCE', font=font('segoeuib.ttf', 84), fill=(255, 205, 95))
    draw.text((60, 225), 'New light for your world.', font=font('seguisb.ttf', 29), fill=(240, 245, 248))
    for x, label, anchor in ((split - 18, 'Before', 'rs'), (split + 18, 'After', 'ls')):
        draw.text((x, 696), label, font=font('segoeuib.ttf', 30), fill=(255, 255, 255), anchor=anchor, stroke_width=3, stroke_fill=(13, 27, 38))
    image.save(ROOT / 'listing/cover.png', optimize=True)


def comparisons():
    """One picture per side for the before and after slider of a store page."""
    for view in ('mushroom', 'hill', 'coast'):
        for side in ('off', 'on'):
            picture(view, side).crop(FREE).save(ROOT / f'listing/{view}_{side}.png', optimize=True)


before_after()
cover()
comparisons()
print('info: docs/before-after.png and the pictures in listing written')
