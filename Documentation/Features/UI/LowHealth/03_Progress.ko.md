# Low HP 화면 진행도

## 회복 색상 전환

- 구현: HP 기준 이상 회복 → 앰비언트 RGB 청색 보간 → 기존 시간으로 페이드 아웃.
- BP 노출: AmbientRecoveryColor / AmbientRecoveryColorDuration / AmbientRecoveryColorCurve.
- 보존: 원본 MI 알파, 기존 위젯 배치, 다른 UI의 역순 소멸 블링크, 월드 시간·일시정지.
- 재피격·Reset 시 원래 경고 색상 복원. 완료 후 불필요한 MID setter 반복 없음.
- 검증 완료: TerGameEditor 빌드 및 Ter.UI.LowHealth.Thresholds 성공. 회복 중간색·알파·종료 순서·재피격 복원 검증.
- 에디터 검증: WBP_LowHealthWarning BS_UP_TO_DATE, 새 색상/기간/커브와 기존 페이드 시간 확인. 실제 회복 연출의 화면 영상 확인은 미실행.

## 점 배경·화면 타원·체력 읽기 추가

- 후속 수정: 화면 링에 상하 대칭 오파시티 그라데이션 추가. MI의 VerticalFadeStart/Power로 제어.
  머테리얼 재컴파일·저장 성공, 기존 사용자 MI 파라미터 보존 확인. C++ 변경 없음.

- 구현: 상하단 밴드 뒤 점 그리드, 좌우·중앙 방향 불투명도 감소. 하단은 BP Y 반전.
- 구현: ScreenRingsImage의 두 큰 타원 선, 반경·간격·두께·불투명도·페더 MI 제어.
- 구현: 좌상단 래디얼 HP, 오른쪽 현재/최대 HP와 `Your health is low` 문구. 배치는 BP 책임.
- 구현: 기존 PlayerHealthViewModel CreateInstance 및 두 MVVM 바인딩. 새 메시지 종류는 추가하지 않음.
- 검증: TerGameEditor 빌드 성공, Ter.UI.LowHealth.Thresholds 성공, BP 컴파일 정상.
- 검증: HUDTest 실제 GAS HP 20/100 → 12.78/100 변경 시 텍스트와 MID Percent 0.2 → 0.1278 일치.
- 검증: 원래 HP 100으로 복원 후 Hidden/Opacity 0 확인. 테스트 전투 수치 변경은 남기지 않음.
- 시각 확인: Designer에서 두 타원과 체력 묶음 배치 확인. PIE 캡처 API는 월드만 반환해 UI 포함 영상 검증은 제한됨.
- 비용 확인: 정적 도형에는 시간 전송·MID 생성 반복 없음. HP 링 setter는 MVVM 변경 때만 호출.
  실제 CPU/GPU 시간 개선이나 비용 증가는 측정하지 않음.

## 구현 완료

- 기존 GAS → Health 메시지 라우터 → 저체력 위젯 연결과 초기 스냅샷 요청.
- HP 30% 경고/15% 월드 탈색, 현재 강도에서 피해·회복 보간, 사망·Pawn 교체 정리.
- Experience/TerUI/Background Extension → WBP_LowHealthScreen → 공용 Surface → WBP_LowHealthWarning.
- 비네팅·해칭·눈금·디테일·전체 노이즈 마스터 5종. 기존 아이콘 마스터를 재사용한 MI 포함 7종.
- Danger 양옆 바깥 방향 해칭 이동, 좌우 감쇠, 얇은 하단 연결선.
- 수직 디테일과 분리된 끝 꺾쇠 간격, 에러 아이콘 0.3~1 공용 점멸.
- 공용 복호화·코너스캔 및 BP Warning 아이콘 Geometry를 따르는 리드라인.
- 카메라 회전 시 가로 눈금만 상하 다이얼 이동. 고정 화살표·텍스트·디테일 유지.

## 검증 완료

- 다이얼 변경 후 정규 빌드 및 Ter.UI.LowHealth.Thresholds 성공.
- 실제 GAS 20%/5%와 회복, 경고/탈색 Modifier 생성·제거 확인.
- 전체 Surface EffectTime 연속 증가와 느낌표 알파 변경 확인.
- PIE에서 좌우 DialOffset 반대 부호 갱신, 눈금·디테일 컨테이너 회전 0 유지 확인.
- 일시정지 동안 DialOffset 유지 확인. HP·카메라·일시정지 원복 후 PIE 종료.
- 최종 정리: 셰이더 5종 컴파일, 그래프 73개 노드 출력 연결 확인, BP 3개 UpToDate.
- 최종 정리: MI 7종 부모·스칼라·벡터·텍스처 비교 일치. 사용자 값 유지.

## 코드·에셋 정리

- 초기 참조/MID 캐싱과 노이즈 Retainer 활성화·교체 처리를 분리.
- Retainer MID 교체 시 이전 참조를 갱신 목록에서 제거하고 현재 MID만 유지.
- CurrentStrength/StartStrength/TargetStrength와 AnimatedMaterials로 내부 변수 의도 명시.
- Allman 조건문, 기능별 헤더 주석, 파라미터 설명·정렬과 머티리얼 그래프 배치 정리.
- 사용하지 않는 셰이더 보조 함수 제거. 연결된 그래프 노드는 기능상 필요하여 유지.
- 코너 두께 0일 때도 독립적으로 리드라인을 표시할 수 있게 조건 분리.
- 최종 C++ 정리 후 정규 빌드·Ter.UI.LowHealth.Thresholds 회귀 테스트 성공.
- 정리 후 PIE 정상 체력 Hidden → 5% 경고/노이즈 시간 진행 → 회복 Hidden → 재진입 활성화 확인.
- 후속 구현: 루트 자식 묶음 비순차 시간차 등장, 공용 블링크, 소속 묶음 지연과 텍스트 복호화 동기화.
- 후속 검증 완료: 정규 빌드 및 Ter.UI.LowHealth.Thresholds 성공.
  섞인 시작점·등장 완료 후 갱신 중단·취소 시 원래 불투명도 복원 검증.
  완료 경계는 게임 시간의 float 오차를 허용해 최종 알파를 정확히 한 번 복원한다.
- 후속 수정: AmbientImage는 별도 페이드 인. 나머지는 블링크 완료 후 해칭/느낌표/코너/복호화를 재생.
- 후속 수정: 종속 연출 시작 시각을 진입 때 캐시하고, 완료 전에는 시간을 진행하지 않는다.
- 후속 검증 완료: 정규 빌드·Ter.UI.LowHealth.Thresholds 성공.
  앰비언트 중간 알파·지연 제외·블링크 후 시작 시각 자동 테스트 통과.
- 후속 구현: 기준치 이상 회복 시 앰비언트 페이드 아웃·나머지 입장 역순 공용 블링크 후 Hidden. 반복 회복은 시간 유지,
  저체력 재진입은 소멸 취소, 사망/Pawn 교체는 즉시 정리.
- 후속 검증 완료: 회복 진입·반복 회복·취소·최종 숨김 자동 테스트와 정규 빌드 성공.
- 소멸 방식 정정: 루트 블링크 제거, 묶음별 현재 알파에서 역순 소멸·독립 앰비언트 페이드.
- 정정 검증 완료: 정규 빌드와 역순 지연·앰비언트 중간 알파·전체 종료 대기 자동 테스트 성공.

## 남은 범위와 제한

- 최종 디자인 대비·문구·세부 배치는 디자이너가 BP/MI에서 조절한다.
- 패키징 실행 파일에서의 실기 검증은 수행하지 않았다.
- 실제 CPU/GPU 시간 향상은 측정하지 않았다. 셰이더 통계나 setter 감소를 ms 개선으로 보고하지 않는다.
- 커밋·푸시는 수행하지 않았다.


## 회복 소멸 순서 보정

- 구현: 모든 비앰비언트 요소의 블링크 완료 뒤 앰비언트 페이드 시작. 청색 전환 완료도 보장.
- 새 고정 딜레이 없이 기존 BP 타이밍으로 종료 시각 계산. 완료 전 부모 숨김 방지.
- 검증 완료: 빌드·Ter.UI.LowHealth.Thresholds 성공. 마지막 블링크 종료 시 다른 요소 opacity 0 / 앰비언트 유지 및 이후 페이드 검증.


## 소멸 시간차 독립 설정

- DismissStaggerDuration을 BP에 노출. 등장 지연 0에서도 각 요소는 시간차로 블링크 소멸.
- 마지막 블링크 완료 및 색상 전환 완료 후 앰비언트 페이드 시작.
- 첫/마지막 소멸 시작 간격과 등장 지연 0 회귀 테스트 추가.

- 검증 완료: 빌드 및 Ter.UI.LowHealth.Thresholds 성공. 시간차 분산/등장 지연 독립/마지막 블링크 후 페이드 테스트 통과.


## 소멸 마지막 재점등 수정

- 실제 BP DismissBlinkDuration 0.2 / DismissBlinkInterval 0.06에서 끝의 잘린 ON 주기 확인.
- 공용 GetToggleBlink 정규화 주기로 교체. 마지막 OFF/완료 0/앰비언트 대기 중 숨김 유지.
- 부모 선행 숨김으로 Retainer 우회·자식 복원 시 재노출 방지. 빌드 성공.
- 0.17→0.19→0.21초 및 앰비언트 진행 중 숨김 회귀 테스트 추가.

- 검증 완료: Ter.UI.LowHealth.Thresholds 성공. 잘린 마지막 ON 주기 재현 조건과 이후 숨김 유지 확인.


## 공용 블링크 기간·횟수 직접 연결

- DismissBlinkInterval 제거, DismissBlinkCount=3 및 Duration=0.25초로 변경.
- GetToggleBlink(Age/Duration, Count) 직접 사용. 시간차·앰비언트 후순위 유지.
- 각 3주기의 ON/OFF와 완료 후 숨김 유지 회귀 테스트 갱신.

- 검증 완료: 빌드/자동 테스트 성공, WBP_LowHealthWarning CDO와 WBP_LowHealthScreen의 WarningContent 인스턴스 모두 0.25초/3회 저장 확인. 두 BP 컴파일 정상.


## 실제 종료 프레임 추적 및 재노출 방지

- HUDTest GAS 피해→회복 프레임 추적: 블링크 종료 이후 모든 그룹 0 유지, ResetEffect 순간 모든 그룹 1 복원 확인.
- ResetEffect의 일괄 RestoreAppearance 제거. 부모와 자식 숨김을 다음 진입까지 유지.
- NativeConstruct 재사용 캐시만 숨김 상태에서 기본값 복원, Destruct는 색상 복원 후 MID 해제.
- 종료 자식 opacity0 유지·다음 등장 BaseOpacity 복원 회귀 테스트 추가.

- 검증 완료: 빌드·자동 테스트 성공. 수정 후 실제 GAS 피해→회복 프레임 추적에서 종료 이후 모든 자식 opacity0 유지 확인.
- 17개 프레임 표본 중 종료 후 14개 표본 모두 0, 이전 일괄 1 복원 제거. HP 원복/PIE 종료. 화면 영상 자체의 재점멸 여부는 직접 녹화 검증하지 않음.


## Low HP 코드 정리

- 그룹 상태·변수명을 등장/소멸 공용 의미로 정리, 초기화·복원 중복 통합.
- Tick 강도 보간·머테리얼 시간 갱신 함수를 분리, 주석의 실제 역할 정정.
- 종료 후 자식 숨김 유지와 재진입·재피격 경로, 기존 BP 제어값 보존.
- 기존 자동 테스트의 private 상태 이름만 갱신. 새로운 동작/레이아웃 변경 없음.

- 정리 검증 완료: TerGameEditor 빌드, Ter.UI.LowHealth.Thresholds, diff --check 통과.
- 검증 범위: 기존 기능 회귀 테스트 및 정적 갱신 조건 확인. 새 PIE 영상/성능 시간 측정은 수행하지 않음.
회복색 전환을 화면 아래에서 위로 진행하는 비네팅 마스크로 변경했다. 색 전환 진행도·취소·블링크 및 페이드 순서를 저체력 자동화 테스트에서 확인했다. 실제 화면의 경계 모양은 PIE 시각 확인이 남아 있다.
후속 변경으로 회복색 경계를 바깥에서 중앙으로 수축하는 원형으로 바꿨다. 머티리얼 저장을 확인했다.
현재 BP에서 빠진 엘리 경고의 리드라인과 코너스캔 전용 NativePaint, BP 노출 속성 및 캐시를 제거했다. 좌상단 HP 래디얼과 기존 저체력 애니메이션은 현재 BP에 연결되어 있다.
30%/15% 표시 조건, 기본 경고 페이드와 라디얼 펄스를 구현했다. BP의 세 느낌표와 양쪽 Danger 그룹 이름을 확인했다. 런타임 검증 결과는 빌드 이후 확인한다.
