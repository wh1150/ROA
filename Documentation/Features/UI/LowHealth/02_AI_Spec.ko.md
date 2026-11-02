# 설계와 책임

## 회복 시 후면 앰비언트 색상 전환

CachePresentation에서 BP AmbientImage의 MID 및 원본 WarningColor를 한 번 캐시한다.
BeginDismissal은 현재 색상을 전환 시작값으로 저장한다. UpdateDismissal은 공용 EvaluateTimedProgress로
회복 색상까지 보간한 후 AmbientFadeOutDuration 동안 기존 앰비언트 그룹의 알파를 내린다.
비앰비언트 그룹은 기존 DismissDelay/블링크를 유지하며, 부모 숨김은 색상 전환과 페이드까지 모두 완료한 뒤 실행한다.
회복 색상의 RGB만 사용하고 원본 WarningColor 알파는 보존한다. MID는 출력 색상이 바뀔 때만 갱신한다.
ResetEffect·소멸 취소 시 원본 경고 색상을 복원하고 NativeDestruct에서 MID 참조를 해제한다.
쉴드 VFX 컴포넌트/머테리얼 경로와 직접 연결하지 않는다. 기존 생성 TintColor `(0.04, 0.35, 1)`을
독립 BP 속성의 기본값으로 사용한다. UI 배치·MI 원본 에셋은 수정하지 않는다.

## 점 배경·두 타원·래디얼 HP 확장

- 사용자가 삭제한 기존 Elly 경고 묶음을 복원하지 않고, 현재 BP 구조에 HealthReadoutSize만 추가한다.
  기존 Root RenderOpacity 0.6 및 인디케이터 배치·MI 값은 보존한다.
- 정적 도형은 BP Image + 독립 UI 머테리얼로 구현한다. NativePaint나 C++ 레이아웃 생성은 추가하지 않는다.
  점·타원은 MID나 Tick 입력 없이 UV/미분으로 그린다. 하단 점 Image는 BP에서 Y를 반전한다.
- 두 DangerGroup은 점 배경과 기존 밴드를 하나의 등장 상태로 관리하며 기존 비순차 블링크를 재사용한다.
- ScreenRings의 최종 알파에 화면 UV.y 기반 상하 대칭 페이드를 곱한다. VerticalFadeStart/Power는 MI에 노출하며
  기존 반경·두께·페더·색상·Opacity와 독립적이다. 정적 셰이더 계산이므로 C++/Tick/MID 갱신은 추가하지 않는다.
- 기존 UTerPlayerHealthViewModel을 MVVM CreateInstance 소스로 사용한다. NativeConstruct는 BP View에서
  해당 인스턴스를 찾아 StartListening, NativeDestruct는 StopListening하고 참조/MID를 해제한다.
  저체력 기준·월드 탈색은 기존 HealthListener가 담당한다. 새로운 게임플레이 발행 경로는 만들지 않는다.
- HPPercent는 SetHealthGaugePercent로 전달해 BP Image의 MID Percent만 변경한다. 숫자는 기존 GetHPText를
  Text에 직접 바인딩한다. MID는 처음 한 번 캐시하고 값 변경 이벤트에만 setter를 호출한다.
- HealthValueText는 공용 복호화에서 제외한다. 복호화 완료값이 이후의 실시간 HP 값을 덮어쓰는 것을 막는다.
  정적 HealthWarningText는 기존 복호화/블링크를 그대로 사용한다.
- 머테리얼은 UI Translucent: RGB는 비선곱 색상, A는 마스크×Opacity×색상 알파다.
  전체 Retainer 노이즈의 AlphaComposite 경로와 혼동하지 않는다. 추가 Retainer는 생성하지 않는다.

## 요구사항

- Pragmata 레퍼런스의 적색 경고 분위기: 큰 중앙 타원형 비네팅, 좁은 가장자리 적색,
  미묘한 픽셀 찢어짐, 상하단 Danger 해칭, 좌우 장식 계기·인포그래픽.
- 사용자 확정: HP 30% 이하부터 점차 강화, HP 15% 이하 월드 탈색. 계기는 장식용.
- 사용자 후속 수정: 차지하는 영역 축소, 상하단 해칭은 별도 WBP로 수정 가능하게 분리.
- 상하단 밴드: 중앙 Danger 양옆에 해칭, 외측에는 규칙적인 장식 눈금, 아래에는 중앙이 내려간 연결선.
- 30%는 공간 기준이다. 전체 밴드와 각 해칭의 중앙에서 해당 폭의 0.3까지 선명하며 가장자리로 감쇠한다.
  Danger 텍스트는 별도 BP 텍스트여서 선명하게 유지된다. HP 기반 전체 강도 조절은 기존 경로를 유지한다.
- 좌우 눈금과 디테일 패스를 분리한다. 디테일은 같은 X좌표의 수직선 두 개와 끝을 감싸는 ∩/∪ 꺾쇠,
  중앙 화살표 3개·채운 사각형 2개다. 시간 입력·MID는 없고 BP Image에서 별도 배치한다.
- 엘리 정적 코너 Image 8개는 제거하고 기존 MakeCornerScan 공용 함수로 애니메이션을 그린다.
  BP EllyIconFrame의 현재 Geometry를 사용할 뿐 C++에서 계층·슬롯을 생성/변경하지 않는다.
  추가 타겟 추적 객체·월드 bounds 조회·새 전용 재생기는 만들지 않는다.
- 모든 경고 텍스트는 경고 활성 전환에서 한 번 공용 RevealWidgetText로 전달한다. 중첩 밴드 포함.
  동일 경고 중 피해 갱신은 연출을 재시작하지 않는다. Reset 시 공용 Extension StopAll로 원문을 복원한다.

## 파이프라인

Experience → ActivateTerUI → TerUIManager/Policy → Root Background Extension → WBP_LowHealthScreen
→ 공용 Surface의 Retainer/NamedSlot → WBP_LowHealthWarning.
기존 Root HUDGroup에 BackgroundEffectsPoint를 첫 자식으로 배치한다. HUD.Full은 기존 HUDScreen의
마지막 자식이라, 단순 Priority만으로는 일반 HUD 전체 아래임을 보장하지 못한다.
따라서 별도의 Background Extension Point를 BP에서 명시적으로 배치했다. 새 레이어 관리자나
컨트롤러 CreateWidget/AddToViewport 경로는 만들지 않았다.

GAS Health/MaxHealth 변경 → 기존 UI_Health_Changed 메시지 → UTerLowHealthWidget.
원본 체력 상태·실행 판정은 기존 게임플레이가 소유한다. 이 기능은 수치 표시가 없는 장식 연출이므로
추가 ViewModel/체력 저장소 없이 소유 PlayerState의 기존 메시지를 수신한다.
구독 직후 UI_Health_Request로 초기 스냅샷을 요청한다. 수신 전 경고는 꺼져 있다.

## 역할

- UTerLowHealthWidget: 임계값·최대 강도·보간, 메시지 구독, Pawn 교체·Destruct 정리.
- WBP_LowHealthWarning: 화면 구성, Image와 Band 위젯의 배치·크기·텍스트 디자인.
- WBP_LowHealthDangerBand: 상하단 해칭·문구와 Height Override. C++은 내부 BandImage의 MID만 캐시.
- M_UI_LowHealthVignette/MI_LowHealthAmbient: 정적 타원 비네팅. 크기·여백·페더·색상·알파만 제공.
- M_UI_LowHealthHatching/MI_LowHealthBand: 상하단 해칭·미세 찢어짐.
- M_UI_LowHealthTelemetry/MI_LowHealthTelemetry: 균일한 눈금, N칸마다 큰 눈금, 굴곡과 중앙 화살표·상하 감쇠.
- M_UI_LowHealthSideDetail/MI_LowHealthSideDetail: 사용자 그림의 분리된 보조 그래픽.
- WBP_LowHealthScreen: 공용 UTerHUDSurfaceWidget을 부모로 사용한 BP 조립. 전체 노이즈는 바깥 Retainer가
  내용 위젯의 NativePaint까지 캡처한다. LowHealthWidget 안쪽에 Retainer를 두면 코너스캔이 빠지므로 피한다.
- M_UI_LowHealthNoise: 기존 상하단 밴드와 동일 계열의 행 찢어짐/드롭아웃을 캡처 RGBA에 적용한다.
  캡처 텍스처는 선곱 색상이므로 이 합성 패스만 AlphaComposite다. 일반 도형의 Translucent 출력과 구분한다.
- UTerCameraModifier_LowHealth: 최종 월드 ColorSaturation만 적용. HUD에는 적용하지 않는다.

## 수명·비용

초기화 때 해칭·눈금 Image의 MID를 한 번 얻고 시간만 갱신한다. 비네팅은 정적 MI다.
전체 화면 노이즈 요구로 경고 중에만 추가 Retainer 캡처 한 개를 사용한다. 월드 씬 샘플링은 없다.
노이즈 MID는 초기화 시 외부 공용 Surface에서 가져와 기존 시간 갱신 목록에 넣으며 Tick에서 탐색하지 않는다.
CachePresentation은 초기 위젯·MID 캐싱만 담당하고, SetNoiseRendering은 경고 전환 때 캡처 활성화와
MID 교체를 담당한다. Surface 재설정으로 MID가 교체되면 이전 MID를 AnimatedMaterials에서 제거한다.
NativeDestruct는 메시지 해제·원문/아이콘/다이얼 복원 후 모든 강한 캐시 참조를 해제한다.
등장 연출은 초기화 때 BP Root Panel의 자식 묶음과 기본 RenderOpacity를 캐시한다.
BeginAppearance에서 앰비언트를 제외한 순서를 섞고 0~MaxDelay 사이에 균등 배분한다.
AmbientImage는 지연 0/독립 FadeInDuration으로 선형 페이드 인하며 점멸하지 않는다.
월드 EffectTime으로 공용 GetTextAppearAlpha를 평가하며 완료 상태는 다시 갱신하지 않는다.
텍스트의 부모 체인/중첩 UserWidget 소유자를 경고 진입 때만 추적해 소속 묶음의 블링크 종료 시각을 복호화에 더한다.
MID·느낌표·엘리 코너스캔의 시작 시각도 이때 캐시한다. 이후에는 EffectTime-StartTime으로 재생한다.
블링크 전/중 MID 재생 시간은 0이며, 전체 Surface 노이즈만 즉시 진행한다.
코너는 등장 블링크 중 완성 프레임을 표시하고 종료 직후 공용 코너스캔을 0초부터 재생한다.
좌우 다이얼은 두 눈금의 등장 완료 전에는 yaw 기준을 잡지 않아 뒤늦게 움직임이 튀지 않는다.
Reset에서는 모든 묶음의 BP 기본 알파를 복원한다. 느낌표 자체 점멸과 부모 등장 알파는 서로 곱해진다.
회복으로 경고 강도 목표가 0이 되면 bDismissing으로 진입한다. 현재 묶음별 알파를 보존하고
앰비언트는 1-정규화 진행도로 페이드 아웃한다. 나머지는 (최대 입장 지연-자기 입장 지연) 후 공용 블링크 소멸한다.
전체 루트 알파에는 블링크를 곱하지 않는다. 그래야 앰비언트가 점멸하지 않는다.
소멸 중 기존 연출 시계는 유지하고 별도의 DismissElapsed(월드 초)를 진행한다.
모든 묶음이 끝난 뒤에만 Reset/Hidden을 수행한다. 중간에 위젯이 숨겨져 마지막 소멸이 잘리지 않게 한다.
반복 회복은 타이머를 재시작하지 않는다. 저체력 재진입은 소멸만 취소하고 현재 연출 시계를 유지한다.
사망·Pawn 교체·Destruct는 소멸 대기 없이 정리한다. UI 숨김 이후에는 노이즈/캡처/구독 외 갱신이 남지 않는다.
느낌표는 BP 원래 불투명도를 초기화 시 저장하고 공용 GetBlinkPulse를 Min/Max 범위로 변환한다.
역할별 마스터 분리는 설정·셰이더 책임을 줄이기 위한 것이며,
드로우콜 감소나 실측 성능 향상을 의미하지 않는다. 기존 MI 경로와 사용자 색상은 보존한다.
알파 수정: AlphaComposite의 선곱 RGB 출력과 Slate 부모 알파의 합성 불일치를 피하도록,
도형 마스터 4종을 Translucent + RGB/Alpha 독립 출력으로 정리했다. 기존 아이콘 마스터는 변경하지 않는다.
전체 노이즈의 캡처 합성 패스는 앞서 명시한 AlphaComposite를 유지한다.
눈금 fade 종료점은 UV 끝이 아니라 TickSpan의 첫/마지막 눈금 중심으로 맞춘다.
해칭은 abs(X-center) 축에서 시간 위상을 이동시켜 양쪽이 동시에 바깥으로 흐른다.
BracketGapPixels는 선 두께를 고려한 실제 빈 간격이며 위/아래에 동일하게 적용한다.
엘리 리드라인은 BP EllyIconFrame 오른쪽 중앙에서 BP EllyWarningIcon 왼쪽 중앙까지 연결한다.
기존 BuildLeaderLine/MakeStroke를 사용하고 재사용 좌표 버퍼에 최대 3점을 만든다.
새 컨테이너는 BP 에셋에만 작성하고 C++은 현재 Geometry로 선을 계산한다. 전체 Surface 캡처 안에 포함된다.

## 카메라 회전 연동

활성 경고 중 PlayerCameraManager의 실제 CameraRotation.Yaw 차이를 FindDeltaAngleDegrees로 구한다.
최초 샘플과 카메라 매니저 교체에서는 기준만 갱신한다. ±180도 경계를 짧은 방향으로 처리한다.
DeltaYaw × Sensitivity를 목표 눈금 오프셋에 누적하고 ±MaxTravel로 제한한다. DeltaSeconds를 다시 곱하지 않는다.
현재 오프셋은 1-exp(-Speed*WorldDeltaSeconds)로 목표를 추적한다. 카메라가 멈춰도 목표는 유지한다.
완료 오차 이내에서는 MID setter를 호출하지 않는다. Hidden에서는 기존 위젯 Tick도 멈춘다.
좌우 MID는 초기화 때 한 번 얻고 캐시한다. 왼쪽은 -오프셋, 오른쪽은 +오프셋을 DialOffset에 전달한다.
셰이더의 눈금 index와 tickY만 이동한다. 큰 눈금도 함께 흐르고 곡률은 현재 y에서 평가한다.
경계는 index가 아니라 현재 tickY로 잘라 새 눈금이 들어올 수 있게 한다. 고정 화살표·상하 페더·문구는 유지한다.
BP 전체 회전 컨테이너는 제거했다. C++은 위젯 계층·RenderTransform을 변경하지 않는다.
Reset 시 누적·표시 오프셋과 카메라 이력을 지운다. 새 타겟 목록을 Tick마다 수집하거나 MID를 만들지 않는다.
정상 체력에서는 Hidden으로 투영·그리기·위젯 Tick을 멈춘다. 체력 메시지가 다시 활성화한다.
활성 중에만 월드 DeltaSeconds로 노이즈 시간을 갱신한다. 일시정지 시 setter를 전송하지 않는다.
강도가 같으면 보간을 재시작하지 않는다. 회복 중 피해가 와도 현재값에서 이어간다.
탈색 Modifier는 필요할 때만 생성하고, 회복 완료·사망·Pawn 교체·위젯 제거 때 해제한다.
색상 세팅은 탈색량이 바뀔 때만 변경한다. 실제 CPU/GPU 절감 시간은 측정하지 않았다.

## 재현

HUDTest에서 실제 GAS Health를 20%/5%/원래 값으로 바꿔 기존 메시지 경로를 검증했다.
테스트 HP는 원복했으며 기본 전투 수치·입력 매핑·기존 Ch1 맵은 수정하지 않는다.
에셋 작성 보조 스크립트는 Saved/AuthorLowHealth.py와 Saved/SplitLowHealthMaterials.py다.
밴드 후속 수정 스크립트는 Saved/UpdateLowHealthBand.py이며 역시 중복 실행하지 않는다.
좌우 장식·아이콘 배치 초안은 Saved/UpdateLowHealthDetails.py이며 이후 에디터에서 아이콘 MI와
코너 선의 WhiteSquareTexture 브러시·경고 문구 색상을 보정했다. 지속적인 디자인 수정은 BP/MI를 기준으로 한다.
마스터 분리 시 기존 MI를 백업하고 부모·유효 파라미터만 이식한다. 재실행용 초기화 스크립트가 아니므로
기존 에셋에 무조건 실행하지 않는다. 외형의 지속적인 수정은 BP와 MI에서 한다.


회복 종료 순서 보정: BeginDismissal에서 유효한 비앰비언트 그룹의 최대 DismissDelay+DismissBlinkDuration을
한 번 계산한다. 앰비언트 DismissDelay는 해당 종료 시각과 색상 전환 기간 중 큰 값이다.
UpdateDismissal에서는 이 지연을 사용해 다른 UI가 완전히 사라진 후 페이드하며, 추가 Tick 수집이나 타이머는 없다.


소멸 간격은 등장 지연을 그대로 재사용하지 않는다. BeginDismissal에서 유효한 비앰비언트 그룹을
등장 지연 역순(동일 지연은 인덱스 역순)으로 정렬하고 DismissStaggerDuration에 고르게 분산한다.
수집·정렬은 회복 시작 이벤트 한 번에만 실행하며, 앰비언트는 마지막 블링크 완료 시각을 기다린다.
등장 지연이 모두 0이어도 소멸 시간차는 유지된다.


재점등 원인: 생성용 GetTextAppearAlpha의 절대 시간 나머지 연산은 Duration/Period가 정수가 아니면
끝에 새로운 ON 반주기가 잘려 나타난다(실제 BP 0.2/0.06의 0.18~0.2초). 소멸은 공용 GetToggleBlink를
정규화 시간과 반올림 정수 주기로 호출하고 완료 시 0을 고정한다. 공용 생성 함수 자체는 변경하지 않는다.
ResetEffect는 부모 opacity 0/Hidden을 먼저 적용하고 Retainer 우회·자식 기본값 복원은 나중에 수행한다.


최종 소멸 설정 정정: 주기→횟수 환산을 제거하고 DismissBlinkCount를 공용 GetToggleBlink로 직접 전달한다.
Duration 기본 0.25초, Count 기본 3. 완료 분기는 alpha=0을 유지하므로 GetToggleBlink의 Progress=1 재점등을 호출하지 않는다.


종료 복원 정정: 실제 프레임 추적에서 블링크 완료 후 각 그룹은 0을 유지했으나 ResetEffect에서
모든 그룹을 일괄 기본 opacity로 복원했다. 이제 종료는 부모 Hidden/opacity0 및 자식 opacity0을 유지하며
다음 BeginAppearance/UpdateAppearance가 캐시된 BaseOpacity를 적용한다. 재사용 시 NativeConstruct는
부모 숨김 상태에서만 RestoreAppearance 후 다시 캐시한다. 재피격의 소멸 취소는 기존 복귀를 유지한다.
종료 프레임과 Retainer 모드 전환에서 복원될 시각 콘텐츠를 없애는 것이 목적이다.


## Low HP 상태·함수 정리

- FPresentationState / PresentationStates: 등장·소멸이 공유하는 그룹 상태임을 명시.
- AppearDelay는 등장 지연, DismissDelay는 소멸 지연, bAmbient는 블링크 대신 페이드하는 그룹이다.
- ResetPresentation(bool bRestoreOpacity)에 그룹 완료 상태·opacity 처리를 모은다.
  false는 종료 숨김 유지, true는 숨긴 상태의 NativeConstruct 캐시 준비 또는 재피격 취소 복귀에 사용한다.
- NativeTick은 UpdateStrength / UpdateDesaturation / 등장 갱신 / UpdateMaterialTimes / 소멸 순서를 관리한다.
- ResetPresentation은 같은 값 setter를 생략하되 종료 0과 기본값은 정확히 반영한다.
- BP UPROPERTY/UFUNCTION 이름·카테고리·기본값과 위젯 트리는 변경하지 않는다.
- 정렬·수집은 기존 진입/회복 이벤트에서만 수행하고 Tick에 새로운 할당·조회·캐시는 추가하지 않는다.
