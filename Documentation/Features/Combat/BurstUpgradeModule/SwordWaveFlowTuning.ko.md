# 검기 흐름·찢어짐 1차 조절 가이드

## 2026-10-26 검기 이동과 연기 흐름 동기화

이동 종료 후 연기 잔류 시간을 0.4초 추가했다. 도착 시 `ArriveTime`(Custom Primitive Data 1)과 `LingerTime`(2)을 전달해 기존 재질의 본체·연기 소멸 처리를 사용한다. 접촉 흉터는 즉시 마무리하고 Actor Tick을 끄므로 잔류 중에는 이동·피해·벽/흉터 쿼리가 없다. 0.4초 후 액터를 제거한다. Niagara가 없는 메시 검기와 전용 서버는 기존처럼 즉시 제거한다. C++ 정적 확인과 `git diff --check`만 수행했으며 실제 소멸 모습은 네이티브 코드 반영 후 확인해야 한다.

검기 Actor가 Niagara Custom Primitive Data 0에 `Speed`, 3에 실제 누적 이동 거리(cm)를 전달한다. 연기 흐름은 입자 나이나 `FlowPhase`로 이동 거리를 추정하지 않고 이 거리를 사용한다. 이동 정지·시간 배율·마지막 이동 구간의 거리 제한도 Actor 이동과 함께 반영된다.

`M_SwordWave_Flow`의 `SmokeDrag` 기본값은 1이다. 연기 무늬의 공간·이동 계수를 0.6으로 맞추고 초승달의 위치별 깊이와 컴포넌트 스케일로 보정한다. 따라서 이동 방향이 메시 X축과 일치하는 현재 Notify 설정에서 연기는 검기 기준으로 이동 거리만큼 뒤로 흐른다. 향후 MI에서 `SmokeDrag`를 덮어쓰면 1을 유지해야 한다. 속도 데이터가 없는 Niagara 미리보기에서는 기존 `FlowPhase` 흐름을 사용한다.

이번 변경은 Actor C++와 부모 머티리얼에만 적용했다. BP 수치·몽타주·Niagara 커브·색상·꼬리 형태는 수정하지 않았다. 머티리얼 저장·입력 연결·셰이더 통계 조회와 `git diff --check`를 확인했다. 프로젝트 빌드와 PIE는 실행하지 않았으므로, C++를 반영한 뒤 실제 공격에서의 화면 확인이 필요하다. 변경 전 재질 백업은 `Saved/Automation/SwordWaveSmokeSpeed/20261026-175202`에 있다.

작업 브랜치: `feat/burst-upgrade-module`.

이번 초안은 새 본체 머티리얼의 일반 노드로 흐름, 찢어지는 빈틈, 꼬리 출렁임을 만든다. C++·Blueprint 로직과 Custom HLSL은 추가하지 않았다. 디자인 비교·PIE 캡처는 진행하지 않았으며, 이후 사용자가 촬영한 화면을 기준으로 해당 부분만 조정한다.

## 수정할 에셋

- Niagara: `/Game/Ter/Player/Combat/SwordWave/Niagara/NS_Projectile_Slash`
- 머티리얼 인스턴스: `/Game/Ter/Player/Combat/SwordWave/Niagara/Resources/Materials/MI_SwordWave_SlashVolume`
- 새 부모 머티리얼: `/Game/Ter/Player/Combat/SwordWave/Niagara/Resources/Materials/M_SwordWave_Flow`

기존 MI를 새 부모에 연결했으므로 본체 메시와 Mesh Renderer의 재질을 다시 지정할 필요는 없다. 이전 부모 `M_Energy_Flow_Master`는 보존했다. 굴절 재질과 공격 파편 이미터, 수명 3배 설정은 이번 조정에서 수정하지 않았다.

## Niagara 커브 네 개

System의 `Red` / `Black_A` / `Black_B` 본체 이미터 각각에서 **Particle Update → Dynamic Material Parameters → Index 0**을 연다. 내부 오브젝트 이름은 `Red_4` / `Black_A_5` / `Black_B_6`이다. 네 입력은 모두 **Float from Curve**로 연결했다. UI에 재질 채널 이름 대신 `Index 0 Param 1~4`가 보이면 아래 표대로 대응한다.

| 입력 | 머티리얼 채널 | 의미 | 초안 커브 (가로축 → 값) |
|---|---|---|---|
| Param 1 / R | `FlowPhase` | 무늬와 꼬리 파동의 진행 위치. 기울기가 클수록 빠르며 평평하면 멈춘다 | 0→0, 0.25→2, 0.5→4, 1→8 |
| Param 2 / G | `TearAmount` | 날 뒤에 생기는 빈틈·갈라짐. 0은 채워진 면, 1에 가까울수록 많이 찢어진다 | 0→0.2, 0.2→0.35, 0.65→0.65, 1→0.95 |
| Param 3 / B | `TailMotion` | 꼬리의 좌우·상하 출렁임 배율. 0이면 파동만 멈추고 벌어진 기본 형태는 유지한다 | 0→0.35, 0.2→0.8, 0.7→1, 1→0.6 |
| Param 4 / A | `WingOpacity` | 본체 발광과 불투명도의 공통 배율. 0이면 본체가 사라진다 | 0→0.15, 0.08→1, 0.7→0.85, 1→0 |

가로축은 **Particles.NormalizedAge**, 즉 입자 생성 시 0, 수명 종료 시 1이다. 현재 주 검격 수명은 2초이므로 0.25는 약 0.5초에 해당한다. Curve Index의 연결은 그대로 두고 커브의 키를 수정하면 된다. 기본 키는 선형 보간이다.

본체 세 레이어에 같은 초기 커브를 넣었다. 전체를 같은 방향으로 바꾸려면 세 이미터를 함께 맞추고, 서로 다른 흐름을 겹치려면 각 레이어의 `FlowPhase`·`TearAmount` 커브를 다르게 조절한다. 변경 후 Niagara를 Compile / Save한다. 기존 Index 0의 `Panning_Opacity / Distortion / EdgeAdd / ColorPower` 용도는 새 본체 재질에서 위 네 제어로 대체했다. 굴절 외피는 이 채널을 사용하지 않는다.

## MI에서 기본 형태 조절

파라미터 왼쪽 체크박스를 켜서 해당 값을 덮어쓴다. MI는 세 본체 레이어가 공유한다.

| 그룹 | 파라미터 | 초안 값 | 조절 결과 |
|---|---|---:|---|
| 01 Colors | `WaveEdgeColor` | (8, 25, 38) | 밝은 날의 HDR 발광색 |
| 01 Colors | `WaveBodyColor` | (0.04, 0.5, 2) | 밝은 파란 줄기의 발광색 |
| 01 Colors | `WaveDeepColor` | (0.008, 0.03, 0.25) | 줄기 사이 짙은 파란 영역 |
| 01 Colors | `WaveEmission` | 1 | 전체 발광 배율 |
| 02 Flow and Tear | `BladeWidth` | 0.055 | 찢어지지 않는 밝은 날의 폭 |
| 02 Flow and Tear | `RibbonCount` | 7 | 초승달 폭 방향의 큰 불길 패턴 밀도. 개별 줄기 수가 아니다 |
| 02 Flow and Tear | `FlowStretch` | 1.6 | 날에서 꼬리 방향의 무늬 빈도 |
| 02 Flow and Tear | `FlowSpeed` | 2.25 | Niagara FlowPhase의 진행 속도 배율 |
| 02 Flow and Tear | `FlowTurbulence` | 0.8 | 넓은 불길 내부의 소용돌이와 말림 강도 |
| 02 Flow and Tear | `TearSoftness` | 0.12 | 찢어지는 경계의 부드러움 |
| 02 Flow and Tear | `FlameFill` | 0.2 | 넓게 이어지는 불길의 양. 높이면 빈틈 사이에 면이 더 남는다 |
| 01 Colors | `FlameHotEmission` | 0.45 | 불길 내부의 흰 발광을 날 발광색 대비 조절하는 배율 |
| 03 Tail Shape | `TailLength` | 1.8 | 고정된 날 뒤로 늘어나는 길이. 폭 방향 스케일을 기준으로 보정한다 |
| 03 Tail Shape | `TailFlare` | 2.2 | 뒤쪽이 벌어지는 두께 |
| 03 Tail Shape | `BladeThickness` | 0.04 | 날 자체의 두께 |
| 03 Tail Shape | `TailWaveAmplitude` | 55 | 폭 방향 스케일을 기준으로 한 출렁임 크기. TailMotion 커브와 곱해진다 |
| 03 Tail Shape | `TailWaveFrequency` | 4.5 | 초승달 폭 방향 파동 빈도 |
| 04 Opacity | `WingOpacity` | 0.6 | 날개 면의 기본 불투명도. 같은 이름의 Niagara 값은 시간 배율 |
| 04 Opacity | `TailFadePower` | 0.8 | 클수록 꼬리 방향으로 더 빨리 옅어진다 |

먼저 `TearAmount`로 빈틈을 잡고, `FlowPhase` 기울기로 흐르는 속도를 맞춘 뒤 `TailMotion`으로 형태 변화량을 맞추면 된다. 날의 위치는 고정하고 뒤쪽에 갈수록 길이 변화와 파동을 강하게 적용한다. 뒤쪽 끝면은 계속 열린 상태다. 투명한 빈틈에서는 발광도 함께 줄어든다.

메시의 원본 정점·UV는 유지하고, 늘어나는 꼬리가 컬링되지 않도록 시각 바운드만 확장했다. 현재 Medium/Large의 축 비율 X:Y:Z=1:3:0.2와 MI 슬라이더 범위를 기준으로 여유를 잡았으며 임의로 큰 값이나 다른 축 비율을 직접 입력할 때는 바운드도 확인해야 한다. 기존 굴절 외피는 새 꼬리 길이에 따라 자동으로 늘어나지 않는다. 필요하면 후속 캡처에서 굴절 범위만 별도로 맞춘다.

## 꼬리 움직임·게임 길이 보정

게임의 Medium 검기는 Niagara 컴포넌트 스케일이 (120,360,24)/550이다. 길이 축 X가 폭 축 Y의 1/3이고 두께 축 Z는 Y의 1/15라서, 동일한 재질도 미리보기보다 꼬리가 짧고 상하 움직임이 작았다. 일반 Transform·Length 노드로 각 입자의 축 스케일을 구해 꼬리 깊이는 Y/X, 상하 파동만 Y/Z로 보정한다. 총 꼬리 깊이는 `원본 깊이 × TailLength × 폭 스케일`이며 날 위치·기본 두께·충돌 크기는 유지한다. 균일 스케일 미리보기에서는 보정 비율이 1이다.

MI 오버라이드에서 흐름 속도 1→2.25, 흐름 휘어짐 0.35→0.8, 출렁임 24→55, 파동 빈도 2.5→4.5, 꼬리 감쇠 1.25→0.8로 조정했다. Niagara 커브는 그대로 유지했다. 위 표는 현재 MI 유효값이며 부모 머티리얼의 초안 기본값과 다를 수 있다. 검기 자체를 길게 조절하려면 `TailLength`, 출렁임을 조절하려면 `TailWaveAmplitude`와 Niagara `TailMotion`을 사용한다.

## 검증 범위

일반 노드 연결·머티리얼 셰이더 상태, 세 이미터의 네 커브 연결과 NormalizedAge 입력, Niagara 스크립트 상태, 저장 후 재로드를 확인한다. C++ 빌드, PIE 동작, 디자인 평가·이미지 캡처, 패키징 및 GPU 비용 측정은 이번 초안에 포함하지 않는다.

백업과 구조 확인 자료: `Saved/Automation/SwordWaveNiagara/MaterialFlowControls`.

## 2026-10-26 넓은 불길 패턴

촉수처럼 일정하게 나뉘던 사인 줄무늬를 출력에서 분리하고, 일반 머티리얼 노드로 두 크기의 뒤틀린 소용돌이 패턴을 겹쳤다. GIF 시안의 넓게 이어지는 바탕, 불규칙하게 열리는 틈, 요동치는 꼬리 끝, 불길 내부의 흰 발광을 같은 연속 패턴에서 계산한다. `FlowNoise`·`TearNoise` 텍스처는 새 출력에서 사용하지 않는다. 이전 표면 패턴의 노드는 UE 5.8 노드 삭제 API의 크래시 때문에 출력에서 분리된 상태로 남겼다.

기존 MI의 색·속도·꼬리 형태 값과 Niagara 커브는 보존했다. R/FlowPhase는 불길 진행, G/TearAmount는 빈틈, B/TailMotion은 기존 메시 출렁임, A/WingOpacity는 공통 표시 강도로 계속 사용한다. `FlameFill`과 `FlameHotEmission`을 새 MI 조절 항목으로 추가했다. 꼬리 길이·상하 움직임의 축 스케일 보정과 열린 뒷면은 유지한다. 별도의 떨어진 불길 파티클은 추가하지 않았으며 기존 공격 파편과 굴절 재질도 유지한다.

이 변경은 표면 머티리얼을 GIF 방향으로 옮긴 초안이다. GIF의 2D 합성과 UE의 HDR 발광·노출·입자 수명은 다르므로 화면이 동일하다고 보장하지 않는다. 디자인 검토는 사용자가 촬영한 후속 캡처로 진행한다.
