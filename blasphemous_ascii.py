"""Render ASCII a 1080p. Uso: python3 blasphemous_ascii.py [--preview FOTOGRAMA]."""
from pathlib import Path
import argparse
import subprocess
from math import sin, cos, pi
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

HERE = Path(__file__).resolve().parent
SRC = HERE / 'wallpaperflare.com_wallpaper (1).jpg'
MOV = HERE / 'blasphemous_ascii_loop.mp4'
W, H, FPS, N = 1920, 1080, 30, 240
CW, CH = 8, 12
nx, ny = W//CW, H//CH
rng = np.random.default_rng(1357)
clip = lambda t: np.clip(t, 0, 1)
tau = 2*pi
# Coordenadas en la pintura de 2560x1440
y,x = np.mgrid[:ny,:nx].astype('f')
x = (x+.5)*2560/nx
y = (y+.5)*1440/ny

def atlas():
    font = ImageFont.truetype('DejaVuSansMono-Bold.ttf',48)
    out = np.zeros((128,CH,CW),np.uint8)
    for code in range(32,127):
        tile = Image.new('L',(32,48))
        c = chr(code)
        lift = -6 if c in '|@;,' else -3
        ImageDraw.Draw(tile).text((1,lift),c,font=font,fill=255)
        out[code] = np.minimum(255,np.asarray(tile.resize((CW,CH),Image.Resampling.LANCZOS))*1.15)
    return out
tiles = atlas()

def sample(im):
    return np.asarray(im.resize((nx,ny),Image.Resampling.BOX),dtype='f')
def region(points):
    mask = Image.new('L',(2560,1440))
    ImageDraw.Draw(mask).polygon(points,fill=255)
    return sample(mask.filter(ImageFilter.GaussianBlur(18)))/255

im = Image.open(SRC).convert('RGB')
if im.size != (2560,1440):
    raise ValueError('El trazado requiere el original de 2560x1440.')
l = im.convert('L')
lum = sample(l)
detail = lum-sample(l.filter(ImageFilter.GaussianBlur(20)))
r,g,b = sample(im).transpose(2,0,1)
head = region([(667,0),(1930,0),(1820,207),(1940,317),(1860,471),(1730,458),
 (1780,695),(1880,864),(2030,817),(2240,1090),(2220,1440),(380,1440),
 (490,979),(807,819),(906,643),(927,460),(734,524),(810,365),(665,266),(827,201)])
# Fondo puro en sombras, mayor contraste local en los reflejos del metal.
v = clip((lum + .72*detail - (44-24*head))/195)**.63
v *= (.46+.54*head)
v[(head<.1)&(v<.20)] = 0
v *= .62+.38*clip(np.minimum(y,1440-y)/190)
dy, dx = np.gradient(lum)
edge = (np.hypot(dx,dy) > 20) & (v > .12) & (v < .57)
direction = np.rint(np.arctan2(dy,dx)*4/pi).astype(int)%4

def codes(s):
    return np.frombuffer(s.encode('ascii'),np.uint8)
ramp = codes(" .:;-~=+!*oxXZO8%#@")
idx = np.rint(v**.76*(len(ramp)-1)+rng.uniform(-.46,.46,v.shape)).astype(int)
glyphs = ramp[idx]
glyphs[edge] = codes("|/-\\")[direction[edge]]
bone = np.array([255,241,215],dtype='f')
light = (clip(.15+v**.72)*bone[:,None,None]).transpose(1,2,0)
cloth = clip(((r-g*2.35)-12)/35)*clip((y-790)/170)
light *= (1-cloth[...,None]*[0,.85,.83])
# Seis surcos de las mejillas, con las ramificaciones exteriores más cortas.
paths = [
 ([(1091,711),(1069,795),(1077,858),(1102,936),(1113,1040),(1136,1092)],.17,2,1.02),
 ([(1150,735),(1152,789),(1141,871),(1148,995),(1143,1100),(1125,1198),(1115,1251),(1124,1440)],.65,2,1.37),
 ([(1220,722),(1203,830),(1204,981),(1223,1120),(1211,1241),(1252,1301),(1256,1440)],.91,1,1.05),
 ([(1408,715),(1440,809),(1440,914),(1430,1033),(1430,1115),(1412,1215),(1421,1288),(1414,1440)],.29,2,1.16),
 ([(1514,731),(1537,841),(1522,947),(1514,1059),(1490,1150),(1497,1210),(1466,1291),(1467,1440)],.53,1,1.34),
 ([(1562,709),(1575,809),(1562,883),(1550,941)],.02,2,.79)]
tracks = []
for points,phase,cycles,width in paths:
    px,py = np.array(points).T
    u = (y-py[0])/(py[-1]-py[0])
    dist = abs(x-np.interp(y,py,px))/10.67
    tracks.append((u,dist,phase,cycles,width))
sockets = np.zeros_like(v)
for cx in (1158,1487):
    d = (x-cx)/85
    sockets = np.maximum(sockets,clip(1-d**4)*np.exp(-((y-734+17*d**2)/19)**2))
halo = np.exp(-((x-1300)/510)**2-((y-274)/258)**2)
embers = []
for i in range(144):
    side = rng.integers(2)
    start = rng.uniform(28,941)
    if side: start = 2560-start
    embers.append((start,rng.uniform(-140,1720),rng.random(),rng.uniform(190,680),
                   rng.uniform(-154,32),rng.uniform(13,55),rng.uniform(0,tau),rng.uniform(.36,1),i%5))
def frame(frame_id):
    t = (frame_id%N)/N
    a = tau*t
    # Luz en la corona y resplandor móvil en los bordes del yelmo.
    pulse = .955 + .025*np.sin(a*2+y*.004)+.018*np.sin(3*a+x*.006)
    glint = (.5+.5*np.cos(x*.009+y*.01-a*2))**9
    rgb = light*(pulse + halo*(.07*np.sin(a*2)+.31*glint))[...,None]
    chars = glyphs.copy()
    blood = sockets*(.63+.12*np.sin(a*3+x/47))
    drops = np.zeros_like(v)
    for u,dist,phase,cycles,width in tracks:
        z = ((t*cycles+phase)%1)
        pos = -.23 + 1.67*(.43*z+.57*z*z)
        d = pos-u
        tip = np.exp(-(d/.047)**2)
        stream = np.exp(-np.maximum(d,0)*6)*clip((d+.045)*24)*clip((1-z)*11)
        rad = width*(.69+.17*np.sin(u*21-2*a+phase*9)+.28*stream+.28*tip+.54*clip(1-u*6))
        coverage = clip(rad+.49-dist)*clip((u+.04)*22)*clip((1.035-u)*14)
        intensity = (.34+.15*np.cos(u*19-cycles*a+phase*13)+.48*stream+.48*tip)
        blood = np.maximum(blood,coverage*intensity)
        drops = np.maximum(drops,coverage*tip)
    mask = blood>.072
    red = np.stack([255*clip(blood*1.68),7+30*blood**2,15+27*blood],axis=-1)
    chars[mask] = codes(" .:;!|i1Y&@")[np.rint(clip(blood**.65)*10).astype(int)][mask]
    chars[drops>.52] = ord('@')
    rgb[mask] = red[mask]
    aura = np.zeros((ny,nx,3),dtype='f')
    aura[:,:,0] = (blood**1.4)*95
    sparks = []
    for sx,sy,phase,speed,dx,drift,seed,power,kind in embers:
        f = (t+phase)%1
        yy = sy-speed*f+12*sin(tau*f+seed)
        xx = sx+dx*f+drift*sin(tau*f+seed)+10*sin(3*tau*f+seed)
        i,j = int(xx*nx/2560),int(yy*ny/1440)
        if not (1<=i<nx-1 and 1<=j<ny-1): continue
        alpha = min(1,4.8*f,4.8*(1-f))*power*(.83+.17*cos(5*a+seed))*(1-head[j,i]*.93)
        if alpha<.08 or v[j,i]>.25: continue
        code = ord(".,'*+"[min(4,int(alpha*5))])
        color = (bone if kind==0 else np.array([309,35+43*alpha**3,30]))*alpha
        sparks.append((round(xx*.75)-CW//2,round(yy*.75)-CH//2,code,tuple(np.minimum(255,color).astype(int))))
        if kind:
            px,py = xx*nx/2560-.5,yy*ny/1440-.5
            for col in (int(px),int(px)+1):
                for row in (int(py),int(py)+1):
                    aura[row,col,0] += 170*alpha**2*(1-abs(px-col))*(1-abs(py-row))
    pixels = tiles[chars].transpose(0,2,1,3).reshape(H,W)
    # Todos los píxeles del retrato salen de la máscara de los caracteres.
    fg = Image.fromarray(np.clip(rgb,0,255).astype('uint8')).resize((W,H),Image.Resampling.NEAREST)
    glow = Image.fromarray(np.clip(aura,0,255).astype('uint8')).resize((W,H),Image.Resampling.BILINEAR)
    glow.paste(fg,mask=Image.fromarray(pixels))
    for j,i,code,color in sparks:
        glow.paste(color,(j,i,j+CW,i+CH),Image.fromarray(tiles[code]))
    return glow

def render():
    cmd = ['ffmpeg','-hide_banner','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
           '-video_size',f'{W}x{H}','-framerate',str(FPS),'-i','pipe:0','-an',
           '-vf','scale=out_color_matrix=bt709:out_range=tv,format=yuv420p',
           '-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709',
           '-c:v','libx264','-crf','6','-preset','medium','-g',str(N),'-movflags','+faststart',str(MOV)]
    with subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        for i in range(N):
            proc.stdin.write(frame(i).tobytes())
        proc.stdin.close()
        if proc.wait(): raise RuntimeError('Error de FFmpeg')
if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--preview', type=int)
    args = p.parse_args()
    if args.preview is None: render()
    else: frame(args.preview).save(HERE / 'blasphemous_ascii_preview.png')
