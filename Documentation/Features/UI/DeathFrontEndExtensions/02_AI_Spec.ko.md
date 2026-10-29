# 설계

## 요구사항과 책임
기존 Death/Reboot 클래스를 유지하고 WBP_TerUIFrontEndScreen의 기존 Full Extension을 통해 생성한다. 추가 화면 관리 클래스나 Death/Reboot 전용 Extension Point를 만들지 않는다.
- Experience: 호스트/Extension 데이터 선로딩 및 수명.
- BP: 위젯 트리, 전체 화면 Image와 슬롯 배치.
- Death/Reboot NativeConstruct/Destruct: 컨트롤러에 인스턴스 등록/해제.
- 컨트롤러: 기존 GAS 태그 구독과 리스폰 페이드 계약, 약한 인스턴스 참조.
- GameMode: 기존 리스폰 순서와 완료 확인.

## Full 배치의 엔진 조건
UDynamicEntryBoxBase::AddEntryChild의 Overlay 경로는 SpacingPattern이 비어 있으면 EntrySpacing 부호에 따라 HAlign/VAlign을 Left/Top으로 덮어쓴다. 따라서 EntryBoxType=Overlay, 엔트리 가로/세로 Fill, SpacingPattern=[(0,0)], EntrySpacing=(0,0)을 함께 설정한다. 외부 OverlaySlot은 Fill/Fill, Padding=0. 단순히 Fill만 지정하거나 두 화면을 Horizontal에 넣으면 전체 화면 중첩 계약을 충족하지 못한다.

## 수명·비용
Extension 호스트와 생성되어 비활성 시 Collapse. 재사망 시 재사용. 연출용 CoreTicker는 완료/취소/Destruct에서 정지한다. Pawn 교체 중 커버를 유지하고 재등록 시 현재 진행도를 동기화한다. 기존 실제 시간 기반 전환 계약과 일반 로딩 커버는 유지한다.

## 보존 및 복구
사용자 에셋 이동(FrontEnd/DeathScreen), 스타일/경험 설정을 보존한다. 원래 이관 전 백업은 Saved/Backups/DeathFrontEndExtensions, Full 통합 전 백업은 Saved/Backups/DeathFullExtension.
첫 Full 통합 시도는 중복 에디터의 파일 잠금 Error 32로 저장 실패했다. 사용자 종료 확인 후 재저장하며 save_asset 반환값과 저장 로그를 검증한다. Saved/FixDeathFullExtension.py가 최신 배치 작성 스크립트이며 과거 AuthorDeathFrontEndExtensions.py의 전용 포인트 생성은 재사용하지 않는다.

## 텍스트 연출 연결
UTerUIEffectLibrary::RevealWidgetText → 기존 UTerUITextRevealExtension을 재사용한다. Death 행 생성 간격은 IntroDuration/행수 유지. 오류 설명 시작 지연 .9초/간격 .5초, 제목 2.4초는 기존 DeathIntro 트랙의 등장 시점을 이관한 BP 조절값이다. 제목/설명 RenderOpacity 트랙 4개만 삭제했고 배경과 후속 ErrorPulse는 보존한다.
Reboot는 BeginTransition의 reveal 방향에서 한 번 행별 재생을 예약한다. SetRebootProgress는 Text opacity를 건드리지 않고 기존 BP LeftTerminalFX/RightTerminalFX 부모에 종료 Fade만 적용한다. 서로 다른 출력 채널로 충돌을 막고 매 프레임 Play를 재호출하지 않는다.
공용 확장에 StopAll을 추가해 완료 전 종료 시 원문과 기본 불투명도를 복원한다. Death 활성화/종료 및 Reboot 전환 재시작/종료에서 호출한다. 완료된 재생은 기존 경로처럼 목록에서 제거되어 Tick 요청을 중단한다.

## 월드 전체 찢김 경로
Death NativeOnActivated → FTerCameraScreenNoiseMessage(소유 PlayerController, Source, BP 설정) → Ter.Camera.Message.Effect.ScreenNoise → 로컬 ATerPlayerCameraManager 소유자 필터 → 기존 UTerCameraModifier_Effects의 독립 ScreenNoise 채널. BeginExit는 같은 Source로 Stop을 보낸다. 이전 위젯의 Stop으로 새 요청을 취소하지 않는다.
월드 PP는 SceneTexture PostProcessInput0를 샘플링한다. HUD Retainer 텍스처를 월드에 재사용하지 않는다. 가로 행/조각 기반 UV 이동과 길게 찢어지는 띠, RGB 분리, 드롭아웃 패턴을 동일한 계열로 구성했다. 씬 버퍼 UV와 ViewportUV/픽셀 크기를 구분하며 UV는 SceneTexture 경계에 Clamp한다.
MI는 Death BP의 hard reference로 Extension 번들 로딩에 포함되며 런타임 LoadObject 경로는 없다. 재요청 중 동일 MI는 MID를 재사용하고 완료/Source 무효/해제/카메라 EndPlay에서 참조를 해제한다. 활성 기간에만 NoiseAge/NoiseStrength를 갱신하고 정적인 패턴 값은 MI가 소유한다.
Death UI와 같은 실제 시간 시계를 사용한다. 게임플레이 시네마 억제와 별도여서 화면이 켜졌는데 노이즈만 차단되는 상황을 피한다. 기존 게임플레이 효과 채널의 수명은 바꾸지 않는다.

### 강한 HUD 피격 계열 스타일
사용자 요청에 따라 TV 점 잡음은 넣지 않고, 기존 HUD 피격 계열의 수평 찢김/RGB 분리/짧은 드롭아웃을 월드 전체에서 강화했다. MI 기본 오버라이드: ShiftPixels=450, CenterInfluence=1, TearCount=8, TearWidth=8, TearShiftPixels=220, ChromaticPixels=9, DropoutStrength=.8, JitterRate=30. Death BP 시작 강도=1.8, 기간=.9초. 머티리얼 알고리즘과 UI 레이어는 유지한다.

## Activation Delay
통합 후 `FTerCameraStopEffectMessage`의 `};` 누락으로 ScreenNoise 구조체가 중첩 선언되던 UHT 오류를 복구했다. 각 메시지와 설정은 전역 범위의 독립 USTRUCT를 유지한다.

BP 위젯이 ActivationDelay를 소유하고 컨트롤러는 표시 요청 시 CoreTicker 하나만 예약한다. 반복 Refresh는 타이머를 재시작하지 않는다. 만료 시 RefreshDeathPresentation을 다시 호출해 현재 사망 태그/아바타/입력 전환 상태를 재검증한다. 사망 해제, Pawn/ASC 교체, 위젯 해제, 리스폰/컨트롤러 종료 시 RemoveDeathScreen이 예약과 완료 플래그를 초기화한다. 활성화 전에는 배경·텍스트·WorldNoise 메시지를 시작하지 않는다. 기존 Death UI 시계와 같은 실제 시간 기준이다.

## FrontEnd 호스트 입력 정책
CommonUI 최상위 상시 활성 FrontEnd 호스트가 Default(설정 없음)이면 하위 화면 종료 후 Game 입력을 명시하지 못한다. HUDTest 재현에서 리스폰 상태 Idle, move/look ignore=false, Death 비활성화에도 ActionRouter ActiveInputConfig가 없음을 관찰했다. 호스트 InputConfig=Game을 기본값으로 사용하며 컨트롤러에 강제 SetInputModeGameOnly를 추가하지 않는다.
