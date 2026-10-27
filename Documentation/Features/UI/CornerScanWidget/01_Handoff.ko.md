# 코너스캔 전용 위젯

`/Game/Ter/UI/Hud/TargetInfo/WBP_TargetCornerScan`을 새로 만들고 기존 타겟 HUD와
아머 레이아웃의 Overlay 첫 자식 `CornerScanMarker`로 배치한다.
부모 C++ 클래스는 TerTargetCornerScanWidget이다.
코너·점·배경은 이 View가 그리고 타겟 HUD는 영역과 현재 연출 시각만 전달한다.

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
직전 추가한 일반 BackgroundImage 연결은 코너스캔에 사용하지 않는다.
