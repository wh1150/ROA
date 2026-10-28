> 2026-10-28: 이 바닥 레이더는 DodgeWorldScan으로 대체되었다. 현재 설정/사용법은 ../DodgeWorldScan/01_Handoff.ko.md를 참고한다. 아래는 이전 기능 기록이며 기존 데이터는 보존한다.

# 저스트 회피 바닥 링과 적 방향 표시

저스트 회피가 실제로 성공하면 플레이어를 따라가는 바닥 링이 반지름 3→6→10m 순서로 나타난다. 함께 유지한 뒤 공통 블링크 3회로 사라진다. 링 색은 3m가 가장 밝고 6m·10m 순으로 어두우며 월드 화면 자체의 밝기는 바꾸지 않는다.

플레이어 BP CharacterMovement의 Locomotion Data에 지정된 `DA_PlayerMovmentProfile` → `Just Dodge Radar` → `Dodge Radar`에서 설정한다.

- Material: `MI_TerDodgeRadarPP`. 비우면 효과를 끈다.
- Ring Radii Meters: 등장 순서대로 반지름 X/Y/Z(m).
- Ring Color / Ring Brightness: 기준 색과 각 링의 밝기. 기본 밝기는 1 / 0.65 / 0.35.
- Ring Width: 선 두께(cm).
- Reveal Duration / Ring Interval / Reveal Curve: 각 링의 등장 시간·등장 간격·정규화 커브.
- Hold Duration: 마지막 링 완성 후 함께 유지하는 시간.
- Blink Duration / Blink Count: 종료 점멸의 전체 시간·횟수.
- Enemy Radius Meters: 주변 적 검색 반경. 기본 20m.
- Search Interval: 새 적을 찾는 간격. 이미 찾은 적의 발 위치는 매 프레임 갱신한다.
- Indicator Start / Width / Color: 플레이어에서 시작하는 거리(cm), 최대 반폭(cm), 빨간 영역의 색과 알파.
- Ground Height Tolerance: 바닥 단차 허용량(cm). 벽은 표면 노멀로 제외한다.

적은 기존 락온이 가능한 살아 있는 Pawn 기준이다. 인디케이터는 플레이어에서 적 방향으로 길게 늘어난 영역이며, 끝점은 대상의 캡슐 바닥/현재 바닥 충돌 위치다. 물리 검색 범위 안의 적을 고정 개수로 잘라내지 않는다.

적의 충돌 오브젝트 채널은 기본 Pawn뿐 아니라 프로젝트 전용 Enemy도 검색한다. 가까운 적은 시작 거리를 대상 거리의 25% 이하로 줄이므로, Indicator Start 기본값 150cm보다 가깝다는 이유로 숨기지 않는다. 실제 표시 제외 거리는 수평 거리 1cm 미만 또는 검색 반경 초과다.

시간은 월드 정지·시간 배율을 따른다. 종료 중 다시 저스트 회피하면 완료된 링을 유지한 채 유지 시간을 새로 확보한다. 등장 도중이면 현재 진행에서 이어간다. 기존 저스트 회피·대쉬 화면 효과는 유지하며 HUD 레이아웃은 바꾸지 않는다.

에셋: `/Game/Ter/VFX/Movement/DodgeRadar/Materials/M_TerDodgeRadarPP`, `MI_TerDodgeRadarPP`.

## 월드 거리 텍스트

각 링의 마지막 저스트 회피 대상 방향·반대 방향에 하나씩 총 6개를 표시한다. `3m / 6m / 10m` 문자열은 반지름 설정에서 자동 생성한다. 각 링의 등장 완료 시 나타나고 종료 블링크를 함께 따른다. 글자는 바닥에 눕히지 않고 수직으로 세우며 Yaw만 회전해 현재 카메라를 바라본다.

- Dodge Radar → Distance Labels → Distance Label Class: `BP_DodgeRadarDistanceLabel`.
- Distance Label Height: 링 위 기준점의 Z 보정(cm). 현재 사용자 설정 0.2cm를 유지한다. 이전 3m 부유 배치는 사용하지 않는다.
- 폰트·글자 크기·색·정렬: `/Game/Ter/VFX/Movement/DodgeRadar/BP_DodgeRadarDistanceLabel`의 `DistanceText` Text Render 컴포넌트에서 수정한다. 현재 사용자 World Size 15cm와 파란 글자 색상을 유지했다.

클래스를 비우면 거리 텍스트만 생략한다. BP에 Text Render 하나를 구성하며 C++은 구성·폰트·크기·색을 덮어쓰지 않는다. 바닥 충돌이 없는 지점은 표기를 숨긴다. 일반 월드 텍스트이므로 뒤에 있거나 장애물에 가려진 글자는 보이지 않을 수 있다.

색적 인디케이터는 플레이어 쪽 시작점에서 진하고, 길이 중간에서 알파 50%, 적 발밑 끝점에서 0%가 되는 선형 그라데이션을 사용한다. 전체 최대 불투명도는 Indicator Color의 A로 조절한다.

인디케이터 외곽 부드러움은 MI_TerDodgeRadarPP → Indicator → IndicatorEdgeFeather로 조절한다. 기본 0.35, 0은 기존 AA 테두리, 1은 중심부터 외곽까지 넓게 흐려진다. 테두리 안쪽으로 알파를 부드럽게 줄여 끝점/크기를 유지하고, 적 발밑 방향의 길이 그라데이션과 함께 적용한다.


## 링 위 수직선과 독립 텍스트 오프셋 (2026-10-28)
긴 중앙선은 가상 기준이며 표시하지 않는다. 앞뒤 각 3개, 총 6개 링 기준점에서 수직선만 위로 나온다. 기존 가로 연결선과 끝 눈금은 제거했다. 텍스트는 수직선과 같은 루트 아래 별도 컴포넌트이므로 각각 위치를 조절한다.

BP_DodgeRadarDistanceLabel의 컴포넌트 Details에서 설정:
- RingLabelStem → Transform → Scale Z: 선 길이. 표시 영역은 100cm 기준이므로 0.4=40cm, 1=100cm. AA용 메시 여백은 실제 선 크기에 포함되지 않는다.
- RingLabelStem → Location XYZ: 수직선 중심의 독립 오프셋. 현재 Z=20cm이므로 40cm 선이 기준점부터 위로 뻗는다. 시작점을 기준점에 맞추려면 Z를 선 길이의 절반으로 설정한다. Scale Y는 두께(0.02=2cm). 평면 메시이므로 Scale X는 선 두께에 사용하지 않는다.
- DistanceText → Location XYZ: 텍스트 독립 오프셋. 현재 Y=18cm, Z=40cm로 선 위쪽 옆에 표시한다.
- 텍스트 글꼴/색상/크기는 DistanceText에서 조절한다. 사용자 World Size 15와 파란색을 보존했다.
- 선 색상은 Materials/MI_DodgeRadarLabelLine → LineColor.

프로필 Distance Label Height는 두 요소가 공유하는 링 기준점의 높이 보정이며 사용자 값 0.2cm를 유지했다. 선과 텍스트를 따로 옮기려면 해당 컴포넌트 Location을 사용한다.
C++ 변경이나 추가 Tick은 없다. 선은 충돌/그림자가 없고, 기존 Actor의 수명·블링크를 함께 따른다. BP 컴파일 오류0 및 최종 컴포넌트 구조/변환 확인 완료. 실제 게임 화면에서의 가독성 검수는 별도다.


## 수직선 AA (2026-10-28)
MI_DodgeRadarLabelLine → Anti Aliasing → EdgeAA로 가장자리 AA 폭을 조절한다. 기본1은 화면 약1픽셀 전이, 0.5는 더 날카롭게, 1.5는 더 부드럽게 한다. 큰 값은 얇은 선의 투명 영역을 넓히므로 기본1을 권장한다. 색상은 기존 LineColor를 사용한다.
Cube 대신 SM_DodgeRadarLabelAA 평면 메시(YZ 방향)를 사용한다. 메시 크기는 Y/Z 200cm이지만 중앙 100cm만 표시하고 주변은 AA용 투명 여백이다. 따라서 이전 Scale Y/Z와 실제 선 두께/길이가 동일하다. 선은 Translucent/Unlit/Two Sided이고 깊이 검사를 유지하므로 장애물 뒤에서는 가려진다.
픽셀 미분 기반 사각형 커버리지를 Opacity에 사용한다. 전체 선을 흐리는 텍스처 필터가 아니며 추가 텍스처 샘플/PP 패스/런타임 Tick은 없다. 서브픽셀보다 얇아지는 선은 픽셀 커버리지에 따라 자연스럽게 옅어진다.
사용자 위치 (21,-109,-73), Scale (0.02,0.02,0.1975), 수정한 LineColor를 유지했다. BP 컴파일 오류0, 셰이더 통계 조회/컴파일 오류 로그 없음, UV 0..1 및 YZ 메시 bounds를 확인했다. 실제 카메라 거리별 계단·잔상 검수는 별도다.


## 카메라 기준 회전 (2026-10-28)
거리 텍스트와 수직선은 현재 카메라 위치를 향하도록 수직(Yaw) 회전한다. Pitch/Roll은 0으로 유지한다. 링의 앞/뒤 배치는 마지막 저스트 회피 대상 방향 기준이며 총 6개를 유지한다. BP 선/텍스트 오프셋은 대상 방향 로컬 좌표에 적용되며 카메라 회전으로 위치가 바뀌지 않는다. BP 레이아웃/외형/머티리얼 값은 변경하지 않았다.


## 마지막 저스트 회피 대상 기준선 (2026-10-28, 최신 동작)
저스트 회피 성공 메시지의 Attacker를 추적한다. 링의 중심은 플레이어를 따라가되, 3/6/10m 표기 위치는 플레이어→마지막 회피 대상의 수평 방향과 그 반대 방향에 배치한다. 대상이 움직이면 효과 동안 기준선이 함께 회전한다. 새 저스트 회피가 성공하면 추적 대상도 교체된다. 대상 소멸/수평 방향 상실 시 마지막 유효 방향을 유지하며, 최초부터 대상이 없으면 시작 시 플레이어 방향을 사용한다.

BP의 RingLabelStem/DistanceText Location XYZ는 대상 기준 X=대상 방향, Y=그 오른쪽, Z=위 방향 오프셋이다. 각 요소의 위치와 길이/색/폰트/AA는 기존 BP/MI에서 조절한다. 표시 면은 각 요소의 위치에서 카메라를 바라보며 수직을 유지한다. 카메라 이동이나 플레이어의 제자리 회전으로 오프셋 위치가 휘둘리지 않는다.
대상은 약한 참조이며 효과 종료 시 해제한다. 메시지 발행 위치/데이터 형식은 변경하지 않았고, UI가 적이나 전투 시스템을 직접 제어하지 않는다.


## 리베이스 후 Unity 빌드 보정 (2026-10-28)
블링크 시간을 0초로 설정해도 Unity 빌드에서 0 나누기 경고가 발생하지 않도록 분모를 최소 양수로 보호한다. 0초일 때는 기존 종료 조건에 따라 블링크 없이 종료된다.


## 레이더 전체 On/Off (2026-10-28)
DA_PlayerMovmentProfile → Just Dodge Radar → Dodge Radar → Enable Dodge Radar 체크로 레이더 전체를 제어한다. 기본 true로 기존 에셋의 동작을 유지한다. false면 다음 저스트 회피 이벤트에서 동심원/적 인디케이터/거리 텍스트/수직선의 시작을 생략한다. 해당 이벤트 시 이미 재생 중인 레이더도 정리한다. 대쉬 타원 블러/색수차 및 기존 저스트 회피 효과와는 독립적이다.
데이터 에셋 값은 회피 이벤트 때 읽는다. 재생 중인 효과의 매 프레임 설정을 폴링하는 옵션은 아니다. false일 때는 MID/데이터 텍스처/거리 Actor 생성과 적 검색을 실행하지 않는다.
