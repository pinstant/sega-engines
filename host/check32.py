from pathlib import Path
import json,subprocess,os,concurrent.futures
from PIL import Image
r=Path(__file__).resolve().parents[1];os.chdir(r);out=r/'build/host32';out.mkdir(parents=True,exist_ok=True)
j=json.loads((r/'engines/32x/pin.json').read_text())['build'];cc='clang' if os.name=='nt' else 'gcc'
flags=['-include','sys/types.h','-ffunction-sections','-fdata-sections','-O3',('-flto=thin' if os.name=='nt' else '-flto'),'-g','-D_CRT_SECURE_NO_WARNINGS','-D_USE_MATH_DEFINES','-Wno-implicit-function-declaration',*['-D'+d for d in j['defines']],*['-I'+str((r/'engines/32x'/p).resolve()) for p in j['include']]]
if os.name!='nt':flags+=['-fsanitize=address']
sources=['host/check32.c']+[str((r/'engines/32x'/p).resolve()) for p in j['sources'] if not p.endswith('/main.c')]
sources += [str(r/'vendor/picodrive/zlib'/name) for name in ['gzio.c','deflate.c','trees.c','compress.c']]
def compile(p):
 p=Path(p);obj=out/('_'.join(p.relative_to(r).parts)+('.obj' if os.name=='nt' else '.o')) if p.is_absolute() else out/'check32.o'
 result=subprocess.run([cc,*flags,'-c',str(p),'-o',str(obj)],capture_output=True,text=True)
 if result.returncode:print(result.stdout+result.stderr);raise RuntimeError(str(p))
 return str(obj)
with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:objects=list(pool.map(compile,sources))
exe=out/('check32.exe' if os.name=='nt' else 'check32');subprocess.run([cc,('-flto=thin' if os.name=='nt' else '-flto'),*(['-fuse-ld=lld'] if os.name=='nt' else []),*objects,'-o',str(exe),*(['-Wl,/OPT:REF'] if os.name=='nt' else ['-fsanitize=address','-Wl,--gc-sections','-lm'])],check=True)
subprocess.run([str(exe),'games/32x-noudar/content/game.32x',str(out/'noudar.ppm')],check=True)
with Image.open(out/'noudar.ppm') as im:im.resize((960,720),Image.Resampling.NEAREST).save(out/'noudar.png')
