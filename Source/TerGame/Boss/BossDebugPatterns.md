# 임시 패턴 5종 연결

별도 AI 없이 현재 BossAIController / PatternSelector / Boss Attack Task / GAS를 사용한다.
이번 변경은 C++만 수정한다. 기존 BP/DA/StateTree 에셋은 아래 설정을 적용해야 한다.
공격 애니메이션, 대미지, 불꽃 VFX 및 패링 판정은 아직 없다.

## DA 설정

Boss Pattern Data DA 5개를 만들고 아래처럼 설정한다. Ability Class는 C++ 클래스를 직접 선택해도 된다.
개별 시간을 바꾸려면 해당 클래스를 부모로 GA BP를 생성하여 Boss | Debug 기본값을 수정한다.

| Pattern ID | Ability Class | Purpose | Hard Min / Max | Ideal Min / Max | Base / Distance Utility |
| --- | --- | --- | --- | --- | --- |
| MeleeAttack | BossDebugMeleeAbility | Attack | 0 / 450 | 0 / 350 | 1 / 2 |
| HeavyAttack | BossDebugHeavyAbility | Attack | 0 / 650 | 250 / 600 | 1 / 2 |
| SprintAttack | BossDebugSprintAbility | Attack | 1000 / 2000 | 1000 / 2000 | 1 / 8 |
| Shockwave | BossDebugShockwaveAbility | Attack | 1000 / 2000 | 1000 / 2000 | 1 / 8 |
| Reposition | BossDebugRepositionAbility | Reposition | 0 / 650 | 0 / 650 | 1 / 1 |

- 5개 모두 Use Hard Range를 켠다. Hard Range는 실행 가능 거리이고 Ideal Range는 가중치다.
- BP_BossCrunch의 Pattern Selector > Patterns 배열에 5개 DA를 넣는다.
- 기존 테스트 몽타주 DA는 배열에서 빼면 해당 Ability를 더 이상 부여하지 않는다. 에셋 자체는 삭제하지 않는다.
- Category Tag는 선택 조건에 사용하지 않으므로 이 테스트에서는 비워도 된다.
- BP_BossAIController의 Approach Distance를 650으로 맞춘다. 650~1000의 빈 구간에서는 접근한다.
- Reposition Distance 기본 650 / Reposition Angle 기본 100도. 근거리 측후방이고 Reposition이 실행 가능하면 우선한다.
- 임시 GA 내부 쿨다운은 GAS CanActivateAbility/CheckCooldown에서 검사한다. 실제 공격을 만들 때 Cooldown GE로 교체한다.

## StateTree 설정

1. Evaluate에 On Tick → Reposition을 추가한다. Enum Compare: AIController.DesiredAction == Reposition. Attack보다 위에 둔다.
2. Reposition 상태에 기존 Boss Attack Task를 추가하고 AIController를 Context에 바인딩한다. 같은 Task가 Purpose에 맞는 GA를 선택한다.
3. Reposition: On State Succeeded → Evaluate, On State Failed → Observe, On Tick(Stagger) → Stagger(High).
4. Attack: On State Succeeded → Evaluate. 임시 GA에 개별 Recovery Time이 있으므로 고정 Recover Delay는 중복이다.
5. Evaluate: DesiredAction == Inactive → Observe를 추가한다. 근거리 후보가 모두 쿨다운이면 짧게 기다린다.
6. Observe: Delay 0.5 → Evaluate. TurnToTarget은 Reposition을 쓸 수 없는 후방 상황의 정렬로 유지한다.
7. Approach: 성공 → Evaluate, 실패 → Observe. On Tick → Evaluate 조건은 Attack뿐 아니라 Reposition / TurnToTarget도 포함한다.
8. 기존 Recover 상태는 다른 전이가 참조하지 않는 것을 확인한 후 제거할 수 있다. C++ 코드에는 Recover 전용 Task가 없다.

공격/회전 중 타겟 위치 변경만으로 바로 재진입하지 않는다. 공격의 선딜·행동·후딜을 완료한 뒤 Evaluate에서 다시 판단한다.

## 관찰할 동작

- 화면/Output Log에 `[Boss] SprintAttack | Windup | Distance=... Angle=...` 등의 메시지가 한 단계당 한 번 출력된다.
- 근접 2종과 Shockwave는 제자리에서 기다리고 완료한다.
- SprintAttack은 실행 시작 때 타겟 방향을 고정하고, 타겟에서 약 350 떨어진 지점까지 직선 이동한다.
- Reposition은 현재 정면 방향으로 약 1200 이동한다. 가까운 후방 타겟과 거리를 벌리는 행동이다.
- 이동은 캡슐 Sweep과 NavMesh 확인으로 멈춘다. 경로를 돌아가는 추적 이동이 아니라 직선 대시다.
- 기본 쿨다운: 근접 4초, 중거리 5초, Reposition 8초(시작 기준). 중거리 후보가 없으면 접근한다.
- 직접 위치를 이동시키는 임시 대시이므로 이동 애니메이션/속도 표현은 검증 대상이 아니다.
- 벽 / NavMesh 경계로 막혀도 행동·후딜 시간이 지나면 완료하고 재평가한다.
- 후딜 중 큐브를 뒤로 옮기고 기다려 Reposition → 거리 재평가 → 중거리 패턴/접근이 이어지는지 확인한다.

## 코드 검증

- TerGameEditor Win64 Development 빌드 성공.
- `Ter.Boss.AttackFacing`, `Ter.Boss.HealthPoiseLifecycle` 자동 테스트 2개 통과. 보고서: `Saved/BossPatternTests/index.json`.
- 중거리 후보 우선, 목적별 후보 분리, CDO에서 인스턴스 쿨다운 검사, 취소 및 후딜 완료 후 정리를 검증했다.
- 테스트 월드에는 NavMesh가 없어 이동 차단 및 이후 정상 완료를 확인했다. 실제 대시 거리/벽 충돌/StateTree 전이는 맵에서 PIE 확인이 필요하다.
