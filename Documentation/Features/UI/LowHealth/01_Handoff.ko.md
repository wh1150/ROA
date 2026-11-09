# 저체력 경고 사용법

## 회복 앰비언트

HP가 Warning Threshold(기본 30%) 이상으로 회복되면 후면 앰비언트가 화면 바깥에서 중앙으로 원형 경계를 따라 회복 색상으로 변한다.
다른 모든 요소의 시간차 블링크 소멸과 색상 전환이 모두 끝난 후에만 앰비언트 페이드 아웃을 시작한다.
`WBP_LowHealthWarning → Class Defaults → Low Health → Dismissal`에서 조절한다.

- Dismiss Stagger Duration: 첫 요소와 마지막 요소의 블링크 시작 시간차(기본 0.35초). 등장 지연과 독립적이며, 요소들을 이 시간 안에 고르게 분산한다.
- Ambient Recovery Color: 회복 색상. 현재 재생 쉴드 생성 TintColor와 같은 청색 `(0.04, 0.35, 1)`을 기본으로 설정.
- Ambient Recovery Color Duration: 색상 전환 시간(기본 0.25초).
- Ambient Recovery Color Curve: 색상 전환 커브. 미지정 시 선형.
- Ambient Fade Out Duration: 색상 전환 완료 후 사라지는 시간. 기존 설정값 유지.

재생 쉴드 색상 설정을 실시간 참조하지 않으며, 이후 쉴드 색상을 바꿀 때 회복 색상도 BP에서 맞출 수 있다.
원본 MI의 색상 알파·위젯 불투명도는 유지한다. 다른 경고 UI는 기존 역순 블링크를 그대로 사용한다.
재피격으로 저체력 상태가 되면 종료를 취소하고 원래 적색 경고로 복귀한다. 다음 진입도 원래 MI 색상으로 시작한다.

## 점 배경·화면 원·체력 표시

`WBP_LowHealthWarning` Designer에서 다음 묶음을 수정한다. C++은 배치·크기를 덮어쓰지 않는다.

- `TopDangerGroup / BottomDangerGroup`: 기존 DangerBand와 점 배경을 함께 탑재한다.
  `TopDotsSize / BottomDotsSize`의 높이가 점 배경 범위다. 아래쪽 Image는 Y 배율 -1로 중앙 방향으로 페이드한다.
- `ScreenRingsImage`: 화면 전체를 채우는 두 타원 선. 위아래가 화면 밖으로 잘리는 형태다.
- `HealthReadoutSize`: 좌상단 래디얼 HP와 오른쪽 숫자·경고 문구 묶음. 위치는 Overlay Slot Padding,
  링 크기는 `HealthRadialSize`, 글자·문구는 `HealthReadoutTexts`에서 수정한다.

`UI/Style/Materials/Instances/LowHealth` 아래 MI 설정:

- `MI_LowHealthBandDots`: DotSpacing / DotRadius, FadeStartX·Y / FadePowerX·Y, Opacity / WarningColor.
  해칭 인근에서 선명하고 아래쪽과 좌우 끝으로 갈수록 옅어진다. 점 크기는 바뀌지 않는다.
- `MI_LowHealthScreenRings`: CenterX·Y / RadiusX·Y / RingSpacing, Thickness / FeatherPixels / Opacity / WarningColor.
  RadiusY가 0.5보다 크면 위아래가 잘린다. 두께와 페더는 렌더 픽셀 단위다.
  Vertical Fade 그룹의 VerticalFadeStart는 화면 중앙에서 페이드가 시작되는 거리(0~0.5, 기본 0.2),
  VerticalFadePower는 감소 강도(기본 1.5)다. 중앙 높이는 유지하고 화면 위·아래 끝에서는 투명해진다.
- `MI_LowHealthRadial`: WarningColor는 체력 색, EmptyColor는 빈 링 색. OuterRadius / RingThickness / Opacity.
  Percent는 런타임 MVVM 값이므로 외형 조절용 고정값으로 사용하지 않는다.

View Bindings의 `TerPlayerHealthViewModel`은 Create Instance다.
`HPPercent → SetHealthGaugePercent`, `GetHPText → HealthValueText.Text`로 기존 라우터 데이터를 표시한다.
숫자는 `20 / 100`, 소수 체력은 `12.78 / 100`처럼 실제 값을 표시한다. 경고 문구 기본값은 `Your health is low`.
묶음은 기존 공용 등장/소멸 블링크에 참여하고 경고 문구에는 공용 복호화가 적용된다.
실시간 숫자는 이전 복호화 값이 새 HP를 덮어쓰지 않도록 텍스트 복호화 대상에서 제외한다.

HP 30% 아래부터 붉은 경고가 강해지고, 15% 아래부터 월드 채도도 감소한다.
경고 기준치 이상으로 회복하면 앰비언트는 페이드 아웃, 나머지 UI는 입장 역순으로 블링크 후 숨겨진다.
월드 탈색은 회복 보간으로 복원한다.
사망·Pawn 교체·위젯 제거 시에는 기존대로 즉시 정리한다.
중앙은 큰 타원형으로 선명하게 남기고, 좁은 바깥 영역에 적색 비네팅을 표시한다.
약한 찢어짐은 Low HP 전용 Surface를 통해 아이콘·문구를 포함한 전체에 적용한다.
양옆 눈금·수치·문구는 장식용이며 실제 온도나 고도를 나타내지 않는다.

## BP 설정

`/Game/Ter/UI/Hud/LowHealth/WBP_LowHealthWarning` Class Defaults → Low Health:

- Health → Warning Threshold: 기본 0.3. 이 비율부터 적색 경고를 시작한다.
- Health → Desaturation Threshold: 기본 0.15. 이 비율부터 월드 탈색을 시작한다.
- Intensity → Maximum Warning Opacity / Maximum Desaturation: 최대 경고·탈색량.
- Animation → Blend Duration / Blend Curve: 피해·회복 시 현재값에서 목표까지의 시간·커브.
- Appearance → Appear Max Delay / Appear Blink Duration / Appear Blink Interval:
  경고 진입 때 앰비언트를 제외한 루트 자식 묶음의 순서를 섞어 시간차로 블링크 등장한다(기본 0.35/0.18/0.06초).
  Max Delay는 마지막 묶음의 시작 지연이며 전체 등장 완료 시간은 여기에 Blink Duration을 더한 값이다.
  블링크 종료 후 해칭 이동·느낌표 반복 점멸·텍스트 복호화를 시작한다.
  좌우 눈금 다이얼은 두 인디케이터의 등장 블링크가 모두 끝난 후 카메라 회전량을 받는다.
  같은 경고 중 추가 피해에는 재시작하지 않는다.
- Appearance → Ambient Fade In Duration: 비네팅 AmbientImage는 지연·블링크 없이 페이드 인(기본 0.35초).
- Dismissal → Dismiss Blink Duration / Dismiss Blink Interval: 인디케이터 소멸 점멸 기간·주기
  (기본 0.24/0.06초). 이번 입장 순서를 거꾸로 적용하고, 기간 0은 해당 묶음의 점멸을 생략한다.
- Dismissal → Ambient Fade Out Duration: 앰비언트만 부드럽게 사라지는 시간(기본 0.35초).
  소멸은 현재 각 묶음의 알파에서 시작하며 가장 늦은 요소의 종료까지 기다린 뒤 전체를 숨긴다.
  회복 메시지가 반복돼도 소멸 시간을 늘리지 않는다. 다시 저체력이 되면 소멸만 취소하고 경고를 유지한다.
- Error Blink → Min/Max Opacity / Period: 느낌표의 알파 범위(기본 0.3~1)와 왕복 주기(게임 초).
  Image의 BP Render Opacity에 곱하며 숨김/재사용 시 원래 값으로 복원한다.
- Indicator Dial → Enabled / Sensitivity / Max Travel / Speed:
  카메라 좌우 회전 시 가로 눈금만 다이얼처럼 상하로 흐른다. BP 위젯 자체는 회전하지 않는다.
  기본 감도 0.02(눈금 간격/카메라 1도), 최대 ±4칸, 지수 보간 속도 1.5(1/초).
  오른쪽 회전은 왼쪽 눈금이 위로·오른쪽 눈금이 아래로 이동한다. 반대 회전은 반대로 이동한다.
  화살표·문구·바깥 디테일·상하 감쇠 영역은 고정한다. 멈추면 현재 눈금 위치를 유지한다.
  경고 종료·사망·Pawn 교체 시 오프셋을 0으로 복원한다. 일시정지 중에는 누적/보간하지 않는다.

`WBP_LowHealthWarning` Designer에서 비네팅 Image, 좌우 장식, 상하단 밴드를 배치한다.
상하단 해칭은 `WBP_LowHealthDangerBand`에서 수정한다. Root SizeBox의 Height Override가
밴드 높이(기본 24), BandImage가 해칭, DangerText가 경고 문구다.
BP 계층과 컨테이너를 C++이 생성하거나 재배치하지 않는다.
등장 연출의 단위는 Designer Root Overlay의 직접 자식이다. 같은 묶음에 넣은 내용은 함께 점멸한다.
AmbientImage는 별도 페이드 인 대상으로 구분한다. 모든 텍스트는 중첩 밴드까지 공용 복호화를 적용한다.
완료·회복·사망·위젯 재사용 시 원래 BP 불투명도를 복원한다. 자체 지속 점멸/노이즈는 별도로 유지한다.

추가 장식도 `WBP_LowHealthWarning` Designer에서 수정한다.

전체 회전용 IndicatorOrbit은 제거했다. 좌우 TelemetrySize와 DetailSize는 기존 정렬·패딩을 유지한다.
움직임은 MI_LowHealthTelemetry의 런타임 DialOffset만 변경하며 화살표와 텍스트는 영향을 받지 않는다.

- EllyWarningSize: 좌상단 묶음의 크기·Overlay Slot Padding.
- EllyIconFrameSize / EllyIconFrame: 엘리 아이콘과 공용 코너스캔 기준 영역. 정적 코너 Image 8개는 제거했다.
  Class Defaults → Low Health → Elly Corner Scan에서 공용 연출·색상·두께를 조절한다.
- EllyWarningTitle / EllyWarningInfo: 장식용 경고 문구·폰트·색상.
- EllyWarningTitleRow → EllyWarningIconSize / EllyWarningIcon: 제목 앞 Warning 아이콘.
  아이콘과 코너 영역의 BP Geometry를 기준으로 대각선→수평선→세로 끝선을 연결한다.
  Class Defaults → Low Health → Elly Leader의 Elbow Length / Cap Length / Thickness로 선을 조절한다.
- UpperRightErrorSize / LowerLeftErrorSize: 우상단·좌하단 에러 아이콘 크기·위치.
- 에러 아이콘은 MI_LowHealthErrorIcon을 사용한다.

## 머티리얼

`/Game/Ter/UI/Style/Materials/Instances/LowHealth`:

- MI_LowHealthAmbient: 중앙 타원과 적색 비네팅.
  - EllipseRadiusX/Y: 타원 반경 UV. 클수록 선명한 중앙 영역이 커진다.
  - Padding: 두 반경에 더하는 여백 UV. 양수면 중앙의 선명한 공간이 넓어진다.
  - FeatherWidth: 타원 테두리 안쪽으로 번지는 폭. 작을수록 화면을 적게 차지한다(기본 0.12).
  - AmbientOpacity: 비네팅 자체 알파. WarningColor: 색상.
- MI_LowHealthBand: 상하단 해칭의 WarningColor, HatchDensity, HatchDuty, LineWidth.
  - HatchSpeedPixels: 해칭이 중앙에서 바깥으로 흐르는 속도(px/게임 초). 0이면 정지한다.
  - SideFadeStart: 중앙에서 전체 폭의 30%(0.3)까지 선명, 이후 좌우 끝으로 감쇠. HP 임계값과 무관하다.
  - HatchFadeStart: Danger 양옆 각 해칭의 중앙에서 30%까지 선명, 양 끝으로 감쇠.
  - CenterGap / HatchWidth: Danger를 위한 중앙 반폭과 각 해칭 폭(UV).
  - UnderlineThickness / UnderlineDrop: 하단 연결선 두께(픽셀), 중앙이 내려가는 양(세로 UV).
  - Danger 문구·폰트·배치는 WBP_LowHealthDangerBand의 DangerText에서 수정한다.
- MI_LowHealthTelemetry: 좌우 눈금. 오른쪽은 BP Image를 좌우 반전해 재사용한다.
  - Curvature: 굴곡량. 0이면 직선이고, 양수면 원 둘레처럼 휜다.
  - TickCount / TickSpan: 눈금 개수와 세로 범위. 개수는 중앙 눈금을 위해 홀수로 계산한다.
  - MajorEvery: N개 간격마다 큰 눈금. Minor/Major Length·Thickness: 길이 UV·두께 픽셀.
  - ArrowPosition / ArrowX / ArrowSize: 화살표 세로 위치·가로 위치 UV·크기 픽셀.
  - VerticalFadeStart: 중앙에서 감쇠를 시작하는 세로 UV 거리(기본 0.2). TickSpan의 양 끝에서 0이 된다.
  - Opacity / WarningColor.A: 머티리얼 자체 알파. Image Color and Opacity·Render Opacity와 함께 곱해진다.
  - 좌우의 정적 보조 설명 텍스트는 BP Render Opacity로 별도 조정한다.
- MI_LowHealthSideDetail: 눈금과 분리한 수직선·위 ∩/아래 ∪ 꺾쇠·화살표 3개·채운 사각형 2개.
  - Thickness / Opacity / WarningColor / VerticalFadeStart: 선 두께(픽셀)·알파·색상·상하 감쇠 시작점.
  - LeftDetailSize / RightDetailSize에서 BP 배치·크기를 별도로 조정한다.
  - BracketGapPixels: 긴 수직선 끝과 위아래 꺾쇠 사이의 빈 간격(화면 픽셀).
- MI_LowHealthNoise: Low HP 화면 전체의 행 찢어짐·노이즈. NoiseAmount / TearPixels / JitterRate /
  RowDensity로 강도·이동 폭(px)·갱신 빈도·행 수를 조절한다.
- NoiseAmount / JitterRate는 해칭·눈금에만 있다. TearPixels / RowDensity는 해칭 전용이다.

마스터는 각각 `M_UI_LowHealthVignette`, `M_UI_LowHealthHatching`,
`M_UI_LowHealthTelemetry`, `M_UI_LowHealthSideDetail`이다. 기존 MI 경로는 유지한다.
비네팅은 시간 입력이나 MID 없이 정적 MI를 사용한다. 분리는 드로우콜 감소를 의미하지 않는다.
UI 마스터는 일반 Translucent 출력이며 RGB에 알파를 선곱하지 않는다. BP/Retainer 알파와 일관되게 합성한다.

경고에 새로 진입할 때 중첩 밴드를 포함한 텍스트에 공용 복호화를 재생한다.
Class Defaults → Low Health → Text의 Text Reveal / Text Reveal Interval에서 시간·블링크·간격을 조절한다.
같은 경고 중 추가 피해에는 재시작하지 않으며, 회복 완료·사망·Pawn 교체 때 원문을 복원한다.

## 생성 경로

Experience의 Activate Ter UI가 사용하는 `DA_HUDTestExtensions`에 등록되어 있다.
등록 클래스는 `WBP_LowHealthScreen`이며, 공용 Surface 부모의 HUDRetainer → HUDContent 아래에
`WBP_LowHealthWarning`을 BP로 탑재한다. Screen의 Effect Material은 MI_LowHealthNoise다.
노이즈는 아이콘·텍스트을 포함한 Low HP 화면에 적용되며 메뉴/일반 HUD에는 적용하지 않는다.
Root BP의 BackgroundEffectsPoint(`Ter.UI.Extension.HUD.Background`)는 HUDGroup의 첫 자식이며,
HUDLayer·HUDWidgets보다 아래, Menu·Modal보다 아래에 표시된다.
다른 Experience에서는 해당 Extension 데이터 또는 동일 매핑을 연결해야 한다.
컨트롤러나 카메라에 UI 생성 에셋 경로를 하드코딩하지 않는다.

월드 탈색은 카메라 Modifier로 처리하므로 HUD 글자·아이콘은 원색을 유지한다.
UI 경고는 플레이어의 전투 HUD 자동 숨김과 독립적이다. 일시정지 시 노이즈와 보간도 정지한다.
전체 노이즈용 캡처는 경고 중에만 활성화하며 정상 체력에서는 Retainer 효과를 우회한다.


소멸 블링크는 지정 기간 안에 지정 횟수를 반복하고 마지막 구간은 꺼진 상태로 끝난다.
전체 종료에서는 부모와 자식 모두 숨김을 유지한다. 자식 표시값은 다음 등장 연출에서만 적용한다.


소멸 블링크 설정은 Dismiss Blink Duration=0.25초, Dismiss Blink Count=3으로 변경했다.
기존 Interval 속성은 제거했으며, 공용 GetToggleBlink(정규화 시간, 횟수)에 직접 전달한다.
각 요소의 시작 시각은 Dismiss Stagger Duration으로 분산하고, 마지막 종료 뒤 앰비언트를 페이드한다.

종료 시 RestoreAppearance를 호출하지 않는다. Retainer 전환 프레임에 자식 전체가 다시 켜지는 것을 방지한다.
위젯 재사용의 초기 캐싱은 부모가 숨겨진 상태에서만 기본값을 복원한다.


코드 정리 후에도 BP 속성 이름·기본값·배치와 동작은 동일하다. 공용 블링크 0.25초/3회와
시간차 소멸 → 앰비언트 페이드, 종료 후 숨김 유지 규칙을 보존한다.
`MI_LowHealthAmbient → Recovery Sweep → Recovery Feather`로 색상 경계의 부드러운 폭을 화면 중앙에서 모서리까지의 거리 비율로 조절할 수 있다.
30% 이하에서 앰비언트·스크린 링·체력 표시·좌우 인디케이터가 공통 Blend Duration/Curve로 켜진다. 라디얼 점멸은 Low Health → Health의 Radial Pulse Min Opacity와 Period로 조절한다. Critical Threshold 기본값 15%에서 상하 Danger와 느낌표가 등장하며 점멸한다.
