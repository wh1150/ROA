# 미사일 경고 상세 설계

## 요구사항과 책임

바닥 원/십자는 발사 즉시 나타나고 착탄이 가까워지면 띠·문구·공중 링·레이저가 나타난다.
십자 형상은 고정하고 불투명도/발광만 증가한다. 착탄 후 공통 블링크를 끝낸 뒤 제거한다.
BP가 컴포넌트 구성·배치·머테리얼·문구·높이를 소유한다. C++은 시각 계층을 생성하지 않는다.

## 호출 흐름

1. `ABossMissileActor::Launch`가 설정된 `ImpactIndicatorClass`를 착탄 위치에 생성한다.
2. `Initialize`가 컴포넌트와 MID를 한 번 수집한다. Ground 태그만 지면 normal에 맞춘다.
3. 미사일 Tick이 기존 비행 진행도(시간/FlightDuration)를 `SetFlightProgress`에 전달한다.
4. MI별 RevealStart/RevealWidth로 메시 가시성과 Progress를 갱신한다.
5. Grid 태그에만 GridProgress를 전달한다. 곡선 결과가 같으면 setter를 생략한다.
6. Impact는 경고에 BeginImpact 후 참조를 비워 경고 수명을 넘긴다. 경고는 짧은 Tick으로
   공통 GetToggleBlink를 평가하고 완료 후 자기 자신만 Destroy한다.
7. Impact 외 미사일 EndPlay/Destroyed는 보유 중인 경고를 즉시 제거한다.

별도 경고 클래스 미설정 시 기존 `Missile.ImpactIndicator` 메시 경로를 유지한다.
전투 수치, 비행, 폭발 피해는 변경하지 않는다. 클래스는 BP의 하드 참조로 사전 로드된다.

## 머테리얼과 마스킹

M_MissileWarning은 공유 master이다. Style 0=바닥, 1=띠, 2=공중 링, 3=레이저이며
파생 MI로 각 요소를 조절한다. 바닥 십자는 UV 반복 SDF + fwidth로 AA한다.
GridProgress가 UV/크기를 변경하지 않도록 유지한다. 띠는 열린 실린더 메시를 사용한다.
문구는 별도 font 기반 material로 원래 글리프 마스크를 보존한다.

DodgeWorldScan 마스크 대상은 기존 Mesh + TextRender로 한정한다. 임의의 충돌 Primitive를
렌더 대상으로 포함하지 않는다. 기존 stencil 소유권/복원 규칙은 유지한다.

## 갱신 비용과 수명

컴포넌트/Reveal 설정 수집과 MID 생성은 Initialize에서 한 번이다. 비행 중 경고 Tick은
회전 태그 대상과 0이 아닌 회전 속도가 있을 때만 켠다.
완료된 요소의 Progress setter는 중단하고 그리드 강도만 갱신한다. 완료/미변경 출력을 재전송하지 않는다.
착탄 블링크도 같은 Tick으로 처리한다. 월드 pause/time dilation 의미를 유지한다.
풀링은 도입하지 않았다. 동시 미사일 수에 따른 Actor/MID 생성 비용은 별도 측정 대상이다.

## 스타일 분리 후속 변경

2026-10-28: 바닥 채움과 작은 십자 그리드에 동일한 내부 원 마스크를 곱한다.
smoothstep(InnerRadius, InnerRadius + max(InnerMaskFeather, AA), radius)로
페더가 내부를 침범하지 않도록 한다. 원형 선과 긴 바는 이 채움 마스크와 독립적이다.
바깥 이중 원형 선/내부 원형 선은 각각 반두께·색·불투명도 파라미터를 사용한다.
긴 바의 RayColor는 작은 십자 그리드 Color와 독립적이다. 색은 각 요소 알파 가중 합으로 합성한다.
띠 높이는 BandHeight로 실린더 UV의 중앙에서 잘라내며 컴포넌트 구조·크기는 바꾸지 않는다.

문구는 기존 글리프 마스크를 보존하고 TextColor 파라미터를 발광 출력에 곱한다.
MI_MissileWarningText를 BP 두 TextRender에 지정했다. 이전 Python Color 위치 인자의 BGRA
순서 오류를 수정하고 컴포넌트 색을 명시적인 RGBA 흰색으로 설정하여 MI 색을 그대로 사용한다.
사용자가 조절한 MI_MissileWarningBand의 발광/반복/분할 값은 그대로 보존했다.
새 설정은 셰이더 파라미터이며 C++ setter나 프레임 수집을 추가하지 않는다.

## 공중 회전 후속 변경

사용자 확정: 바닥/문구는 고정하고 공중 링 2개와 경고 띠만 회전한다.
BP의 Component Tag MissileIndicator.Rotate가 회전 대상을 결정한다.
Initialize에서 해당 컴포넌트의 약한 참조를 한 번 캐시하며, 0이 아닌 RotationSpeed일 때만
비행 중 경고 Tick을 활성화한다. 월드 DeltaSeconds에 속도(도/초)를 곱해 AddWorldRotation한다.
새 컴포넌트 생성/계층 변경/텍스트 및 머테리얼 setter는 추가하지 않는다.
회전 속도가 0이면 비행 중 Tick은 비활성이며 착탄 블링크 때만 Tick을 켠다.
기존 종료 수명/공통 블링크 경로는 유지하고 BlinkDuration 기본값을 0.24초로 변경했다.
