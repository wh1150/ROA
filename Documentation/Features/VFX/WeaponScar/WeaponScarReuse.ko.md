# 검흔 MI 지정과 공격 외 재사용

## 공격마다 MI 선택

몽타주의 **Ter Attack Trace** NotifyState에서 **Attack Trace → Scar → Scar Material**에 사용할 MI를 지정한다. 비워 두면 기존 무기 컴포넌트의 `DecalMaterial`을 사용한다. 기존 몽타주에 MI를 일괄 지정하거나 범위 값을 바꾸지는 않는다.

`M_WeaponScarDecal`의 자식 MI 또는 기존 `MI_WeaponScarDecal_A/B/C`를 복제해서 사용한다. 공유 부모의 접촉 곡선·페이드·대상 메시 마스크 파라미터를 유지해야 한다.

| MI 파라미터 | 조절 내용 |
| --- | --- |
| UseScarColor | 0: 기존 열기 색, 1: ScarColor 사용 |
| ScarColor | 발광 색상. 기존 열기 밝기와 냉각 흐름을 유지한다. HDR 값으로 밝기도 조절할 수 있다. |
| ScarWidthScale | 중앙 검흔의 너비 배율. 기본 1, 0.5는 가늘게, 2는 굵게 표시한다. |
| Period | 구간 생성 이후 머티리얼의 표시 종료 시간 |
| CutDuration / CoolTime | 그려지는 속도와 열기가 식는 시간 |
| GlowIntensity | 발광 강도 |

`Width`, `Bend`, `UseReceiverMask`, `ReceiverStencil`은 컴포넌트가 궤적에 맞춰 갱신하는 내부 파라미터다. 기본 검흔은 `ScarUseWorldTime`, `ScarStartTime`, `ScarEndTime`, `ScarFadeDuration`으로 셰이더에서 Age/Fade를 계산한다. 이 시간 파라미터가 없는 사용자 머티리얼에는 기존 `Age`/`ScarFade`를 전달한다. MI별 너비 조절에는 `Width` 대신 `ScarWidthScale`을 쓴다. 투영 박스는 기존 무기 튜닝을 유지하므로 극단적으로 큰 너비 배율은 잘릴 수 있다.

색상 변경은 발광에 적용된다. 식은 금속 자국·노멀과 Niagara 불꽃의 색은 기존 설정을 따른다.

실제 공격 범위, RayOriginHeightOffset, TipExtension, 기본 투영 폭·깊이는 기존 공격/무기 설정을 따른다. MI를 바꿔도 데미지 범위는 바뀌지 않는다.

## 수명과 기본 동작

컴포넌트가 MI의 Period나 색상을 덮어쓰지 않는다. 기존 기본 MI는 Period·색상 그대로이며 ScarWidthScale 기본 1은 기존 모양을 유지한다.

데칼의 풀 유지 시간은 구간마다 `max(무기 Lifetime, 선택한 MI의 Period)`를 보관한다. MI의 Period가 길면 그 전에 컴포넌트가 데칼을 제거하지 않게 한다. 이 정리 시간은 마지막 접촉점 기준이며, 머티리얼의 표시 시간은 생성 시각 Age 기준이다. 기존 FadeDuration은 풀 수명 끝부분에 적용한다.

다음 공격이 다른 MI를 선택해도 기존 구간의 MI와 정리 수명은 바뀌지 않는다. 일반적인 고정 MI 에셋을 선택하는 방식이다. 같은 부모 MI를 런타임에 수정하면 그 MI를 상속한 기존 검흔에도 영향을 줄 수 있다.

공격별 설정 구조체와 Override Scar Settings는 제거했다. 공격 Notify에 남은 선택 값은 Scar Material 하나다.

## 검흔 전용 NotifyState

현재 공격 몽타주에는 별도 검흔 State를 추가할 필요가 없다. 검흔 전용 State가 없는 몽타주는 기존 **Ter Attack Trace**가 공격 판정 구간과 검흔 구간을 함께 관리하며, 공격의 고밀도 애니메이션 샘플링을 그대로 사용한다.

공격 판정이 없는 넉백·바닥 긁기 몽타주에는 **Add Notify State → Ter Weapon Scar**를 추가한다. State 양 끝을 드래그해서 검흔을 그리는 시작·종료 시점을 지정하고, Details의 **Scar → Scar Material**에 MI를 선택한다. 비워 두면 무기 기본 MI를 사용한다. 정상 종료와 중단 때 그리기 입력만 종료하고, 이미 남은 검흔은 각자 수명에 따라 사라진다.

| 애니메이션 구성 | 사용할 입력과 MI |
| --- | --- |
| 공격 판정 State만 존재 | 공격 샘플과 공격 State의 MI. 비어 있으면 무기 기본 MI |
| 검흔 State만 존재 | 전용 State 구간에서 현재 무기 포즈와 검흔 State의 MI |
| 둘 다 존재 | 전용 State 구간에서만 검흔 생성. 공격 쪽 검흔은 전체 구간에서 생성하지 않음 |
| 검흔 State 존재, 검흔 MI 비어 있음 | 전용 State 구간에서 무기 기본 MI. 공격 쪽 MI는 사용하지 않음 |

전용 State의 존재 여부를 공격 시작 시 원본 애니메이션과 해당 몽타주의 Notify 목록에서 확인한다. 두 State의 시간이 겹치는지, MI를 지정했는지와 관계없이 전용 State가 검흔을 전담한다. 전용 State 시작 전·종료 후에 공격 쪽 검흔으로 전환하지 않는다. 공격 판정과 데미지는 유지한다. 겹친 검흔 전용 State끼리는 마지막에 시작한 State 하나를 사용한다.

검흔 State는 캐릭터의 AttackTrace 컴포넌트가 관리하는 현재 Action 무기를 찾는다. 공격 판정 Notify 자체는 필요 없지만, Action 무기와 해당 무기의 WeaponScar 컴포넌트는 있어야 한다. 기본 `Blade_Tip` 소켓을 사용하며 필요하면 Advanced의 Tip Socket / Tip Offset을 지정한다. 무기 교체·해제 시 이전 무기의 State 입력은 정리된다.

검흔 State는 NotifyTick마다 현재 소켓 위치를 전달하고 기존 공간 보간을 사용한다. 공격 경로처럼 과거 애니메이션 포즈를 고밀도로 복원하지 않는다. 검사선은 캐릭터 기준점에서 검 끝으로 향하며 무기의 TipExtension을 적용한다. 공유 Notify 에셋에는 실행 핸들을 저장하지 않고 무기 컴포넌트에서 관리한다.

## 좌표를 직접 전달하는 외부 연출

`UTerWeaponScarComponent`가 접촉 검사, 데칼·불꽃 풀, 본 연결, 대상 메시 마스크를 공유한다. 공격은 기존 애니메이션 샘플을 전달하고, 외부 연출은 동일 API에 월드 좌표 검사선을 전달한다. 새 넉백 이동이나 애니메이션 에셋은 이번 변경에 포함하지 않았다.

현재 무기 PresentationActor의 TerWeaponScarComponent에서 호출한다. Blueprint에서도 같은 이름의 노드를 사용할 수 있다.

```cpp
// 반응 Ability/캐릭터 등 실행 인스턴스의 멤버
int32 GroundScarHandle = INDEX_NONE;

// 검을 바닥에 찍기 시작할 때. nullptr이면 무기 기본 MI 사용.
GroundScarHandle = Scar->BeginScar(GroundScarMI);

// 실제 검 끝 위치 갱신 뒤, 바닥을 긁는 동안
Scar->UpdateScar(GroundScarHandle,
    TipWorldPosition + FVector::UpVector * 10.0f,
    TipWorldPosition - FVector::UpVector * 30.0f);

// 긁기 종료, 몽타주 중단, 반응 취소 때
Scar->EndScar(GroundScarHandle);
GroundScarHandle = INDEX_NONE;
```

검사선의 위/아래 길이는 실제 애니메이션과 검 길이에 맞춘다. 외부 UpdateScar는 전달한 선을 그대로 쓰며 공격용 몸 기준점이나 60cm TipExtension을 추가하지 않는다. 과거 애니메이션 포즈를 복원하지 않으므로 호출자가 적절한 샘플을 전달해야 한다.

한 무기의 그리기 입력은 하나이며 새 BeginScar가 이전 입력을 대체한다. 기존 검흔은 남아서 각자 사라진다. 오래된 핸들의 Update/End는 새 입력을 건드리지 않는다. 핸들은 공유 Notify 에셋이 아니라 캐릭터/Ability의 실행 인스턴스에 저장하고, 종료/취소 시 반드시 EndScar를 호출한다. 실패한 BeginScar는 INDEX_NONE(-1)을 반환한다.

## 풀과 검증

- 공격과 외부 입력은 같은 무기별 20개 데칼 풀을 공유한다.
- 같은 MI는 기존 MID를 재사용한다. MI 전환에 대비한 여분 MID 캐시는 MaxScars 이하로 제한하므로 기본 설정에서는 구간 20개 + 여분 20개다.
- 처음 쓰는 MI 또는 캐시가 밀려난 MI에서는 새 MID가 필요할 수 있다. 매 Tick마다 MID를 만들거나 동기 에셋 로딩을 추가하지 않는다.
- 기본 MI의 표시 시간·색상과 범위는 유지하며, 대상 마스크와 양옆 보조 선 제거도 유지한다.
- 명령줄 에디터의 NullRHI 실행으로 머티리얼을 수정·저장한다. C++/UHT 빌드, Blueprint compile/save, GPU 렌더 및 PIE 통합 검증은 미실행이다.
- 새 반사 API를 사용하므로 정상 빌드 후 에디터를 재시작해야 한다. 프로젝트 빌드는 에이전트가 실행하지 않는다.

## 충돌 질의와 갱신 비용

- 공격 경로는 AttackTrace의 1/120초 애니메이션 포즈 샘플을 모두 받고, 각 포즈 사이를 `MaxBladeSampleTravel`에 필요한 만큼만 나눈다. 기본 설정에서 이동량이 10cm 이하면 기존 최소 3 substep 대신 1회, 10~20cm면 2회다. 실제 질의 수 감소는 이동량과 후보 수에 따라 다르다.
- 전용 검흔 State는 NotifyTick의 현재 포즈, 외부 API는 전달받은 검사선을 사용하며 기존 `BladeSamplesPerUpdate - 1` 최소 보간을 유지한다. 기본 설정은 3회다.
- `MaxBladeSubsteps`는 프레임 전체가 아닌 입력 샘플 한 번의 상한이다. C++ 기본값은 16, 설정 상한은 32이며 시작 샘플은 1회다. 별도 프레임 예산·시각 LOD로 과거 포즈를 버리지는 않는다.
- 각 substep은 WorldStatic complex Ray와 Enemy simple 후보 Ray를 수행한다. 후보 메시의 `LineTraceComponent`도 simple이며, 동일 substep 안에서는 같은 메시를 한 번만 검사한다. 정적 표면의 연결 확인에서는 추가 투영 검사가 발생할 수 있다.
- 몬스터 후보·메시 Ray는 가장 가까운 지형 접촉점까지로 잘라 벽 뒤 후보를 제외하고, 반환된 `Hit.Time`은 원래 검사선 기준으로 환산한다. 후보 배열은 컴포넌트에서 용량을 재사용하고 EndPlay에서 해제한다. 공격 Sweep은 검사선·충돌 프로필·검 끝 확장·뼈 접촉 조건이 달라 검흔 접촉으로 직접 대체하지 않는다.
- AttackTrace 바인딩만으로 Tick을 켜지 않는다. 유효한 `BeginScar` 또는 검흔 State 시작 시 켜고, 그리기 입력·검흔 State·잔여 strip이 모두 없으면 Tick 끝에서 끈다.
- `M_WeaponScarDecal` 및 A/B/C 자식은 셰이더에서 `max(GameTime - ScarStartTime, 0)`과 `saturate((ScarEndTime - GameTime) / ScarFadeDuration)`을 계산한다. 시작/구간 재사용 시 시각·수명을 설정하고, 점이 추가되어 모양을 재계산할 때만 종료 시각을 갱신한다. 접촉이 끝난 strip에는 매 프레임 MID setter를 호출하지 않는다. Tick은 수명·대상 정리와 진행 중 모양 갱신에 사용한다.
- GameTime은 pause를 따르고 월드 시간 배율을 반영한다. 기존 CPU 경과 시간처럼 소유자 CustomTimeDilation은 별도로 곱하지 않는다. `ScarUseWorldTime` 기본값은 0이며 컴포넌트가 1로 켜므로 수동 Age 미리보기와 기존 실행 파일도 유지된다. 시간 파라미터가 없는 사용자 머티리얼은 기존 CPU Age/Fade를 사용하며, Fade는 값이 바뀔 때만 전송한다.
- 에셋 수정·검증 스크립트는 [OptimizeWeaponScarMaterial.py](scripts/OptimizeWeaponScarMaterial.py)다. Python commandlet에서 기본은 dry run, `-ScarApply`는 대상 머티리얼만 백업·저장, `-ScarVerify`는 새로 로드한 그래프와 기존 CPU 시간식의 일치를 검증한다. 미저장 콘텐츠나 PIE가 있는 에디터에서는 실행하지 않는다.
- 변경된 C++는 빌드하지 않았다. 실제 병목·절감 시간 및 빠른 근접 궤적의 시각 품질은 PIE/Unreal Insights 비교가 필요하다. 셰이더 시간식의 수치 검증은 인게임 렌더 검증을 대신하지 않는다.
