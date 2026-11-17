## 2026-11-14 · 메뉴와 HUD 공통 연출 갱신

기준은 develop / 3af4e63d8 및 기존 미커밋 변경이다. 갱신 2026-11-14 KST.

FTerWidgetOpacityTrack은 점멸 시작 시 WBP 바인딩에서 RenderOpacity 섹션을 찾고 재생 중 약한 참조로 평가한다. 종료·재선택 시 캐시를 비운다. 공용 스킨은 MID별 적용값을 비교하고 재생성 시 초기화한다. HUD 사망·포션, TargetInfo 퇴장, 인벤토리 링크·선택 바는 같은 값의 불투명도 쓰기를 건너뛰는 ApplyOpacity를 공유한다. 게임과 UI 시간 및 기존 애니메이션 길이는 각 화면이 관리한다. 스킨의 크기·포커스 조회 Tick은 유지했다. 성능 수치 측정은 없다.

# 공통 UI 연출 — 설계

## 요구사항

코너스캔의 선 생성/소멸과 점 애니메이션, 복호화, 텍스트/일반 위젯의 블링크를 공통 계산으로
관리한다. 기존 Target/Armor/Inventory 설정값·타임라인·BP 레이아웃·완료/취소 의미를 보존한다.

## 구조

- `UI/Foundation/TerUIEffectLibrary.h/.cpp`: UObject/World 상태를 소유하지 않는 BlueprintFunctionLibrary.
  커브/점멸/복호화/선 좌표 계산을 한 곳에 둔다.
- `TerUIEffectTypes.h`: 문자·비주얼 표시 캐시, 공통 점 설정/프레임, BP 복호화 캐시.
- `FTerTargetTextLine`, `FTerTargetScanVisual`은 공통 헤더로 옮기되 반사 이름은 유지한다.
  이름 변경이나 CoreRedirect를 추가하지 않아 기존 참조 계약을 보존한다.
- TargetInfo의 기존 private static 함수는 공통 함수로 전달하는 호환 래퍼다.
  기존 테스트/내부 호출을 유지하며 알고리즘은 중복 보관하지 않는다.
- InventoryModuleInfo는 공통 헤더/함수를 직접 사용한다. TargetInfo 헤더와 friend 접근이 필요 없다.
- TargetCornerScan은 프레임·영역·패딩·타이밍 설정 수신 및 Slate 그리기를 계속 담당한다.
  선/점 좌표와 점 확장/점멸/소멸 계산만 공통 함수에 위임한다.
- InventoryModuleLink는 투영/모서리별 시작 지연과 색상·두께를 유지하고, 그리기는 공통
  MakeBoxLeaderLine(BuildBoxLeaderLine 경로)·MakeCornerStroke에 위임한다. 두께 0 이하는 공통 함수가 생략한다.
  TargetCornerScan도 MakeCornerStroke를 사용하며 1px 미만 알파 보정은 호출 측 색·두께로 전달한다.
  InventoryPlayerWidget의 최초 선택/전환 블링크도 공통 Toggle 파형을 사용한다.

## 동작 보존

- 타겟의 기본 두 번 cos 점멸, 인벤토리의 0/1 점멸은 별도 공통 함수로 보존한다.
- EvaluateProgress는 정규화 시작/끝을 고정한다. EvaluateTimedProgress는 기존 인벤토리의
  시작 시각 커브값 및 완료 시각의 1 고정을 보존한다. 두 계약을 억지로 합치지 않는다.
- 내부 점은 확장 후 점멸, 이후 페이드한다. 최초 DotOpacity와 반경 비율은 기존 타겟 설정이 적용한다.
- 상위 타겟·아머별 스캔 시작/소멸/축소/완료 판정, 인벤토리 진입/하단 전환/복귀는 이전 상태 머신에 둔다.
- 문자별 점멸의 Slate 레이아웃은 타겟 텍스트 렌더러에 남는다. 공통 파형과 복호화 계산을 사용한다.
  이번 작업은 임의 위젯을 자동으로 찾아 바인딩하거나 공통 부모 클래스로 재부모화하지 않는다.

## 비용·수명

새 Tick/타이머/매니저/동기 로딩/에셋 참조를 추가하지 않는다. 캐시의 소유자는 호출 위젯이며
원문/시드/문자 목록 변경 때만 재준비한다. 셔플 시각에만 문자열을 만들고 완료 후 호출을 중단한다.
그리기 출력 TArray는 호출자가 재사용하며, 코너 Paint의 임시 배열 생성을 줄인다.
초 단위 계산에 World를 조회하지 않아 일시정지와 time dilation의 기존 정책을 그대로 사용할 수 있다.
정적 호출 감소와 CPU/GPU 실측 향상은 구분한다. 이번 작업으로 성능 시간을 측정했다고 주장하지 않는다.
