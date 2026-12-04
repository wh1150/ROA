# 잡기 탈출 게이지 HUD Extension

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 21:25 KST.

TerStalkerGrabAbility가 기존 입력과 게임플레이 타이머를 소유한다. Ter.Player.UI.QTE.GrabMashGauge 메시지는 컨트롤러, 세션 ID, 표시, 진행도, 남은 시간 및 펄스를 전달한다. HUD Extension 위젯은 생성·해제에 맞춰 구독하고 소유 컨트롤러만 처리한다. 이전 세션의 종료 메시지는 새 표시를 닫지 않는다. 진행 중 HUD가 다시 생성되면 다음 게이지 갱신으로 표시를 복원한다. 기존 위젯 레이아웃과 바 업데이트 방식은 유지했다.


## 보조 상호작용과 게이지 ViewModel

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 22:46 KST.

ETerUIKeyHint에 AuxiliaryInteract를 끝에 추가하고 기본 키보드 매핑은 기존 E 아이콘을 사용한다. 실제 잡기 입력은 기존 E이다. 기존 게이지 라우터 메시지에 GunSpinUp 타이머의 남은 시간 / 전체 시간 비율을 추가했다. GrabGaugePercent와 GunFireRemainingPercent는 0~1 FieldNotify 값이며 값이 바뀔 때 알림을 보낸다.


## Manual 소스 이름 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 22:58 KST.

런타임 Manual 소스 이름은 BP Viewmodels 항목의 TerGrabMashViewModel이다. C++이 소유한 GrabMashViewModel 프로퍼티 이름은 별개다. 기존 바인딩을 유지한 채 SetViewModel에 전달하는 이름을 일치시켰다.


## 본에 맞출 수 있는 분절 게이지 머티리얼

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:09 KST.

M_UI_AnchoredSegmentedGauge는 UI Translucent 머티리얼이다. 기울어진 좌표에서 단일 칸 인덱스를 계산하며 칸 수에 비례하는 루프나 픽셀 텍스처 샘플링이 없다. 마지막 레일 끝과 칸에 같은 SlantDegrees를 사용한다. SegmentPadding은 반복되는 칸 사이 간격이며 FirstSegmentPadding과 RailPadding은 독립 조절한다. Percent의 마지막 부분 칸은 연속 진행하며 Empty/FullOutlineThickness를 보간한다. 본 위치 계산은 WBP 배치에서 처리한다.


## 시작점 모서리 선택

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:10 KST.

AnchorCorner를 0~3 정수로 반올림한 뒤 좌우·상하 UV를 반전한다. 선과 세그먼트, 끝 각도와 진행 방향이 같은 변환을 적용받는다. 기존 MI는 기본값 0을 상속한다.


## 선 길이 및 칸 내부 그리드

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:27 KST.

두 선 길이는 900×160 기준 픽셀 단위다. 사선은 시작 원에서 꺾이는 점까지며 수평선은 꺾이는 점에서 끝까지다. 이미지 영역에 맞는 길이로 제한한다. 칸 내부에서만 선택적 그리드 샘플링을 수행하며 마스크는 텍스처 명도와 알파를 사용한다. 기본 GridOpacity=0.


## 채움 위 그리드 표시

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:30 KST.

그리드는 칸 내부 마스크로 잘라 빈 칸과 진행색 위에 알파 합성한다. 기본 소스는 절차적 격자이며 텍스처 모드는 별도 선택이다.


## 두 게이지 진행도와 본 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:39 KST.

기존 GrabMashViewModel을 WBP에서 생성하고 코드가 각 Image의 MID Percent를 갱신한다. 빨강은 1 - GunFireRemainingPercent, 노랑은 GrabGaugePercent다. 세션 메시지의 실제 보스 및 잡힌 플레이어 메시에서 소켓을 투영한다. 원의 기준 UV는 각 MID AnchorCorner에 맞춰 계산한다. 두 이미지와 키힌트는 부모 위젯에서 공용 블링크 효과를 공유한다.


## 게이지 선 절대 길이

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:51 KST.

사선의 지정 길이는 원 반지름 밖부터 꺾임까지이며 수평선 길이는 꺾임부터 끝까지다. 길이를 캔버스 한계로 줄이지 않는다. 음수는 자동 길이이고 원 중심 UV는 캔버스 크기와 무관하다.


## 사선과 수평 게이지 분리

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:03 KST.

자동 HorizontalLength는 사선의 기본 꺾임 위치를 기준으로 계산한다. 실제 꺾임을 바꾸면 수평선 및 칸 배치는 평행 이동하며 그리드 위상도 이 위치를 따른다.

## 캔버스 옵션 복구

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:16 KST.

직전 캔버스 옵션 제거를 되돌렸다. 사선과 수평선의 길이 계산 분리를 유지한다.


## Size Box 좌상단 본 앵커

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:40 KST.

이전 원 중심 UV 기반 이동을 제거하고 Size Box의 레이아웃 원점을 기준으로 RenderTranslation을 계산한다. Image는 기존 MID 진행도를 유지한다. 세션 종료 시 Size Box 원래 배치와 표시를 복원한다.


## 보스 게이지 터렛 본 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:45 KST.

BP_BossEtasphera37의 CharacterMesh0는 SKM_Etasphera37_Claw를 사용한다. 지정돼 있던 GrabGaugeSocket은 기본 및 실제 PIE 메시에서 존재하지 않았으며 turrete 본의 인덱스는 2다. 공유 메시에는 소켓을 추가하지 않았다.


## 미니건 연사 진행 비율

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 02:10 KST.

StartGunFire가 실제 사격을 시작했을 때 QTEDeadline의 남은 시간을 분모로 캡처한다. 기존 HUD 갱신에서 타이머의 남은 시간으로 FieldNotify 진행도를 계산한다. 총기 발사 준비와 기존 MID 연결은 유지한다.


## 보스 게이지 2차 연사 채움

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 02:12 KST.

M_UI_AnchoredSegmentedGauge의 SecondaryPercent를 기본 채움 위, 그리드 아래에 합성한다. 보스 MID는 GrabMashViewModel.GunFiringProgressPercent를 넘기고 종료 시 0으로 초기화한다. 기본 머티리얼 값은 0이다.


## 잡기 HUD 등장과 퇴장 연출

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:28 KST.

TerGrabMashWidget이 각 게이지의 등장 경과 시간과 전체 퇴장을 관리한다. 부모 오파시티가 퇴장을 담당한다. MID의 AnchorReveal/LineReveal/CellsReveal은 값이 변할 때만 갱신한다. 셰이더는 꺾인 선의 누적 거리와 칸 인덱스를 사용하며 텍스트는 Image가 속한 Overlay의 TextBlock을 공용 복호화 캐시로 처리한다.


## Curve Float 에셋과 월드 시간

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:35 KST.

세 곡선은 TSoftObjectPtr로 설정한다. NativeConstruct에서 묶어 비동기 로딩하고 세션 시작 시 로딩된 곡선을 고정한다. NativeDestruct에서 로드 핸들을 취소·해제한다. Curve 미할당 또는 아직 로딩 중인 경우 세션은 기본 곡선을 사용한다. UMG NativeTick에서는 TerHUDAnimationLibrary의 월드 델타를 사용한다.


## 잡기 게이지 코드 정리

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:41 KST.

TerGrabMashWidget.h/.cpp의 선언 순서, 구역 주석, include를 정리했다. 공개 이름, 함수 구현, 블루프린트 속성 및 기본값을 유지했다.

## 탈출 입력 피드백

기준 develop / 86f9bf48a · 2026-11-28 00:40 KST · 미커밋 변경 포함

유효한 GrabMash 세션의 bPulse 메시지를 받으면 Pulse가 선택 바인딩 WA_Clicked를 0초부터 재생한다. 바인딩이 비어 있으면 기존 스케일 펄스를 사용하며 ResetGauge에서 활성 애니메이션을 정리한다.
