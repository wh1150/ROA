# 잡기 탈출 게이지 HUD Extension

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 21:25 KST.

DA_HUDExtensions가 Ter.UI.Extension.HUD.MiddleCenter에 기존 WBP_GrabMashGauge를 배치한다. 위젯 네이티브 부모는 UTerGrabMashWidget이다. 표시, 진행도, 입력 펄스는 잡기 어빌리티가 보내는 로컬 플레이어 메시지로 갱신하므로 별도 ViewModel이나 View Binding 설정은 필요 없다. GA_Stalker_Grab의 기존 위젯 직접 참조는 제거했다.

빌드 후 BP_BossEtasphera370의 잡기를 발동해 게이지가 한 번 나타나는지 확인한다. E 연타로 게이지 상승과 펄스를 확인하고, 탈출 성공과 시간 초과 각각에서 숨는지 확인한다. 다시 잡혔을 때 0부터 시작하는지도 확인한다.


## 보조 상호작용과 게이지 ViewModel

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 22:46 KST.

WBP_GrabMashGauge는 기존 자식 WBP_KeyHint에 보조상호작용 (E)을 적용한다. 위젯이 TerGrabMashViewModel 인스턴스를 생성한다. WBP의 Viewmodels 및 슬라이더 바인딩은 아래 확인 내용에 따른다.


## Manual 소스 이름 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-25 22:58 KST.

WBP_GrabMashGauge에는 TerGrabMashViewModel 이름의 Manual 소스와 RadialSlider.Value, RadialSlider_94.Value에 연결된 두 One Way 바인딩이 이미 있다. 기존 WBP 설정으로 빌드 후 확인한다.


## 본에 맞출 수 있는 분절 게이지 머티리얼

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:09 KST.

UI Image의 Brush에 /Game/Ter/UI/Style/Materials/MI_UI_AnchoredSegmentedGauge를 할당한다. 디자인 기준은 900×160이며 시작 원의 중심 UV는 (0.0578, 0.725)다. 본에 붙일 경우 WBP의 배치가 본/소켓의 화면 좌표에 이 중심을 맞춘다. MI는 55% 미리보기 상태로 저장했다. 기존 GrabMashViewModel 값을 쓸 때 Image.GetDynamicMaterial의 Percent에 0~1을 넘기며 탈출 바와 타이머 바에는 서로 다른 MID를 쓴다.


## 시작점 모서리 선택

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:10 KST.

MI_UI_AnchoredSegmentedGauge의 Layout > AnchorCorner로 시작 원이 놓이는 모서리를 선택한다. 0 좌하단 UV (0.0578, 0.725), 1 좌상단 (0.0578, 0.275), 2 우하단 (0.9422, 0.725), 3 우상단 (0.9422, 0.275). 본 위치에 붙이는 WBP는 같은 모서리의 원 중심을 기준으로 배치한다.


## 선 길이 및 칸 내부 그리드

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:27 KST.

MI_UI_GrabBoss 및 MI_UI_GrabPlayer에서 Layout의 DiagonalLength와 HorizontalLength를 조절한다. -1은 기존 자동값이다. Cell Grid의 GridTexture에 텍스처를 할당하고 GridOpacity를 올린다. GridTiling, GridColor, GridInvert로 반복, 색, 어두운 선 사용 여부를 조절한다.


## 채움 위 그리드 표시

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:30 KST.

두 Grab MI에 기본 그리드를 켰다. Cell Grid에서 GridOpacity와 GridTiling을 조절한다. 직접 만든 텍스처는 GridUseTexture=1과 GridTexture를 설정한다.


## 두 게이지 진행도와 본 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:39 KST.

WBP_GrabMashGauge의 GrabBossGauge는 빨간 MI_UI_GrabBoss, GrabPlayerGauge는 노란 MI_UI_GrabPlayer를 사용한다. Class Defaults의 Grab Mash > Anchors에서 BossGaugeBoneOrSocket과 PlayerGaugeBoneOrSocket에 각 메시의 본 또는 소켓 이름을 입력한다. 빈 이름은 디자이너 위치를 사용한다. Appearance에서 등장 블링크 시간과 횟수를 조절한다. PIE에서 화면 위치 변화, 연타와 발사 준비 진행도, 종료 및 재진입을 확인한다.


## 게이지 선 절대 길이

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 00:51 KST.

양수 길이값은 캔버스 단위 그대로 적용된다. 플레이어 MI는 사선 120과 수평선 820을 유지하고 캔버스는 980×192로 저장했다.


## 사선과 수평 게이지 분리

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:03 KST.

DiagonalLength만 바꾸면 원은 고정되고 전체 수평 게이지가 사선 끝으로 이동한다. 수평선, 칸 폭과 간격은 유지된다. 이미지 경계를 넘는 부분은 잘릴 수 있다.

## 캔버스 옵션 복구

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:16 KST.

Layout의 CanvasWidth와 CanvasHeight를 다시 사용할 수 있다. 보스는 기본 900×160, 플레이어는 980×192다.


## Size Box 좌상단 본 앵커

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:40 KST.

WBP_GrabMashGauge의 기존 본/소켓 설정은 각각 GrabBossGaugeAnchor와 GrabPlayerGaugeAnchor Size Box의 좌상단 (0, 0)을 투영 위치에 맞춘다. 게이지의 시각 오프셋은 Size Box 안에서 자식 Image의 패딩이나 트랜스폼으로 조절한다.


## 보스 게이지 터렛 본 연결

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 01:45 KST.

보스 앵커는 WBP_GrabMashGauge의 BossGaugeBoneOrSocket=turrete로 저장했다. 새 PIE에서 보스 게이지의 Size Box 좌상단이 터렛 본을 따르는지 확인한다.


## 미니건 연사 진행 비율

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 02:10 KST.

Grab ViewModel의 GunFiringProgressPercent는 연사 시작부터 잡기 시간 초과까지 0~1을 제공한다. 조기 탈출 또는 취소 시 HUD와 함께 0으로 리셋된다. 별도 WBP 표시가 필요한 경우 이 소스를 바인딩한다.


## 보스 게이지 2차 연사 채움

기준 develop / c06c27950 (미커밋 작업 포함). 갱신 2026-11-26 02:12 KST.

보스 게이지의 연사 진행도는 Secondary Progress > SecondaryFillColor로 색을 조절한다. 첫 단계는 발사 준비, 두 번째 단계는 연사 시작부터 제한 시간까지다.


## 잡기 HUD 등장과 퇴장 연출

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:28 KST.

WBP_GrabMashGauge Class Defaults의 Grab Mash > Appearance에서 보스/플레이어/키힌트 등장 지연과 블링크, 앵커 페이드·선·칸·복호화·퇴장 시간을 조절한다. Curves 그룹의 AnchorFadeInCurve와 LineDrawCurve는 정규화 시간 0~1에 맞춰 출력 0→1, FadeOutCurve는 1→0으로 설정한다. 비워 두면 기본 곡선이 적용된다. PIE에서 진입, 조기 탈출, 시간 초과, 재진입을 확인한다.


## Curve Float 에셋과 월드 시간

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:35 KST.

WBP_GrabMashGauge Class Defaults의 Appearance > Curves에서 Curve Float 에셋을 할당한다. 에셋의 X는 정규화 시간 0~1이다. 기존 인라인 키가 있었다면 에셋에서 다시 설정한다. Use World Time for Animation의 기본값은 켜짐이며 일시정지 및 월드 시간 배율에 맞춰 진행한다.


## 잡기 게이지 코드 정리

기준 develop / bd4c35fd4 (미커밋 작업 포함). 갱신 2026-11-26 08:41 KST.

잡기 게이지 코드를 수명 주기, 세션, 연출, 진행도, 복호화, 본 투영 순으로 정리했다. 기존 WBP 설정과 진입 절차를 사용한다.

## 탈출 입력 피드백

기준 develop / 86f9bf48a · 2026-11-28 00:40 KST · 미커밋 변경 포함

WBP_GrabMashGauge의 Animations에 WA_Clicked를 저장한다. 빌드 후 잡기에서 E를 연타하면 게이지에 반영된 입력마다 애니메이션이 처음부터 재생되는지 확인한다.
