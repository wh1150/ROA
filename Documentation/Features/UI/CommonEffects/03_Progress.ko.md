## 2026-11-14 · 메뉴와 HUD 공통 연출 갱신

기준은 develop / 3af4e63d8 및 기존 미커밋 변경이다. 갱신 2026-11-14 KST.

TerGameEditor Win64 Development 빌드 통과. 공용 스킨 파라미터 갱신, 선택 바 트랙 캐시와 HUD/TargetInfo 공통 불투명도 함수 적용 완료. 기존 WBP 키프레임과 MI를 사용한다.

- 기존 공통 연출, HUD 사망 점멸, TargetInfo 락온 진입 자동 테스트 통과.
- L_HUDTest PIE에서 인벤토리 선택 바 등장 불투명도 0→1, 1→175 위치 보간, 해제 점멸 후 숨김 확인. 엘리→스겟, 버스트에서 뒤로가기 요청으로 전신샷 복귀 확인.
- 옵션 탭 클릭으로 화면 페이지를 열고 선택 MID 값 1 및 강조값 0.6 전달 확인. 강조값은 에디터 도구로 직접 설정해 확인했다.
- 인벤토리 BackInputRouting 자동 테스트는 뷰포트 포커스 확인에서 실패했다. PIE에서 요청 함수 경로는 동작했으며 물리 Esc·패드 입력 검증은 남아 있다. 전체 렌더링 비교와 CPU/GPU 시간 측정은 수행하지 않았다.

# 공통 UI 연출 — 진행도

## 단계

1. 조사: Target/Armor/Inventory 연출과 기존 공통 HUD 시계·회귀 테스트 확인 완료.
2. 구현: 공통 연출 함수/캐시/점 설정과 기존 호출부 연결 완료.
3. 검증: UHT/Editor 빌드 및 공통·기존 회귀 테스트 3종 통과.
4. 최종: 변경 diff와 의존 제거 확인 완료. 아래 검증 범위/제한을 기록했다.

## 구현 범위

- 공통 복호화/문자 분리/복원 시점, cos/Toggle/생성 블링크, 커브 평가.
- 공통 코너 생성/시계방향 소멸/리드라인 좌표와 마름모 점/확장·점멸·페이드.
- InventoryModuleInfo의 TargetInfo 의존 제거, 반사 캐시 이름 유지.
- 기존 TargetInfo 호환 래퍼, TargetCornerScan과 InventoryModuleLink 실제 사용 연결.
- BP 공개 노드와 캐시 사용 안내 작성.
- 에셋/레이아웃 재구성 없음. 사용자 미커밋 변경을 유지한다.

## 검증 결과

- `Saved/Logs/CommonUIEffects-final-build.log`: TerGameEditor Win64 Development 성공(64.90초).
  첫 빌드는 실행 중 에디터가 TerEditor.dll을 잠가 링크 단계에서 실패했다.
  저장 성공을 확인하고 에디터를 종료한 뒤 재빌드해 해결했다.
- `Saved/Automation/CommonUIEffects/index.json`: succeeded=3, failed=0, notRun=0.
  - Ter.UI.Effects.Shared: 유니코드/공백/빈 입력, 30% 복원, 시드, 점멸 시작/끝,
    커브 시작값 계약, 선 생성과 0길이, 네 코너 소멸 길이/완료, 점 확장·소멸 검증.
  - Ter.UI.TargetInfo.Presentation: 기존 코너스캔 영역/패딩/커브/타겟·아머 표시 회귀 검증.
  - Ter.UI.TargetInfo.TextReveal: 기존 문자별 복호화/점멸/완료·재생 회귀 검증.
- NullRHI 별도 에디터 프로세스에서 실행했다. 새 PIE 육안 확인이나 실제 GPU 성능 측정은 하지 않았다.
- InventoryModuleInfo의 TargetInfo include/정적 호출/friend 의존이 제거됨을 검색으로 확인했다.
- 공통화 중 사용자가 변경한 카메라/머티리얼/레이아웃 에셋은 수정하지 않았다.

## 별도 기존 문제

테스트 프로세스 CDO 초기화 로그에 기본 머티리얼 경로 2곳의 로드 실패가 있다.
InventoryPlayerWidget의 M_InventoryBodyLeaders는 기존 경로 대신 UI/Style/Materials에 파일이 있다.
TargetInfoWidget의 M_TargetInfoLeader는 해당 이름의 파일을 찾지 못했다.
BP에서 별도 머티리얼을 지정할 수 있는 기존 코드이며 이번 공통화에서 경로를 임의 변경하지 않았다.
위 3개 테스트의 결과는 모두 Success지만, 이를 머티리얼 렌더 검증 통과로 해석하지 않는다.

## 2026-10-22 인벤토리 리드라인/코너 그리기 공통화

- 완료: `BuildBoxLeaderLine`(시작점 쪽 박스 측면 중앙 + 수평 꺾임 경로), `MakeBoxLeaderLine`,
  `MakeCornerStroke` 추가. InventoryModuleLink의 경로 계산·MakeLines와 EvaluateGrowth 래퍼를 제거하고 위임.
- 동작 보존: 코너 길이 상한(박스 짧은 변/2)은 BuildCornerStroke의 기존 clamp가 동일하게 적용한다.
- 검증: TerGameEditor Win64 Development 빌드 성공. Ter.UI.Effects.Shared Success
  (박스 리드라인 좌/우 측면, 꺾임 길이 clamp 케이스 추가). PIE 육안 확인은 하지 않았다.
- 남은 작업: TargetCornerScan의 코너 그리기는 1px 미만 두께 알파 보정이 있어 아직 직접 MakeLines.

## 2026-10-22 Slate 빈 배치 크래시 대응 (RenderBatch.NumIndices > 0)

- 증상: 오늘 4회. 모두 `SlateRenderToTarget`(WBP_HUDSurface의 HUDRetainer) 렌더 중 발생.
  레벨 로드 직후/보스전/인벤토리 복귀 등 상황 무관.
- (초기 추정, 원인 아님으로 확인) 엔진 소스 확인: `FSlateElementBatcher::AddTextElement`는 문자의 폰트 아틀라스 페이지가
  바뀌면 공백 판정 전에 배치를 만든다. 공백이 다른 페이지에 있으면 인덱스 0 배치가 생겨 check 실패.
  HUD에서 공백 포함 문자열을 MakeText로 매 프레임 그리는 곳: ScanMarker/SugetLocation의 `"%d m"`.
- 조치: `UTerUIEffectLibrary::MakeSpacedText`(단어 단위 MakeText, 공백은 측정 오프셋) 추가, 두 위젯 적용.
- 검증: 빌드 성공. L_HUDTest PIE 1회 크래시 없음. 단, 이번 PIE에서 HUD/라벨 표시가 확인되지 않아
  해당 경로 실행은 미검증. 원인 재현(공백 단독 MakeText)도 에디터 크래시라 수행하지 않았다.
- 남은 위험: SugetCommandWheel 라벨도 MakeText 경로. 라벨에 공백이 있으면 같은 위험.

### 원인 확정 (락온 재현)

- 재현: L_HUDTest PIE에서 `TerLockOnComponent.StartLockOn` 호출 시 매번 크래시.
- 분리 실험: CornerScan 위젯 제거 시 크래시 없음(타겟 정보는 표시됨). BackgroundMaterial만 제거 시 크래시 유지.
- 원인: `FLineBuilder`는 길이 0 구간에 캡/정점을 만들지 않는다(`SegmentLength > SMALL_NUMBER`).
  `GenerateIndexedVertexBatches`는 요소가 비어도 배치를 먼저 만든다. 코너 Growth=0 시점의
  BuildCornerStroke 결과(모든 점 동일)가 인덱스 0 배치가 되어 check 실패. 인벤토리 리드라인 진행 0도 같은 위험.
- 조치: `UTerUIEffectLibrary::MakeStroke`(두께 0 이하·길이 없는 선 생략) 추가.
  MakeBoxLeaderLine/MakeCornerStroke가 사용. TargetCornerScan은 MakeCornerStroke로 전환(1px 미만 알파 보정 유지),
  TargetInfo 부착 테두리도 MakeStroke 사용.
- 검증: 빌드 성공. 같은 재현에서 락온 2회·해제 1회 크래시 없음. HUD 표시 스크린샷 확인.
  코너스캔 선 자체의 시각 확인은 하지 못했다.
- MakeSpacedText는 실제 원인은 아니었으나 MakeText 공백 배치 경로의 잠재 위험 대응으로 유지한다.
