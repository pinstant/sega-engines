"""Create a self-contained source archive without build output or local credentials."""
from pathlib import Path
import zipfile
r=Path(__file__).resolve().parents[1]
out=r/'source/engine-source.zip';out.parent.mkdir(exist_ok=True)
roots=['src','vendor','pinstant-sdk','host','tools','engines','licenses','.forgejo']
files=[r/n for n in ['pin.json','README.md','ARTWORK.md','LICENSE','SDK-PIN.json','THIRD_PARTY.md','RELEASE.md','SDK-REQUEST-SEGA.md','.gitignore'] if (r/n).is_file()]
for directory in roots:
    for p in (r/directory).rglob('*'):
        rel=p.relative_to(r)
        if not p.is_file() or any(x in ['build','dist','store','.git','__pycache__'] for x in rel.parts):continue
        if p.suffix.lower() in ['.o','.obj','.a','.lib','.exe','.elf','.pyc']:continue
        files.append(p)
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
    for p in sorted(files):z.write(p,p.relative_to(r).as_posix())
print(f'{out}: {len(files)} source/asset files')
