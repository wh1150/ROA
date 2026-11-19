import json,math
from pathlib import Path
C=[.08,.64,.85,1];W=[.65,.95,1,1];P=[1,.015,.15,1]
layers=[]
def layer(name,w,h,shape,x=0,y=0,color=C,**params):
    layers.append(dict(name=name,w=w,h=h,x=x,y=y,shape=shape,color=color,params=params))
layer('Background_Navy',1920,1080,8,color=[.0001,.0003,.0014,1],SecondaryColor=[.001,.009,.038,1],Vignette=3)
layer('Grid_Fine',1920,1080,7,color=[.005,.045,.075,.12],SecondaryColor=[.01,.14,.2,.15],GridPitch=[74,74,0,0],Stroke=.5,DotRadius=.8,Warp=.18)
layer('Grid_Main',1920,1080,7,color=[.01,.18,.25,.24],SecondaryColor=[.55,.85,1,.7],GridPitch=[148,148,0,0],Stroke=.65,DotRadius=1.3,Warp=.18)
layer('Dust_MicroSquares',1920,1080,9,color=[.01,.27,.4,.4],GridPitch=[48,48,0,0],Density=.16,DotRadius=1.1,Seed=7)
layer('Disc_TintedGlass',400,400,5,color=[.002,.035,.065,.38],Radius=174)
layer('Ring_OuterBand',400,400,0,color=[.01,.18,.25,.24],Radius=174,Stroke=11)
layer('Ticks_OuterRadial',400,400,1,color=[.13,.53,.68,.8],Radius=174,Stroke=11,Count=60,DashWidth=1.35,MajorEvery=5,AccentColor=W)
layer('Ring_OuterHairline',340,340,0,color=[.06,.47,.63,.8],Radius=147,Stroke=1.3,GlowWidth=2,GlowStrength=.15)
layer('Arc_Progress_Cyan',340,340,0,color=[.2,.88,1,1],Radius=146,Stroke=10,StartAngle=348,ArcSpan=70,Spin=4,GlowWidth=5,GlowStrength=.35)
layer('Ring_Dotted_A',320,320,0,color=[.08,.47,.62,.9],Radius=139,Stroke=1.6,Count=180,DashDuty=.38,Spin=-2)
layer('Ring_Hairline_A',320,320,0,color=[.02,.3,.43,.85],Radius=132,Stroke=.8)
layer('Ring_Dotted_B',300,300,0,color=[.02,.22,.34,.6],Radius=125,Stroke=1.3,Count=100,DashDuty=.38,Spin=2.5)
layer('Arc_ThinSegments_A',290,290,0,color=[.2,.65,.8,.7],Radius=119,Stroke=2,StartAngle=115,ArcSpan=42,Spin=-3)
layer('Arc_ThinSegments_B',290,290,0,color=[.2,.65,.8,.7],Radius=119,Stroke=2,StartAngle=200,ArcSpan=44,Spin=-3)
layer('Inner_Disc',200,200,5,color=[.001,.028,.06,.55],Radius=88)
layer('Ring_InnerHairline',210,210,0,color=[.1,.49,.64,.85],Radius=88,Stroke=1)
layer('Ring_InnerMicroDash',210,210,0,color=[.18,.65,.77,.85],Radius=90,Stroke=1.2,Count=150,DashDuty=.46)
layer('Arc_Inner_Pink',210,210,0,color=P,Radius=86,Stroke=2.3,StartAngle=192,ArcSpan=48,Spin=-3,GlowWidth=2,GlowStrength=.2)
layer('Arc_Outer_White_Right',480,480,0,color=W,Radius=216,Stroke=1.3,StartAngle=55,ArcSpan=23)
layer('Arc_Outer_White_Left',480,480,0,color=W,Radius=216,Stroke=1.3,StartAngle=235,ArcSpan=23)
for i,angle in enumerate([0,90,180,270]):
    a=math.radians(angle);layer('Triangle_Cardinal_'+str(i),16,16,4,x=110*math.sin(a),y=-110*math.cos(a),color=W,RectSize=[7,7,0,0],Stroke=1,Rotation=angle)
for i,(x,y) in enumerate([(-164,-147),(164,-147),(-164,147),(164,147)]):
    layer('Marker_Corner_'+str(i),24,24,3,x=x,y=y,color=[.8,.98,1,1],RectSize=[10,10,0,0],Stroke=1.6,Diagonals=i%2,SecondaryColor=W,GlowWidth=3,GlowStrength=.35)
for i,(x,y) in enumerate([(-72,-24),(-72,24),(72,-24),(72,24)]):
    layer('Marker_Inner_'+str(i),22,22,3,x=x,y=y,color=W,RectSize=[8,8,0,0],Stroke=1.2,Diagonals=i%2,SecondaryColor=W)
for i,x in enumerate([-266,266]):layer('Crosshair_Horizontal_'+str(i),54,12,6,x=x,color=W,RectSize=[46,1,0,0],Stroke=1.2)
for i,(x,y) in enumerate([(-480,-232),(480,-232),(-480,232),(480,232)]):
    layer('Accent_Pink_'+str(i),24,24,3,x=x,y=y,color=P,RectSize=[6,15,0,0] if i in [0,3] else [15,6,0,0],Filled=1,GlowWidth=3,GlowStrength=.25)
for i,(x,y) in enumerate([(-250,-110),(255,-185),(-325,112),(310,188),(40,243),(40,-328)]):
    layer('Grid_DiagonalBox_'+str(i),82,82,3,x=x,y=y,color=[.01,.12,.2,.12],RectSize=[72,72,0,0],Stroke=.6,Diagonals=3,SecondaryColor=[.01,.18,.27,.3])
layer('Label_Glow',144,48,3,color=[1,.005,.12,.28],RectSize=[114,27,0,0],Filled=1,GlowWidth=8,GlowStrength=.7)
layer('Label_PinkPanel',128,38,3,color=[1,.035,.18,1],RectSize=[112,26,0,0],Filled=1)
Path('Documentation/Features/UI/HUDPrimitives/reference_layers.json').write_text(json.dumps(layers,indent=2),encoding='utf-8')
print('Reference layers',len(layers))
