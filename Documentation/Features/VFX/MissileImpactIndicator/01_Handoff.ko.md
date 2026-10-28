# 미사일 착탄 경고 사용 안내

## 구성과 연결

- `BP_Crunch_Missile`의 `Missile > Indicator > Impact Indicator Class`에
  `BP_MissileImpactIndicator`를 지정한다.
- 경고 BP/MI는 `/Game/Ter/Boss/Crunch/Projectile/Indicator`에 모아둔다.
- BP가 바닥 Plane, 경고 띠, 공중 링 2개, 수직 레이저, 문구 2개를 구성한다.
  C++은 컴포넌트를 만들지 않고 진행도와 소멸만 제어한다.
- 기준 반지름은 `Reference Radius`(cm). 실제 폭발 반경에 맞춰 XY 배율만 바뀌며
  공중 높이는 유지된다. 바닥에만 `MissileIndicator.Ground` 태그를 지정한다.

## 바닥 십자 그리드

`MI_MissileGround`의 `Grid` 그룹에서 조절한다.

| 속성 | 의미 |
|---|---|
| GridCells | Plane UV 한 변의 반복 개수 |
| GridArm | 한 셀 기준 십자 팔의 반길이 |
| GridLineWidth | 한 셀 기준 십자 반두께 |
| GridStartOpacity / GridEndOpacity | 비행 시작/착탄 직전 그리드 불투명도 |
| GridStartEmissive / GridEndEmissive | 비행 시작/착탄 직전 발광 |

십자는 비행 중 위치·간격·크기·길이가 고정된다. `GridProgress`는 C++이 전달하므로
런타임 값을 MI에서 수동 지정하지 않는다. BP `Indicator > Reveal > Grid Intensity Curve`는
X=비행 진행도, Y=강도 진행도(0~1)이며 미지정 시 선형이다.

## 등장·소멸

- 바닥은 즉시 표시한다. 나머지 MI의 `RevealStart`, `RevealWidth`는 전체 비행 시간의
  0~1 비율이다. 문구는 BP `Text Reveal Start`에서 조절한다.
- 착탄 시 `Blink Count`회, `Blink Duration` 월드 초 동안 공통 블링크 후 제거한다.
  미사일 제거와 경고 Actor 수명을 분리하여 종료 연출이 잘리지 않는다.
- 외부 취소로 미사일이 제거되면 경고는 즉시 제거한다.
- 경고 BP의 Actor Tags `DodgeWorldScan.Exclude`로 저스트 회피 월드 스캔에서 제외한다.
  메시·Text Render 모두 대상이며 공중 요소는 월드 Z, 바닥만 지면 경사를 따른다.

## 공중 요소 회전과 빠른 블링크

`BP_MissileImpactIndicator` Class Defaults에서 조절한다.

- `Indicator > Rotation > Rotation Speed`: 월드 Z축 기준 도/초. 기본 25, 음수는 역회전,
  0은 정지다. WarningBand/AirLower/AirUpper의 Component Tags에
  `MissileIndicator.Rotate`를 지정했다. 바닥·그리드·문구·레이저는 고정된다.
- `Indicator > Exit > Blink Duration`: 착탄 후 전체 블링크 시간. 기본 0.24초로 줄였다.
  `Blink Count`는 기존처럼 3회다. 시간을 줄이면 같은 횟수가 더 빠르게 반복된다.
- 회전은 생성 이후 숨겨진 공중 요소에도 진행되며, 등장 시 현재 각도로 나타난다.
  월드 pause/time dilation을 따르고 착탄 후 블링크 중에도 회전을 이어간다.

## 외형을 독립적으로 조절하기

모두 같은 `Indicator` 폴더의 MI에서 수정한다. 런타임 C++이 아래 스타일 값을 덮어쓰지 않는다.

| MI / 그룹 | 속성 | 의미 |
|---|---|---|
| MI_MissileWarningBand / Band | BandHeight | BP 실린더 높이 대비 띠 표시 높이(0~1). 기본 0.25 |
| 동일 | BandEdgeFeather | 띠 위·아래 페더 폭, 실린더 높이 비율 |
| MI_MissileGround / Ground · Center Mask | InnerMaskFeather | 내부 원 바깥 방향으로 채움·그리드가 나타나는 페더 폭 |
| 동일 / Ground · Cross Bars | RayColor | 작은 십자 그리드와 독립된 긴 십자 바 4개의 색 |
| 동일 / Ground · Outer Ring | OuterLineWidth / OuterLineColor / OuterLineOpacity | 바깥 이중 원형 선의 반두께·색·불투명도 |
| 동일 / Ground · Inner Ring | InnerLineWidth / InnerLineColor / InnerLineOpacity | 안쪽 원형 선의 반두께·색·불투명도 |
| MI_MissileWarningText / Text | TextColor / TextEmissive | Danger·보조 문구의 공통 색·발광 |

내부 원(`InnerRadius`) 안쪽에는 채움·그리드가 전혀 표시되지 않는다. 원형 테두리는 유지한다.
페더는 안쪽으로 침범하지 않고 반경 경계 바깥에서 시작한다.
반경·선 반두께·내부 마스크 페더는 Plane UV를 -1~1로 바꾼 좌표 단위이며,
실제 길이는 BP Plane 배율에 비례한다. 공중 링의 기존 LineWidth/Color/Opacity는 그대로다.
긴 바의 두께·불투명도는 기존 LineWidth/LineOpacity이며 원형 선과 분리됐다.
개별 문구색은 BP의 DangerText/DetailText → Text Render Color가 공통 MI 색에 곱해진다.
띠의 물리 높이·위치는 BP WarningBand의 Transform으로도 조절할 수 있다.

## 검증

진행/검증 결과는 `03_Progress.ko.md`를 참조한다.
