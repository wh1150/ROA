# Crunch 인트로 인수인계

> R4(2026-11-09)에서 `UTerCinematicEffectsComponent`와 이벤트 호스트·시퀀스 저작으로 대체됨. 현재 안내는 `Documentation/Features/WorldEvent/README.md`의 "크런치 연출 이전" 절을 따른다. 아래 본문은 이전 구조의 기록이다.

1. `BP_BossCrunch → Components → CrunchIntro`에서 `Intro Dialogue`, `Intro Sequence`, `Intro Montage`, `Desaturation Material`, `Return Fade Duration`을 조정한다. Return Fade Duration은 복귀 후 페이드 인 시간(초)이다.
2. Ter Dialogue Editor에서 `CrunchStartCombat`을 열면 `CinematicOnly` 그래프의 Action이 `Ter.Dialogue.Action.PlayBossIntro`를 요청한다. 수정 후 Save + Compile을 실행한다.
3. `LS_Crunch_CombatStart`의 Camera Cuts와 카메라 Transform 키를 편집한다. 런타임 원점은 Crunch 위치와 Yaw다. `CRUNCH Title → Transform`에서 타이틀의 위치와 가로 스케일 키를 조절한다. 보스 모션은 컴포넌트에서 몽타주로 재생한다.
4. 시퀀서 미리보기와 런타임 볼륨은 `MI_PP_InventoryEntry`를 사용한다. 런타임에는 보스와 타이틀의 공통 BodyStencil을 자동 지정한다.
5. HUDTest에서 새 PIE를 열고 Crunch가 플레이어와 교전하게 한다. 몽타주 동안 공격이 나오지 않고 플레이어 시점으로 복귀한 뒤 공격이 시작되는지 확인한다.
`CRUNCH Title → Decode Progress`의 0과 1 키를 옮겨 복호화 타이밍을 조절한다. 타이틀 문구와 셔플 문자는 타이틀 스폰 템플릿의 Crunch Title 설정에서 변경한다.
Playback Range 끝에서 플레이어 카메라로 복귀한다. Fade 트랙으로 마지막 컷이 검게 덮이는 시점을 편집하고, Intro Desaturation → Blend Weight에서 월드 탈색과 십자 그리드의 강도를 조절한다. 효과는 크런치 위치에서 시작하고 인벤토리의 MI_PP_InventoryEntry를 공유한다. 이 인스턴스를 편집하면 두 연출에 반영된다.

## Text3D 타이틀

- `BP_CrunchTitle → Text3DComponent`에서 폰트·크기·정렬·Extrude·재질을 설정한다. 문구는 `Crunch Title → Title`, 셔플 문자는 `Shuffle Characters`에서 변경한다.
- 머티리얼은 `Material → Style = Custom`으로 연결했다. 기본 Solid 모드에서는 Custom Material 슬롯 값이 표시용 재질로 사용되지 않는다. 현재 FNT_Display와 M_CrunchTitleMesh를 사용한다.
- 복호화부터 완성까지 하나의 Text3D를 사용한다. 고정 CRUNCH 메시를 별도로 교체할 필요가 없다. 시퀀서의 `Decode Progress` 0~1 트랙을 그대로 사용한다.
- 보스와 타이틀은 탈색·그리드·스캔라인 제외용 스텐실 246을 공유한다. 동적으로 생성된 글자 메시에도 자동 적용된다.
- `BP_BossCrunch → CrunchIntro → Crunch Intro|Rendering → Enable Cinematic FXAA`로 시네마틱 전용 FXAA를 조절한다. 종료·취소·정리 시 기존 AA 값을 복구하며 프로젝트 기본 AA 설정은 유지한다.
- 타이틀은 시퀀스가 직접 생성하는 Spawnable이다. 맵에 별도 타이틀 액터를 배치하지 않는다. 시퀀서의 BP_CrunchTitle 바인딩에서 편집한다.
- Text3D는 TextRender와 정면 축이 다르다. 현재 카메라에서 정방향 글자가 필요하면 시퀀서 타이틀 Transform의 Yaw를 180도로 조정한다. 위치·회전·스케일 키는 사용자 조정용으로 유지했으며, 화면 검증용 임시 배치는 저장하지 않았다.

코드 정리 이후에도 BP 속성명·카테고리와 시퀀스 트랙 사용법은 동일하다. 이번 정리는 소스 내부 상태와 등록 경로만 변경하며 디자인 에셋은 수정하지 않는다.

## 타이틀 드롭 섀도우

- `BP_CrunchTitle → Class Defaults → Crunch Title|Shadow` 또는 시퀀서의 `BP_CrunchTitle` 선택 후 같은 카테고리에서 설정한다.
- `Enable Shadow`: 그림자 표시. `Shadow Color`: RGB 색상과 알파 불투명도. 기본 검정/0.7이다.
- `Shadow Offset`: 글자 로컬 cm. X는 글자 뒤 깊이, Y는 가로, Z는 세로다. 기본 (1, 4, -4)이며 액터 스케일이 함께 적용된다.
- `Shadow Material`: 현재 `M_CrunchTitleShadow`가 연결돼 있다. 교체할 경우 `ShadowColor` Vector Parameter의 RGB와 A를 사용한다.
- BP에서 런타임에 위 값을 바꿨다면 `Refresh Shadow`를 호출한다. 에디터 재구성과 복호화 geometry 생성 완료 시에는 자동 반영된다.
- 조명에 의해 바닥으로 투영되는 Cast Shadow와 별개인 글자 뒤 드롭 섀도우다. 위치·크기·카메라 키는 수정하지 않았다.
