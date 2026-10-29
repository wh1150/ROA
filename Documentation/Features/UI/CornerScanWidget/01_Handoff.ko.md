# 코너스캔 전용 위젯

## 자동화 검사 후 플레이 속도

Narsha 자동화 검사가 `NarshaMCP.BenchmarkMode 1`을 켜고 남길 수 있다. 이 상태는 프레임마다 1/60초를 진행하므로 Global Time Dilation이 1이어도 실제 FPS에 따라 게임 전체가 빨라질 수 있다. 검사 후에는 `NarshaMCP.BenchmarkMode 0`으로 해제하고 실제 시간 대비 게임 시간 진행률을 확인한다. 2026-10-29 발생 건은 해제 후 실제 37.02초 / 게임 37.00초로 정상 복구를 확인했다. 게임플레이 배율이나 코너스캔 설정을 바꿔 해결할 문제가 아니다.

`/Game/Ter/UI/Hud/TargetInfo/WBP_TargetCornerScan`을 새로 만들고 기존 타겟 HUD와
아머 레이아웃의 Overlay 첫 자식 `CornerScanMarker`로 배치한다.
부모 C++ 클래스는 TerTargetCornerScanWidget이다.
코너·점은 이 View가 계산해서 그리고, 배경은 BP의 `BackgroundBounds(SizeBox) → BackgroundImage(Image)`로 구성한다.

## 배경 변경

2026-10-19 수정: WBP_TargetInfoHUD의 `Target Info / Appearance / Materials / Background Material`을
지정하면 전용 CornerScanMarker에 전달된다. 기존 HUD 속성이 우선하며 런타임 Setter도 같은 경로다.
해당 속성을 비워 두면 초기화 시 전용 마커의 개별 기본값을 유지한다.
명시적으로 Set Background Material(None)을 호출하면 배경을 지운다.

`Target Info / Appearance / Materials / Background Padding`의 Left/Top/Right/Bottom으로
배경만 안쪽으로 줄인다. 단위는 px, 기본 0이며 타겟과 아머는 각 호스트에서 독립 설정한다.
음수는 실행 중 0으로 제한하고, 여백이 박스 크기를 넘으면 배경만 그리지 않는다.
코너/점/리드라인 영역은 유지하고, 소멸 시 패딩된 배경도 기존 박스 중앙으로 함께 수렴한다.

WBP_TargetInfoHUD의 Designer에서 `CornerScanMarker` 선택 → `Corner Scan / Background`:

- Background Material: UI용 MI 지정. 타겟 기본 연결은 MI_TargetInfo_Noise.
- Background Tint: 배경의 색상·알파 배율.

아머에도 배경이 필요하면 WBP_ArmorInfoLayout의 같은 자식 속성에서 따로 지정한다.
아머 배경은 기본 None이며 부모 타겟 값을 복사하지 않는다.
공통 기본 디자인은 WBP_TargetCornerScan의 Class Defaults에서 편집한다.
호스트 인스턴스가 Material을 재정의하면 그 값이 우선한다.

배경은 실제 렌더박스 내부에 그려지고 소멸 중 리드라인 중앙 수렴과 같은 진행률로
축소·페이드된다. 코너/내부 점은 그 위에 그리며 박스 밖까지 나가는 점 설정도 유지한다.
World pause는 기존 연출 시계를 통해 그대로 반영된다.

위젯은 전체 HUD 크기의 Overlay Fill 상태로 두고 위치·크기·부모를 C++에서 바꾸지 않는다.
그리기 영역만 타겟 로컬 → 전용 위젯 로컬 좌표로 변환한다(Tick 공간 기준).
HUDSurface의 RetainerBox 안에서도 위치가 어긋나지 않도록 Paint 시점에는 절대좌표를 쓰지 않는다.
이름이 다르거나 별도 WBP 안에 배치하면 `Bind Corner Scan Marker`로 명시적으로 연결한다.

이것은 화면 UI 배경이다. 적 실루엣 뒤에만 합성하는 Post Process와는 별도다.
호스트의 일반 BackgroundImage 연결과 전용 코너스캔 WBP 내부 BackgroundImage는 별개다.

## 2026-10-29 역할 정리

코너스캔 배경의 NativePaint 직접 그리기는 제거했다. 실제 배경 Image는 WBP_TargetCornerScan의 Designer에서 편집한다. C++은 렌더박스·패딩·축소 진행도로부터 Position/Size/Color만 계산하고, 변경 시 `OnBackgroundFrameChanged`를 호출한다. BP 그래프가 SizeBox 크기·위치와 Image 색상/알파를 적용한다. 머티리얼 교체는 `OnBackgroundMaterialChanged` → Image.SetBrushFromMaterial로 처리한다. 런타임 C++에서 위젯 생성·연결은 하지 않는다.

## 거리 비례 추적 댐핑

`WBP_TargetInfoHUD` 또는 `WBP_ArmorInfoLayout` Designer에서 `CornerScanMarker`를 선택하고 **Corner Scan → Tracking**을 편집한다. 공통 기본값은 `WBP_TargetCornerScan` Class Defaults에서 편집한다.

- `Damped Tracking`: 끄면 기존 즉시 추적.
- Position: 기본 속도 10, 거리 가속 80, 최대 속도 35, 데드존 0.002.
- Size: 기본 속도 6, 거리 가속 40, 최대 속도 24, 데드존 0.001.

속도는 지수 보간 계수(1/초)로 높을수록 빨리 붙는다. 거리 가속에는 `오차 / 화면 짧은 변`을 사용한다. 데드존 0.002는 화면 짧은 변의 0.2%다. 더 묵직하게 하려면 기본 속도를 낮추고, 멀리 벌어졌을 때 빨리 붙이려면 Distance Gain을 높인다. 최대 속도가 기본 속도보다 낮으면 기본 속도가 우선한다.

코너선·내부 점·배경은 같은 표시 박스를 사용한다. 실제 타겟 bounds, HP/아머 정보 배치, 게임플레이 판정은 변경하지 않는다. 최초 표시·타겟 변경·추적 유실 후 재표시는 새 박스에서 시작한다. 기존 코너스캔의 진입 스케일/회전·축소 연출은 그 위에 유지된다. 월드 정지 시 추적 시간도 진행하지 않는다.
