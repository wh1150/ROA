# Game Feature 개발 기준

첫 피쳐는 `TerSugetCustomization`이다. 기존 `UTerExperienceManagerComponent`의
`GameFeaturesToEnable` 로딩과 활성화 참조 카운트를 사용한다. 별도 피쳐 관리자나
게임 시작 시 모든 피쳐를 켜는 코드는 추가하지 않는다.

## 기능 경계

- 기본 게임은 피쳐 없이도 필요한 액터, 저장 데이터, 결과 표현을 소유한다.
- 피쳐는 선택적으로 제공할 행동, UI, 입력, 편집용 에셋을 소유한다.
- 의존 방향은 `Game Feature → TerGame`이다. `TerGame.Build.cs`에 피쳐 모듈을 추가하지 않는다.
- 기본 게임에서 피쳐의 구체 클래스와 에셋을 직접 참조하지 않는다. 필요한 호출은 작은 인터페이스로 연결한다.
- 구매·퀘스트 등의 사용 권한 판단은 별도 게임 정책이다. 플러그인 활성화가 소유권 검증을 대신하지 않는다.

## 새 피쳐 추가

1. `Plugins/GameFeatures/<FeatureName>/`에 피쳐 플러그인을 만든다.
2. `ExplicitlyLoaded=true`, `BuiltInInitialFeatureState=Registered`로 두고 프로젝트에서 플러그인을 사용 가능하게 등록한다.
3. 루트에 피쳐와 같은 이름의 `GameFeatureData`를 만든다.
4. `Add Components` 등의 엔진 액션에 활성화 시 제공할 컴포넌트를 등록한다.
5. 기능을 제공할 Experience 또는 Action Set의 `GameFeaturesToEnable`에 피쳐 이름을 추가한다.
6. 컴포넌트 제거 시 UI, 입력 바인딩, 델리게이트, 카메라, 타이머와 임시 상태를 정리한다.

컴포넌트를 받는 액터는 Modular Gameplay receiver여야 한다.
`ATerPlayerController`는 `AModularPlayerController`를 상속하므로 이미 등록되어 있다.
피쳐는 처음부터 존재하는 액터와 활성화 이후 생성되는 액터 모두 처리해야 한다.
로컬 플레이어 기능은 `BeginPlay`와 `ReceivedPlayer`에서 중복 없이 입력을 연결한다.

## 스게봇 커스터마이징

- 피쳐: `TerSugetCustomization`, 클라이언트 전용 모듈.
- 데이터: `/TerSugetCustomization/TerSugetCustomization`.
- 액션: `Add Components` → `ATerPlayerController`에 `UTerSugetCustomizationComponent` 추가, 클라이언트만 적용.
- 사용 Experience: `B_MainExperience`. `B_MainMenuExperience`에는 등록하지 않는다.
- 진입: 피쳐가 활성화되면 G 키 입력 컴포넌트를 추가한다. 기존 Blueprint의 `OpenSugetCustomization`과 `SugetCustomize` 콘솔 진입은 유지한다.
- 기본 게임 계약: `ITerSugetCustomizationProvider`의 열기/닫기 요청. 피쳐가 없으면 열기가 실패한다.
- 비활성화: 저장하지 않은 편집을 취소하고 원래 페인트, 카메라, Tick, 애니메이션, 입력을 복원한다. 정리는 중복 호출해도 안전해야 한다.
- 저장된 페인트와 실제 스게봇의 페인트 머티리얼은 기본 게임에 남으므로 피쳐 비활성화 후에도 외형을 유지한다.
- 미리보기 전용 메시 2개와 편집 위젯·테스트는 피쳐에 있다.
- `TerPaintShaders`는 글로벌 셰이더를 시작 시 등록하는 공통 기반이다. `PostConfigInit`을 유지하고 피쳐 모듈이 사용한다. 늦게 활성화되는 모듈로 셰이더 등록을 옮기지 않는다.

이전 `/Game/.../Customization/` 미리보기 메시 2개는 실행 중인 에디터의 파일 잠금 때문에
디스크에 남아 있다. 기본 게임의 참조는 제거했고 새 피쳐 경로를 사용한다.
에디터 종료 후 `Plugins/GameFeatures/TerSugetCustomization/cleanup_legacy_previews.ps1`을
프로젝트에서 실행하면 원본이 마이그레이션 백업과 같은 경우에만 보관 폴더로 옮긴다.
저장 데이터에 필요한 페인트 머티리얼과 텍스처는 이동 대상이 아니다.

## 검증

새 네이티브 피쳐는 에디터 재시작과 사용자 측 빌드 이후 검증해야 한다. 이 변경에서는
프로젝트 빌드와 UBT를 실행하지 않았다. 실행 중인 에디터에 새 클래스를 Hot Reload하지 않는다.

- 활성화 전 G/콘솔 요청으로 편집기가 열리지 않는지 확인.
- `B_MainExperience`에서 피쳐 컴포넌트가 컨트롤러당 한 개만 추가되는지 확인.
- G로 편집 후 저장/취소/ESC가 정상 동작하는지 확인.
- 편집 중 피쳐 비활성화, Pawn 변경, 스게봇 제거 시 카메라와 입력/Tick이 복원되는지 확인.
- 재활성화 시 입력이 중복되지 않는지 확인.
- 메뉴 Experience로 전환하면 피쳐가 해제되는지 확인.
- `Ter.SugetPaint.GPUProjection`과 `Ter.SugetPaint.ActualMesh` 회귀 테스트를 실행.
- `Ter.GameFeatures.SugetCustomization.Definition`으로 컴포넌트 주입 대상과 클라이언트 설정을 확인.
- 패키지에서 피쳐 데이터와 미리보기 메시가 포함되는지 확인.
