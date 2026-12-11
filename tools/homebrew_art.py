"""Render consistent console packaging from retained artwork/layout.json inputs.

No ROM data is modified. Run from any directory with Python and Pillow.
The same renderer is shared by the NES, SNES, Mega Drive and Sega projects.
"""
from pathlib import Path
import json
from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT = Path(__file__).resolve().parents[1]
RESAMPLE = Image.Resampling.LANCZOS
PALETTES = {
    'nes': ('#111117', '#e9e4d6', '#e64f51'),
    'snes': ('#dedee5', '#171521', '#68519a'),
    'megadrive': ('#111216', '#f2f1e9', '#d1ac68'),
    'mastersystem': ('#efefeb', '#191c24', '#d12631'),
    'gamegear': ('#11131b', '#f3f3f5', '#42b7e9'),
    '32x': ('#14151b', '#f4efe2', '#e6c326'),
}


def font(size):
    for p in [ROOT/'assets/PlusJakartaSans.ttf', Path(__file__).parent/'fonts/PlusJakartaSans.ttf']:
        if p.is_file():
            face = ImageFont.truetype(str(p), size)
            face.set_variation_by_name('Bold')
            return face
    raise FileNotFoundError('The bundled SIL-OFL Plus Jakarta Sans font is required')


def text(im, message, y, size, fill, x=None):
    d = ImageDraw.Draw(im)
    f = font(size)
    while d.textbbox((0, 0), message, font=f)[2] > im.width - 44:
        size -= 1
        f = font(size)
    b = d.textbbox((0, 0), message, font=f)
    d.text(((im.width-b[2])//2 if x is None else x, y-b[1]),
           message, font=f, fill=fill)


def place(im, art, box, fit=False, center=(.5, .5)):
    x, y, x2, y2 = map(int, box)
    if fit:
        a = ImageOps.fit(art, (x2-x, y2-y), RESAMPLE, centering=center)
    else:
        a = ImageOps.contain(art, (x2-x, y2-y), RESAMPLE)
    im.alpha_composite(a.convert('RGBA'), (x+(x2-x-a.width)//2,
                                         y+(y2-y-a.height)//2))


def grid(im, color, step=30):
    d = ImageDraw.Draw(im)
    for x in range(0, im.width, step):
        d.line((x, 0, x, im.height), fill=color)
    for y in range(0, im.height, step):
        d.line((0, y, im.width, y), fill=color)


def render(project, spec):
    system = spec['system']
    bg, ink, accent = PALETTES[system]
    art = Image.open(project/spec['art']).convert('RGBA')
    if spec.get('crop'):
        art = art.crop(spec['crop'])
    mark = Image.open(project/spec['wordmark']).convert('RGBA')
    mark = mark.crop(mark.getchannel('A').getbbox())
    mark.thumbnail((1280, 400), RESAMPLE)
    mark = mark.crop(mark.getchannel('A').getbbox())
    media = project/'media'
    media.mkdir(exist_ok=True)
    mark.save(media/'logo.png')
    engine = ROOT/'engines'/system if (ROOT/'engines'/system).is_dir() else ROOT
    badge_path = project/'artwork/system-wordmark.png'
    if not badge_path.is_file():
        badge_path = engine/f'media/systems/{system}/logo.png'
    badge = Image.open(badge_path).convert('RGBA')
    cover = Image.new('RGBA', (600, 900), bg)
    d = ImageDraw.Draw(cover)
    if system == 'mastersystem':
        grid(cover, '#c6c7c5')
        place(cover, badge, (60, 22, 540, 155))
        d.rectangle((22, 175, 578, 315), fill='#f7f7f2')
        place(cover, mark, (40, 190, 560, 295))
        picture = (22, 335, 578, 805)
    elif system == 'snes':
        d.rectangle((0, 0, 600, 22), fill=accent)
        place(cover, badge, (55, 44, 545, 140))
        d.rectangle((22, 160, 578, 295), fill='#171521')
        place(cover, mark, (40, 175, 560, 275))
        picture = (22, 315, 578, 805)
    elif system == 'gamegear':
        for i, color in enumerate(['#d32931', '#00a789', '#1473b8']):
            d.polygon([(0, 30+i*17), (105, 0+i*17),
                       (105, 11+i*17), (0, 41+i*17)], fill=color)
        place(cover, badge, (65, 105, 535, 160))
        place(cover, mark, (30, 205, 570, 320))
        picture = (22, 340, 578, 805)
    elif system == '32x':
        d.rectangle((0, 0, 35, 900), fill=accent)
        place(cover, badge, (160, 25, 470, 160))
        place(cover, mark, (65, 185, 565, 300))
        picture = (55, 320, 578, 805)
    elif system == 'megadrive':
        grid(cover, '#25262c')
        place(cover, badge, (40, 35, 560, 125))
        place(cover, mark, (35, 165, 565, 290))
        picture = (22, 315, 578, 805)
    else:
        d.line((24, 145, 576, 145), fill=accent, width=4)
        place(cover, badge, (335, 32, 565, 125))
        text(cover, 'HOMEBREW', 56, 20, accent, 30)
        place(cover, mark, (30, 175, 570, 310))
        picture = (22, 330, 578, 805)
    place(cover, art, picture, fit=spec.get('fill', True),
          center=tuple(spec.get('center', [.5, .5])))
    text(cover, spec['author'], 831, 19, ink)
    text(cover, 'PINSTANT / '+spec.get('label', 'HOMEBREW'), 865, 13, accent)
    cover.convert('RGB').save(media/'cover.png', optimize=True)

    # Landscape cards retain a large readable illustration and one title plate.
    card = Image.new('RGBA', (1280, 720), bg)
    if system in ['megadrive', 'mastersystem']:
        grid(card, '#25262c' if system == 'megadrive' else '#c6c7c5', 40)
    place(card, art, (440, 0, 1280, 720), fit=True,
          center=tuple(spec.get('center', [.5, .5])))
    d = ImageDraw.Draw(card)
    d.rectangle((0, 0, 440, 720), fill=bg)
    if system == 'mastersystem':
        d.rectangle((24, 32, 416, 155), fill='#f1f1f4')
    place(card, badge, (40, 50, 400, 140))
    if system == 'snes':
        d.rectangle((20, 265, 420, 455), fill='#171521')
    place(card, mark, (30, 275, 410, 445))
    d.rectangle((438, 0, 443, 720), fill=accent)
    text_layer = Image.new('RGBA', (440, 720))
    text(text_layer, spec['author'], 600, 21, ink)
    text(text_layer, spec.get('label', 'HOMEBREW'), 650, 17, accent)
    card.alpha_composite(text_layer)
    card.convert('RGB').save(media/'card.png', optimize=True)

    icon = Image.new('RGBA', (512, 512), bg)
    place(icon, art, (0, 0, 512, 350), fit=True,
          center=tuple(spec.get('center', [.5, .5])))
    d = ImageDraw.Draw(icon)
    d.rectangle((0, 350, 512, 512),
                fill='#f7f7f2' if system == 'mastersystem' else '#11131b')
    d.line((0, 350, 512, 350), fill=accent, width=4)
    place(icon, mark, (18, 375, 494, 485))
    icon.convert('RGB').save(media/'icon.png', optimize=True)

    # Hero banners remain text-free and leave the left side for store copy.
    hero = Image.new('RGBA', (1920, 620), bg)
    place(hero, art, (660, 0, 1920, 620), fit=True,
          center=tuple(spec.get('center', [.5, .5])))
    hero.convert('RGB').save(media/'hero.png', optimize=True)
    print(project.name, system, 'five assets rendered')


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project', type=Path, help='Render one extracted package or source game directory')
    args = parser.parse_args()
    configs = [args.project/'artwork/layout.json'] if args.project else list((ROOT/'games').glob('*/artwork/layout.json'))
    if not args.project:
        configs += list((ROOT/'licensed-games').glob('*/artwork/layout.json'))
        if (ROOT/'artwork/layout.json').is_file(): configs.append(ROOT/'artwork/layout.json')
    for config in sorted(configs):
        render(config.resolve().parents[1], json.loads(config.read_text()))
