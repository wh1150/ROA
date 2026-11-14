## 2026-11-13 · Head–Arm / Torso–Leg 직접 전환

기준: develop / d1ec829fa + 미커밋 변경.

완료: 두 전환의 양방향 4개를 DA_UISequenceCamera에 저장(총22개), 원래18개 동일 확인. C++에서 정확한 소켓 쌍 전환 우선순위와 중간 역전 재생 처리. 사용자 시퀀스는 수정하지 않았다. 검증 완료: TerGameEditor 빌드 성공, 카탈로그 VALID/오류0/경고0. PIE에서 Head→Arm 정방향, Arm→Head 역방향, Torso→Leg 정방향, Leg→Torso 역방향의 해당 시퀀스 재생 및 도착 후 HeadToLeg 정지 유지가 모두 기록됐다. 대조군 Head→Torso도 기존 경로로 재생/정지했다. 근거는 Saved/Backups/InventoryDirectPairs-20261113/runtime.json이며 에디터 Python에서 최신 결과 5개 모두 played/settled=true를 조회했다. 재생 도중 방향 반전 분기는 정적 검토했으며 별도 실행 표본은 없다. 테스트 PIE 종료, 에디터 유지.

# 인벤토리 시퀀스 진행 현황

기준: `develop` / `6722f3dfa` + 기존 미커밋 변경 포함. 갱신: 2026-11-12 KST.

## 최신 작업 · 부위 직접 진입과 역재생 복귀

기준 `develop` / `6722f3dfa`와 미커밋 변경, 2026-11-12 KST.

- 완료. 전신샷 미리보기의 클릭 소켓을 첫 카메라 요청에 전달하고, Overview와 Elly·Torso1·Arm1·Leg1 사이에 부위별 Enter 정방향·역방향 연결을 구성했다.
- 완료. Enter 종료 후 같은 부위 마커에서 시작하도록 변경했다. 기존 보간 설정을 사용해 Enter와 마커의 자세 차이를 연결한다.
- 확인. 카탈로그 저장 및 데이터 검증 VALID, 오류·경고 0. 전환 18개. C++ 호출·상태 초기화와 텍스트 diff 검토 완료.
- 미검증. 빌드와 PIE는 이번 변경에서 실행하지 않았다. 전신샷 호버 목록의 가슴·팔·다리 직접 진입, 상세 소켓 이동 후 Esc, 진입 중 빠른 복귀를 실제 화면에서 확인한다.
- 근거. `Saved/Backups/InventorySocketEnter-20261112/connection.json`.

## 최신 작업: HeadToLeg 소켓 연결

기준 `develop` / `6722f3dfa` + 미커밋 변경. 갱신 2026-11-12 KST.

- 완료. `SC_UI_Inventory_HeadToLeg`의 기존 마커 0/21/42/63/84에 Elly/Torso1/Arm1/Leg1/Elly 프로필 태그를 적용했다.
- 완료. `DA_UISequenceCamera`의 네 프로필을 HeadToLeg로 연결하고 Use Profile Path를 유지했다. 84프레임을 포함하도록 배타적 끝은 85다.
- 확인. 촬영 키 시각 동일, 두 에셋 저장 성공, 데이터 검증 VALID 및 오류·경고 0.
- 미검증. 이번 연결의 실제 PIE에서 네 정지점, Head↔Arm, Head↔Leg, 다른 모듈 복귀를 확인한다. 이번 변경에서 C++ 빌드는 실행하지 않았다.
- 근거. `Saved/Backups/InventoryHeadToLeg-20261112/connection.json`.

이하 내용은 이전 레일 작업의 검증 기록이다.

## 현재 상태

- 레일 시퀀스 저작·저장, 카탈로그 연결, C++ 빌드와 주요 PIE 검증 완료.
- 현재 사용 에셋: `/Game/Ter/Camera/UI/InventorySequence/SC_UI_Inventory_EllyRail`.
- 이전 EllyOrbit과 원본 EnterElly/Torso/Arm/Leg는 보존했다.
- 사용자 승인: 새 경로/Offset/Influence/왼쪽 1/3 추적, 기존 부위 이동 유지, 필요한 빌드·재시작·PIE 검증. 무관한 UI/다른 팀 작업은 변경하지 않았다.

## 완료

- ATerSequenceCameraRail: 레일 + 시퀀서/BP 편집 가능한 TargetOffset / TargetScreenPosition / Influence.
- Sequence 모드에서 태그로 레일을 찾아 약한 참조로 재사용하고, 실제 요청 대상을 주입해 최종 촬영 방향 보정.
- EllyRail에 카메라 Path 제약, 37개 스플라인 제어점, 진행도 키, 부위별 Offset Z, 화면 좌표(1/3,1/2), Influence=1 저작.
- Head/Torso/Arm/Leg/Head 마커0/18/36/54/108과 닫힌 회전 유지.
- DA_UISequenceCamera의 네 부위만 EllyRail + UseProfilePath=true로 연결. 기존 Entry/다른 프로필/전환 배열 유지.
- 같은 플레이어를 사용한 구간 재생·역재생·경계 랩, 빠른 재선택과 진입 중 최신 요청 유지 구현.
- 다른 모듈/전신샷 전환 전 Head 앵커 복귀, 카메라 종료 시 경로/보류 상태 정리 구현.
- 성공한 소켓 선택과 카메라 요청 연결, BP 편집 가능한 SocketCameraProfiles와 부위별 native 기본값 추가.
- 기존 BP_UISequenceCamera의 Follow Target Location=true를 에디터에서 확인. 이전 문서의 미설정 상태는 해소돼 있다.
- PlayTo 포함 끝점의 1tick 초과 정지 보정, 경로 해석 실패 시 무한 Idle 루프 방지.
- 01 인간 인수인계, 02 AI 인수인계 갱신. 추가 WBP/ViewModel/View Binding 변경 없음.

## 실행 검증

- TerGameEditor Win64 Development 빌드: Succeeded, UBA 12 actions, 총27.78초. 새 클래스를 로드하도록 에디터 재시작 완료.
- DA_UISequenceCamera 에디터 데이터 검증: VALID.
- PIE 정지 검사: 27개 동작/관측 이벤트, 실패0. 네 부위 도착 프레임0/18/36/54와 Pause 유지, Head↔Leg/Head↔Arm, 이동 중 빠른 재선택 후 최신 목적지 정지 확인.
- PIE 구도 검사: 네 부위 정지와 이동 중 추적 기준점의 가로 약0.33287, 세로 약0.5. 이동 표본 최대 정규화 오차0.000464 미만(실행한 뷰포트 기준). 1/3과의 픽셀 단위 차이는 남아 있으므로 수학적으로 무오차라고 보고하지 않는다.
- 대상 위치를 (137,-84,0)cm 이동했을 때 실제 카메라도 정확히 같은 값 이동했고 구도가 유지됐다. 대상 위치는 테스트 후 복구했다.
- Influence=0 시 원래 시퀀스 회전과 오차0, Influence=1 복귀 시 1/3 구도 복구 확인. TargetOffset Z+15cm 변경 시 새 기준점을 계속 추적했고 원래 Offset도 복구했다.
- 무기로 이동 시 활성 레일0, 엘리 재진입 시 활성 레일1 및 정지 상태 확인.
- 실제 PIE 캡처에서 엘리 상반신/머리의 왼쪽 구도를 시각 확인했다. 이 캡처는 월드 뷰이며 UI 자체의 배치를 검증한 것이 아니다.
- 대상 C++/문서 git diff --check 통과. 전체 작업 트리 diff --check는 환경의 git-lfs 필터 프로세스 권한 오류가 있어 대상 텍스트 파일 검사로 제한했다.

## 한계 / 다음 확인

- 구도 추적은 Ter 카메라 스택의 최종 View에 적용된다. 시퀀서 단독 재생 프리뷰에는 SchoolGirl 추적 보정이 표시되지 않는다. 레일·원래 회전은 시퀀서, Offset/Influence 최종 구도는 인벤토리 PIE에서 확인한다.
- 화면 좌표는 TargetOffset 기준점이다. 애니메이션에 따른 머리카락/신체 외곽이나 UI 경계를 보장하는 기능은 아니다.
- 다른 종횡비·분할 화면·레벨 전환·타깃 파괴·공간 전환/텔레포트는 별도 실행 검증하지 않았다. 성능 수치는 측정하지 않았다.
- 전신샷 복귀를 요청한 뒤 PIE가 종료돼 최종 복귀/전체 닫기 검증은 완료하지 못했다. PIE 종료 후 이전 월드의 객체가 관측되지 않는 결과를 복귀 성공으로 세지 않았다.
- 실행 코드는 추가 월드 검색/동기 로딩/타이머를 도입하지 않았다. 새 레일의 엔진 기본 Tick과 활성 카메라당 고정 구도 계산은 존재한다.
- 사용자는 레일 제어점, Path 키·커브, 부위별 Offset을 취향에 맞게 조절한다. 마커 시간과 닫힌 시작/끝 구도 일관성은 함께 유지한다.

## 근거

`Saved/Backups/InventoryEllyRail-20261112`: DA_UISequenceCamera.before.uasset, asset_report.json, create_elly_rail.py, check_rail_stops.py / pie_stop_checks.json, check_rail_framing.py / pie_framing_checks.json.

초기 PIE는 열린 시퀀서 프리뷰가 경로를 기본2점으로 덮은 실패를 확인한 뒤 중단했고, 시퀀서를 닫아37점 템플릿을 저장한 뒤 재검증했다. 초기 테스트 도구의 Python getter 이름 오류도 수정 후 재실행했다. 위 성공 결과는 마지막 완료된 검사 기준이다. 저작 스크립트를 다시 실행해 사용자 편집을 덮지 않는다.

필수 추가 에셋 할당은 없다. 01/02의 이전 Orbit 구현 기록에 있는 미빌드/미검증 문장은 과거 상태다. 현재 외부 차단 요인은 없다.
