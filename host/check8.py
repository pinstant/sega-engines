from pathlib import Path
import subprocess,os
from PIL import Image
r=Path(__file__).resolve().parents[1];os.chdir(r);out=r/'build/host';out.mkdir(parents=True,exist_ok=True)
cc='clang' if os.name=='nt' else 'gcc';exe=out/('check8.exe' if os.name=='nt' else 'check8')
flags=['-O3','-g','-D_CRT_SECURE_NO_WARNINGS','-DSMS_PIXEL_WIDTH=32','-Isrc','-Ivendor/totalsms','-Ivendor/sn76489','-Ivendor/scheduler']
if os.name!='nt':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
core=[p for p in (r/'vendor/totalsms').glob('*.c') if p.name!='sms_single.c']
files=['host/check8.c','src/state.c','src/sega8.c',*[str(p) for p in core],'vendor/sn76489/sn76489.c','vendor/sn76489/blargg/blip_buf.c','vendor/sn76489/blargg/blip_wrap.c','vendor/scheduler/scheduler.c']
subprocess.run([cc,*flags,*files,'-o',str(exe),*([] if os.name=='nt' else ['-lm'])],check=True)
for name,system,ext in [('mastersystem-akanoid',0,'sms'),('gamegear-akanoid',1,'gg'),('mastersystem-lander1',0,'sms'),('gamegear-petris',1,'gg')]:
 subprocess.run([str(exe),'games/'+name+'/content/game.'+ext,str(system),str(out/(name+'.ppm'))],check=True)
 with Image.open(out/(name+'.ppm')) as im:im.resize((800,600) if system==0 else (640,576),Image.Resampling.NEAREST).save(out/(name+'.png'))
