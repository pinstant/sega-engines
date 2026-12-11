"""Fit the user-supplied console wordmark to the SDK logo limits."""
from pathlib import Path
from PIL import Image
r=Path(__file__).resolve().parents[1]
im=Image.open(r/'media/wordmark-original.png').convert('RGBA')
im=im.crop(im.getchannel('A').getbbox())
im.thumbnail((1280,400),Image.Resampling.LANCZOS)
for p in [r/'media/logo.png',r/'media/systems/mastersystem/logo.png']:
    p.parent.mkdir(parents=True,exist_ok=True);im.save(p)
print('Wordmark:',im.size)
