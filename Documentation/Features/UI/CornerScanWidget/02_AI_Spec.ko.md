# 코너스캔 View 분리 설계

## 요구

사용자는 별도 BP 위젯 안에서 코너스캔 배경 MI를 편집하려고 한다.
기존 타이밍·커브·점·모서리·축소·아머 시작/스캔정보 시작 조건은 보존한다.
BP가 기존 Overlay에 전용 위젯을 배치하고 C++은 위젯 계층을 재구성하지 않는다.

## 책임

TerTargetInfoWidget: 월드 투영 바운드, 입장 애니메이션 시계와 판정, 리드라인, 정보 배치.
TerTargetCornerScanWidget: PaintCornerScan과 둘레 좌표 계산을 이관한 View.
BackgroundMaterial/BackgroundTint를 BP에 노출하고 계산된 박스 내부에 브러시를 그린다.
이 브러시는 가변 렌더박스를 사용하는 알고리즘 그리기이며 레이아웃 컨테이너는 생성하지 않는다.

호스트의 UpdateCornerScanMarker가 SetMarkerState로 Settings/Elapsed/EraseStart/
InnerExpandDuration/Expansion/Thickness/Color/표시 여부를 전달한다.
View는 SourceGeometry로 절대 좌표를 저장한 뒤 Paint 시 자신의 Geometry로 로컬 변환한다.
동일 설정/시계를 복사해 사용하므로 아머와 타겟은 독립적인 기존 설정을 유지한다.
View는 자체 타이머를 만들지 않는다. 부모 델타가 멈추면 연출도 멈춘다.
NativePaint에서 부모 HUD의 기존 직접 코너 그리기는 제거하여 중복 표시를 막는다.
Signal Loss 경로에서는 View 상태도 갱신하여 오래된 마커를 남기지 않는다.

## BP 연결

SeparateTargetCornerScanWidget.py는 명시적 에디터 작업으로 새 WBP를 만들고
WBP_TargetInfoHUD와 WBP_ArmorInfoLayout의 기존 Overlay에 첫 자식으로 배치한다.
기존 내용의 부모·슬롯은 유지한다. 새 슬롯만 Fill/HitTestInvisible로 지정한다.
기존 BP의 최초 변경 전 백업은 Saved/Backups/CornerScanWidget에 보존한다.
BindWidgetOptional CornerScanMarker로 런타임 자동 연결하며 다른 이름은 BP Bind 함수를 제공한다.

기존 일반 BackgroundImage API는 호환성을 위해 유지한다.
2026-10-19: SetBackgroundMaterial이 CornerScanMarker에도 전달하도록 수정했다.
기존 HUD Appearance에 지정한 MI가 분리한 View에 반영되지 않던 누락을 복구한다.
NativePreConstruct와 늦은 BindCornerScanMarker 모두 HUD의 비어 있지 않은 값을 전달한다.
HUD 값이 None인 초기화는 View 기본값을 유지하고 명시적 Setter(None)는 View도 지운다.

2026-10-19 BackgroundPadding은 HUD Appearance/Materials의 FMargin 속성이다.
SetMarkerState로 View에 전달하고 Geometry.Scale로 나눠 실제 px 여백을 반영한다.
GetBackgroundBounds는 ScreenBounds의 Min에 Left/Top을 더하고 Max에서 Right/Bottom을 뺀다.
유효하지 않은 크기는 배경만 생략한다. 이후 원래 ScreenBounds 중앙 기준으로 Expansion을 곱하여
비대칭 패딩도 기존 리드라인 수렴 위치와 같은 중앙에서 끝나도록 한다. 위젯 슬롯은 변경하지 않는다.
