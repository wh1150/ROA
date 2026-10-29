# 코너스캔 View 분리 설계

## 자동화 도구 정리 조건

2026-10-29 월드 가속 원인은 코너스캔 댐핑이 아닌 Narsha 테스트 실행 래퍼의 벤치마크 모드 잔존이었다. 엔진 플러그인의 CUWebSocketEditorSubsystem.cpp에서 BenchmarkMode 1은 FApp::SetBenchmarking(true), SetFixedDeltaTime(1/60)을 적용한다. 실행 로그에서 도구의 해당 명령과 해제 누락을 확인했다. Global/Custom Time Dilation과 엔진 bUseFixedFrameRate만 확인하면 이 상태를 놓친다.

추후 run_automation_tests를 호출하면 성공/실패 여부와 무관하게 최종 단계에서 BenchmarkMode 0을 실행한다. 실행 중 PIE를 남길 때는 동일 월드에서 perf_counter 증가량과 GameplayStatics.GetTimeSeconds 증가량을 비교하여 정상 속도 복구를 확인한다. 게임 런타임 코드에 도구 상태를 강제로 리셋하는 로직은 넣지 않는다. 이 복구는 사용자 프로젝트·엔진 소스 수정 없이 도구의 기존 해제 명령으로 수행한다.

## 요구

사용자는 별도 BP 위젯 안에서 코너스캔 배경 MI를 편집하려고 한다.
기존 타이밍·커브·점·모서리·축소·아머 시작/스캔정보 시작 조건은 보존한다.
BP가 기존 Overlay에 전용 위젯을 배치하고 C++은 위젯 계층을 재구성하지 않는다.

## 책임

TerTargetInfoWidget: 월드 투영 바운드, 입장 애니메이션 시계와 판정, 리드라인, 정보 배치.
TerTargetCornerScanWidget: PaintCornerScan과 둘레 좌표 계산을 이관한 View.
BackgroundMaterial/BackgroundTint를 BP에 노출하고 계산된 배경 프레임을 BP Image로 전달한다.
2026-10-29: 가변 영역이라는 이유로 배경까지 NativePaint에서 그리던 구현은 폐기했다. 실제 배경 위젯 구성·배치는 BP가 담당한다.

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

## 현재 배경 출력 계약

SetMarkerState는 기존 월드 시간 시계와 좌표를 유지하며 UpdateBackgroundFrame을 호출한다. 프레임의 위치·크기·색상이 같으면 BP 이벤트를 반복하지 않는다. NativeConstruct에서 출력 캐시를 무효화해 위젯 재사용 시 다시 적용한다. 머티리얼은 변경 시 별도 이벤트로 전달하고 PreConstruct/Construct에서 재연결한다. NativePaint에는 모서리·점만 남아 있다. 배경의 SizeBox/Image는 에디터에서만 작성하며 런타임 트리를 재구성하지 않는다.

## 거리 비례 댐핑

호스트 UpdateCornerScanMarker가 기존 월드 DeltaTime을 SetMarkerState에 전달한다. View 내부에서 원시 bounds를 로컬 변환한 뒤 중심과 크기를 각각 TrackVector로 보간하여 표시용 ScreenBounds에 저장한다. 부모 HUD의 투영/HP/리드라인/안전 영역 계산에 쓰이는 원시 ScreenBounds는 변경하지 않는다.

TrackVector는 `min(max(BaseSpeed, MaxSpeed), BaseSpeed + Gain * Distance / ScreenShortSide)`로 지수 추적 계수를 구한다. 진행량은 `1-exp(-Speed*dt)`이며, 데드존 경계 밖의 오차만 추적한다. 오버슈트나 스프링 속도 상태는 없다. 위치·크기 설정은 독립이다. 화면 짧은 변으로 정규화해 해상도에 따른 반응 차이를 줄이고, viewport 크기가 바뀌면 이전 표시 bounds를 비율로 재기준화한다.

ResetMarkerAnimation에서 View.ResetTracking을 호출해 타겟 교체나 입장 재시작 시 이전 위치를 버린다. 유효하지 않은 bounds는 즉시 지우고, 비표시 상태는 추적 이력을 유지하지 않는다. 첫 유효 표시에서는 원시 위치에서 시작한다. DeltaTime이 0이면 기존 표시 위치를 유지한다(뷰포트 크기 변경에 따른 좌표 재기준화는 예외).

별도 Tick·타이머·동적 배열·월드 검색은 추가하지 않는다. 보이는 마커에서 기존 상태 갱신 중 벡터 2개와 Exp 최대 2회를 계산한다. 정지/데드존 이내에는 Exp를 생략한다. 표시 bounds의 소유자는 해당 View이며 ResetTracking/NativeConstruct/추적 유실이 무효화 지점이다. 실제 CPU/GPU 시간 개선을 측정한 작업은 아니다.
