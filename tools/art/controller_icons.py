"""Original high-contrast controller button glyphs, not game texture extracts."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'assets/ui/input/controller'
FONT = ROOT / 'assets/fonts/RethinkSans/RethinkSans-Bold.ttf'
S=3
def icon(name, style, label='', kind='circle', color='#FFFFFF', direction=''):
    w = 188 if kind in ('wide','stickx','sticky','pan') else 128
    h = 128
    im=Image.new('RGBA',(w*S,h*S))
    d=ImageDraw.Draw(im)
    def xy(box): return tuple(int(n*S) for n in box)
    def line(points, fill, width=5): d.line([xy(p) for p in points],fill=fill,width=width*S,joint='curve')
    def ellipse(box,fill,outline=None,width=1): d.ellipse(xy(box),fill=fill,outline=outline,width=width*S)
    def rectangle(box,fill,outline=None,width=1,radius=16): d.rounded_rectangle(xy(box),radius*S,fill=fill,outline=outline,width=width*S)
    def text(label,x,y,size,fill):
        font=ImageFont.truetype(str(FONT),size*S)
        d.text((x*S,y*S),label,font=font,anchor='mm',fill=fill,stroke_width=0)
    def arrow(x,y,dir,c='#FAFAFA',sz=14):
        arr={'left':[(-sz,0),(sz,-sz),(sz,sz)],'right':[(sz,0),(-sz,-sz),(-sz,sz)],'up':[(0,-sz),(-sz,sz),(sz,sz)],'down':[(0,sz),(-sz,-sz),(sz,-sz)]}
        d.polygon([xy((x+dx,y+dy)) for dx,dy in arr[dir]],fill=c)
    dark='#1C2026'; light='#F8FAFC'; edge='#A6ADB9'
    if kind=='circle':
        ellipse((8,8,120,120),dark,light,5)
        ellipse((16,16,112,112),None,edge,2)
        if style=='playstation' and name in ('a','b','x','y'):
            if name=='a':
                line([(43,43),(85,85)],color,8);line([(85,43),(43,85)],color,8)
            elif name=='b': ellipse((40,40,88,88),None,color,7)
            elif name=='x': rectangle((41,41,87,87),None,color,7,0)
            else: line([(64,36),(91,84),(37,84),(64,36)],color,7)
        else: text(label,64,62,52,color)
    elif kind=='wide':
        rectangle((5,15,w-5,113),dark,light,5,22)
        rectangle((12,22,w-12,106),None,edge,2,18)
        text(label,w/2,62,30 if len(label)>5 else 42 if len(label)>4 else 50,light)
    elif kind=='dpad':
        rectangle((43,12,85,116),dark,light,4,12)
        rectangle((12,43,116,85),dark,light,4,12)
        rectangle((43,43,85,85),dark,None,radius=0)
        for dir,x,y in [('up',64,30),('down',64,98),('left',30,64),('right',98,64)]:
            arrow(x,y,dir,light if dir==direction or (direction=='vertical' and dir in ('up','down')) or (direction=='horizontal' and dir in ('left','right')) else '#686F7D',10)
    else:
        ellipse((w/2-39,25,w/2+39,103),dark,light,4)
        ellipse((w/2-30,34,w/2+30,94),None,edge,2)
        text(label,w/2,63,35,light)
        if kind in ('stickx','pan'):
            arrow(18,64,'left',sz=10); arrow(w-18,64,'right',sz=10)
        if kind in ('sticky','pan'):
            arrow(w/2,9,'up',sz=8);arrow(w/2,119,'down',sz=8)
    path=OUT/style/(name+'.png')
    path.parent.mkdir(parents=True,exist_ok=True)
    im.resize((w,h),Image.Resampling.LANCZOS).save(path)
for style in ('xbox','playstation'):
    for name,label,col in [('a','A','#69D16A'),('b','B','#FF6D77'),('x','X','#73BBFF'),('y','Y','#F8D05C')]:
        if style=='playstation': col={'a':'#8DBAFF','b':'#FF8995','x':'#F6B5DA','y':'#9AE3CC'}[name]
        icon(name,style,label,color=col)
    for name,xb,ps in [('lb','LB','L1'),('rb','RB','R1'),('lt','LT','L2'),('rt','RT','R2'),('ls','LS','L3'),('rs','RS','R3'),('start','MENU','OPTIONS'),('back','VIEW','SELECT')]:
        icon(name,style,xb if style=='xbox' else ps,'wide')
    for direction in ('up','down','left','right'):
        for name in (direction,'nav-'+direction):
            icon(name,style,kind='dpad',direction=('vertical' if direction in ('up','down') else 'horizontal') if name.startswith('nav-') else direction)
    for name,label,kind in [('right-stick-x','R','stickx'),('right-stick-y','R','sticky'),('left-stick','L','pan')]:
        icon(name,style,label,kind)
