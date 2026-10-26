"""Generate documentation diagrams. Requires Pillow and Windows Malgun Gothic."""

from pathlib import Path
import math
from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).parent
INK = '#172B42'
MUTED = '#52677A'
BLUE = '#246BC4'
GREEN = '#15816B'
ORANGE = '#BE5C15'
RED = '#BA4051'
GRID = '#C9D5DF'
FILL = '#EEF3F7'
FONT = 'C:/Windows/Fonts/malgun.ttf'
BOLD = 'C:/Windows/Fonts/malgunbd.ttf'


def text(x, y, value, size=26, color=INK, bold=False):
    d.text((x, y), value.replace('−', '-'), font=ImageFont.truetype(BOLD if bold else FONT, size), fill=color)


def line(points, color=INK, width=3):
    d.line(points, fill=color, width=width, joint='curve')


def arrow(a, b, color=INK, width=3, both=False):
    line([a, b], color, width)
    angle = math.atan2(b[1]-a[1], b[0]-a[0])
    for tip, direction in [(b, angle)] + ([(a, angle+math.pi)] if both else []):
        d.polygon([tip, (tip[0]-15*math.cos(direction-.4), tip[1]-15*math.sin(direction-.4)),
                   (tip[0]-15*math.cos(direction+.4), tip[1]-15*math.sin(direction+.4))], fill=color)


def dot(p, color=BLUE, radius=8):
    x, y = p
    d.ellipse((x-radius, y-radius, x+radius, y+radius), fill=color, outline='white', width=2)


def dashed(a, b, color=GRID, width=3):
    length = math.dist(a, b)
    for offset in range(0, int(length), 18):
        u, v = offset/length, min(offset+10, length)/length
        line([(a[0]+(b[0]-a[0])*u, a[1]+(b[1]-a[1])*u),
              (a[0]+(b[0]-a[0])*v, a[1]+(b[1]-a[1])*v)], color, width)


def panel(bounds, title):
    d.rounded_rectangle(bounds, radius=18, fill=FILL)
    text(bounds[0]+24, bounds[1]+18, title, 27, bold=True)


def start(title, subtitle):
    global im, d
    im = Image.new('RGB', (1600, 1000), 'white')
    d = ImageDraw.Draw(im)
    text(60, 30, title, 40, bold=True)
    text(60, 92, subtitle, 24, MUTED)
    line([(60, 145), (1540, 145)], GRID, 2)
    text(60, 960, 'WeaponScar · 현재 C++ 로직의 개념도 / 예시 좌표 · 축척과 시간 간격은 실제 플레이와 다름', 21, MUTED)


def save(name):
    im.save(OUT / name)


start('01  접촉 검사: 몸에서 Tip으로, 프레임 사이도 검사',
      '검사선과 칼날은 서로 다르다. Ray가 표면을 가로지르는 위치를 접촉점으로 사용한다.')
panel((60, 175, 760, 775), 'A. 한 자세에서의 Ray')
d.rectangle((520, 290, 552, 640), fill='#D8E1E9')
text(494, 242, '벽', 26, MUTED)
body = (170, 575)
origin = (170, 465)
tip = (670, 345)
dot(body, MUTED)
text(92, 605, '플레이어 원점', 24)
arrow(body, origin, GREEN)
text(80, 360, '높이 오프셋', 24, GREEN)
text(85, 396, '기본 +30cm', 22, GREEN)
dot(origin, GREEN)
arrow(origin, tip, BLUE, 4)
text(245, 500, '몸 기준점 → Tip', 25, BLUE)
dot(tip, BLUE)
text(597, 294, 'Blade Tip', 25, BLUE)
base = (430, 402)
line([base, tip], MUTED, 10)
dot(base, MUTED, 6)
text(300, 305, '실제 칼날', 24, MUTED)
text(298, 339, 'Base → Tip', 22, MUTED)
y = origin[1] + (tip[1]-origin[1])*(520-origin[0])/(tip[0]-origin[0])
dot((520, y), ORANGE, 10)
arrow((520, y), (460, y), ORANGE)
text(557, 452, '접촉점 P', 24, ORANGE)
text(558, 489, '표면 법선 N', 22, ORANGE)
text(84, 693, 'Base가 벽 안이어도 몸 기준점이 바깥이면 검사 가능', 22)

panel((800, 175, 1540, 775), 'B. 이전 → 현재 양 끝점을 함께 보간')
wallx = 1240
d.rectangle((wallx, 290, wallx+22, 678), fill='#D8E1E9')
text(1269, 283, '벽', 24, MUTED)
a0, a1 = (890, 405), (975, 620)
b0, b1 = (1455, 295), (1455, 650)
for i, alpha in enumerate([0, 1/3, 2/3, 1]):
    a = tuple(a0[j]+(a1[j]-a0[j])*alpha for j in range(2))
    b = tuple(b0[j]+(b1[j]-b0[j])*alpha for j in range(2))
    color = MUTED if i == 0 else BLUE
    if i == 0:
        dashed(a, b, color)
    else:
        arrow(a, b, color, 3)
    dot(a, color, 6)
    dot(b, color, 6)
    hit = (wallx, a[1]+(b[1]-a[1])*(wallx-a[0])/(b[0]-a[0]))
    dot(hit, ORANGE, 8)
    text(b[0]-65, b[1]+12, ['이전', '1/3', '2/3', '현재'][i], 22, color)
text(835, 680, '회색: 이전에 검사한 자세 / 파랑: 이번 Tick 검사', 22)
text(835, 716, 'Tip 궤적뿐 아니라 몸 기준점 이동도 반영', 22)
panel((60, 805, 1540, 940), '계산 연결')
text(85, 859, 'Start(α) = Lerp(이전 몸 기준점, 현재 몸 기준점, α)     End(α) = Lerp(이전 Tip, 현재 Tip, α)', 24, BLUE)
text(85, 900, '기본 4자세 → 새 Ray 3회. 이동이 크면 구간 수 증가. 공격 시작 자세는 즉시 1회 검사.', 23)
save('01-contact-rays.png')

start('02  접촉점이 모두 검흔으로 이어지지는 않는다',
      '너무 짧은 접촉은 보류하고, 급격한 변화와 접촉 단절은 별개 구간으로 분리한다.')
panel((60, 175, 780, 505), 'A. 최소 길이까지 시작점 보관')
for x in [150, 215, 280]:
    dot((x, 315), BLUE)
dashed((150, 315), (280, 315), BLUE)
text(105, 360, '짧게 끝남 → 데칼 없음', 25, ORANGE)
for x in [430, 495, 560, 625, 690]:
    dot((x, 315), BLUE)
line([(430, 327), (690, 327)], GREEN, 7)
text(405, 360, '기준 도달 → 시작점부터 표시', 24, GREEN)
text(85, 437, '기본 MinScarLength = 5cm / 실제 데칼 길이도 별도로 확인', 22)
panel((820, 175, 1540, 505), 'B. 급격하게 꺾이면 구간 분리')
line([(890, 358), (1010, 340), (1120, 320)], BLUE, 5)
line([(1120, 320), (1090, 270), (1070, 252)], ORANGE, 5)
for p in [(890, 358), (1010, 340), (1120, 320)]:
    dot(p, BLUE)
dot((1090, 270), ORANGE)
arrow((1120, 320), (1220, 303), BLUE)
text(1235, 278, '기존 진행 방향', 22, BLUE)
text(1190, 350, '방향 차이 > 기준', 24, ORANGE)
text(845, 430, '기본 MaxTurnAngle = 70° / 새 구간도 최소 길이 적용', 22)
panel((60, 540, 780, 785), 'C. 접촉이 끊기면 긴 선으로 연결하지 않음')
line([(120, 660), (265, 650)], BLUE, 6)
line([(530, 645), (695, 660)], BLUE, 6)
dot((265, 650), BLUE)
dot((530, 645), BLUE)
dashed((295, 650), (500, 650), RED)
text(320, 600, 'Ray 접촉 없음', 24, RED)
text(85, 723, '표면/뼈 변경 · 거리 초과 · 큰 법선 변화도 분리', 23)
panel((820, 540, 1540, 785), 'D. 정적 표면의 중간점 검사')
line([(875, 660), (1110, 660)], MUTED, 7)
line([(1250, 660), (1490, 660)], MUTED, 7)
dot((1070, 660), BLUE)
dot((1290, 660), BLUE)
dashed((1070, 650), (1290, 650), BLUE)
arrow((1180, 592), (1180, 708), ORANGE)
text(850, 716, '중간 위치에 표면이 없으면 별개 구간으로 처리', 23)
panel((60, 815, 1540, 940), '같은 구간으로 이어지는 조건')
text(85, 872, '같은 표면·뼈 + 충분한 점 간격 + 연결 가능한 거리·방향·법선 + 정적 표면의 중간점 유효', 25)
save('02-contact-segments.png')

start('03  데칼 배치: 여러 접촉점을 매끈한 한 줄로 근사',
      '정면도는 평균 표면 좌표계, 옆면도는 표면에 수직인 방향을 보여준다.')
panel((60, 175, 980, 785), 'A. 평균 표면 정면도: 길이 방향과 Bend')
x0, x1, y0, amplitude = 155, 855, 572, 138
d.rectangle((155, 285, 855, 669), outline=GRID, width=3)
text(164, 295, '데칼의 투영 범위', 23, MUTED)
dashed((x0, y0), (x1, y0), MUTED)
pts = [(x0+(x1-x0)*i/100, y0-amplitude*math.sin(math.pi*i/100)) for i in range(101)]
line(pts, GREEN, 8)
for u, delta in [(0,0),(.17,9),(.33,-13),(.5,7),(.67,-8),(.83,10),(1,0)]:
    p=(x0+(x1-x0)*u,y0-amplitude*math.sin(math.pi*u)+delta)
    dot(p, BLUE, 8)
    if 0<u<1:
        dashed((p[0], y0), p, BLUE, 2)
dot((x0,y0),BLUE,11)
dot((x1,y0),BLUE,11)
text(115, 594, '첫 점', 23, BLUE)
text(810, 594, '끝 점', 23, BLUE)
arrow((x0, 714), (x1, 714), MUTED, both=True)
text(290, 730, 'Length: 양 끝을 평균 표면에 투영한 거리', 23)
arrow((505, y0), (505, y0-amplitude), ORANGE, both=True)
text(535, 482, 'BendDistance', 24, ORANGE)
text(535, 518, '옆으로 휜 정도', 23, ORANGE)
text(180, 356, '파란 점: 검사 결과', 23, BLUE)
text(550, 356, '초록 선: sin(πu) 근사', 23, GREEN)

panel((1020, 175, 1540, 785), 'B. 옆면도: 투영 깊이와 방향')
d.rectangle((1300, 292, 1510, 620), fill='#DAE2E9')
text(1380, 303, '벽 내부', 23, MUTED)
d.rectangle((1220, 370, 1380, 576), outline=BLUE, width=3)
line([(1300, 285), (1300, 648)], INK, 5)
dot((1290, 470), GREEN, 8)
arrow((1290, 470), (1410, 470), BLUE, 4)
arrow((1300, 335), (1175, 335), ORANGE)
text(1060, 285, '법선 N: 바깥쪽', 23, ORANGE)
text(1045, 605, '로컬 X = -N: 표면 안쪽', 23, BLUE)
arrow((1220, 672), (1380, 672), MUTED, both=True)
text(1060, 709, '전체 깊이: 벽 8 / 몬스터 32cm', 22)
text(1050, 520, '중심', 22, GREEN)
line([(1115, 537), (1280, 478)], GREEN, 2)
panel((60, 810, 1540, 940), 'C++ 계산과의 대응')
text(85, 870, 'Direction = Normalize(ProjectOnPlane(끝 − 처음, 평균 법선))     Side = 평균 법선 × Direction', 24)
text(85, 910, 'Bend = Clamp(BendDistance / Span, -0.35, 0.35)    ·    임의의 S자 전체를 재현하는 방식은 아님', 23)
save('03-decal-placement.png')

start('04  몬스터 부착: 뼈 기준 좌표를 저장하고 함께 이동',
      '월드 위치를 고정하지 않고, 맞은 뼈에 대한 상대 위치·방향을 유지한다.')
panel((60, 175, 760, 680), 'A. 맞은 순간: 월드 → 뼈 기준 좌표')
panel((800, 175, 1540, 680), 'B. 이동·회전 후: 뼈 기준 → 월드')


def bone(origin, angle):
    def local(x,y):
        return (origin[0]+x*math.cos(angle)-y*math.sin(angle),
                origin[1]+x*math.sin(angle)+y*math.cos(angle))
    skin=[local(125*math.cos(t), 150*math.sin(t)) for t in [i*2*math.pi/80 for i in range(81)]]
    d.polygon(skin, fill='#E3EAF0', outline=GRID, width=3)
    line([local(0,115),local(0,-115)], MUTED, 13)
    dot(origin,MUTED,13)
    arrow(origin,local(85,0),MUTED)
    arrow(origin,local(0,-100),MUTED)
    scar=[local(100-30*math.sin(math.pi*i/30),-65+130*i/30) for i in range(31)]
    line(scar,GREEN,9)
    p=local(80,-35)
    dot(p,ORANGE,10)
    dashed(origin,p,ORANGE)
    return p,local

p0,l0=bone((365,440),0)
p1,l1=bone((1145,440),-.6)
text(95, 588, '회색 축: 맞은 뼈 / 초록: 데칼 / 주황: 접촉점', 23)
text(840, 588, '뼈의 위치·회전이 바뀌어도 상대 위치 유지', 24)
text(145, 263, 'T_hit', 26, MUTED)
text(1275, 263, 'T_now', 26, MUTED)
text(485, 382, 'P_world', 24, ORANGE)
text(1250, 385, "P'_world", 24, ORANGE)
arrow((700,440),(850,440),BLUE,4)
text(685, 485, '시간 경과', 23, BLUE)
text(90, 707, 'P_local = Inverse(T_hit) × P_world', 29, BLUE)
text(820, 707, "P'_world = T_now × P_local", 29, BLUE)
panel((60, 780, 1540, 940), '부착의 범위')
text(85, 848, '법선도 뼈 기준으로 저장 · BoneName이 바뀌면 구간 분리 · 계산용 뼈 Transform의 스케일 제거', 24)
text(85, 893, '뼈 이동·회전은 추종하지만 피부 스키닝 변형까지 정확히 추종하지는 않음. 관절은 인게임 확인 필요.', 24, ORANGE)
save('04-monster-attachment.png')
