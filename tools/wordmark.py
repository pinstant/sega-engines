"""Render supplied Sega wordmarks without substituting fonts or redrawing shapes."""
from pathlib import Path
import hashlib
import json
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]


def render(original, slug):
    im = original.convert('RGBA')
    im = im.crop(im.getchannel('A').getbbox())
    im.thumbnail((1280, 400), Image.Resampling.LANCZOS)
    im = im.crop(im.getchannel('A').getbbox())
    alpha = im.getchannel('A').tobytes()
    if slug == 'gamegear':
        # The supplied black lettering is intended for a light background.
        # Use a light display variant; retain the actual supplied letter shapes
        # and coloured slashes rather than recreating the mark with a font.
        pixels = im.load()
        for y in range(im.height):
            for x in range(int(im.width * .27), im.width):
                r, g, b, a = pixels[x, y]
                if a and max(r, g, b) < 120:
                    pixels[x, y] = (246, 244, 255, a)
    assert im.getchannel('A').tobytes() == alpha
    return im


def main():
    for slug in ['mastersystem', 'gamegear', '32x']:
        engine = ROOT / 'engines' / slug
        original = engine / 'media/wordmark-original.png'
        im = render(Image.open(original), slug)
        for path in [engine/'media/logo.png', engine/'media/systems'/slug/'logo.png']:
            im.save(path, optimize=True)
        record = {
            'source': 'the project owner: Downloads/logos/' + slug + '.png',
            'original_sha256': hashlib.sha256(original.read_bytes()).hexdigest(),
            'display_sha256': hashlib.sha256((engine/'media/logo.png').read_bytes()).hexdigest(),
            'alpha_sha256': hashlib.sha256(im.getchannel('A').tobytes()).hexdigest(),
            'transform': 'trim transparent margins; fit within 1280x400; ' +
                         ('light lettering for dark surfaces, original alpha and coloured slashes retained'
                          if slug == 'gamegear' else 'original colours retained'),
        }
        (engine/'wordmark-source.json').write_text(json.dumps(record, indent=2) + '\n')
        print(slug, im.size, record['display_sha256'])


if __name__ == '__main__':
    main()
