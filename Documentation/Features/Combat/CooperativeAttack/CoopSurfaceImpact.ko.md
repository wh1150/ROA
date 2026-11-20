# 협공 Rain 지형 타격 효과

## 적용

1. 에디터를 닫고 C++를 빌드한 뒤 다시 엽니다. 새 `Ter Coop Surface Impact` NotifyState가 필요합니다.
2. 에디터 Python 콘솔에서 아래를 실행합니다. 기본 실행은 변경 없이 구간을 확인합니다.

```python
exec(open(r"E:/Projects/ue5/TeamProject/Ter/Documentation/Features/Combat/CooperativeAttack/scripts/SetupCooperativeRainSurfaceImpact.py", encoding="utf-8").read())
setup()
setup(dry_run=False)
```

3. `BP_CoopBit` 기본값의 `Cooperative Attack > Surface Impact > Surface Impact VFX > System`에 Niagara를 지정합니다.

설정 스크립트는 `AM_Coop_PinRain` 7개, `AM_Coop_PinRainDense` 14개의 기존 Coop Trail 구간과 비트 선택을 별도 지형 타격 노티파이로 복사합니다. 적용 전에 원본 패키지를 `Saved/CooperativeSurfaceImpactSetup`에 백업합니다. 이미 같은 구간이 있으면 건너뛰고, 기존 구간이 다르면 덮어쓰지 않습니다.

## 동작과 조정

- 실행 중 트레일 표시 여부와 독립적으로 동작합니다. 이후 지형 타격 구간은 몽타주의 `Coop Surface Impact` 트랙에서 따로 조정합니다.
- 노티파이의 `bit_a/b/c`로 검사할 비트를 고르고, `Radius`로 칼끝 구체의 월드 반지름을 정합니다. 기본값은 2cm입니다.
- `BP_CoopBit` 기본값의 `Cooperative Attack > Surface Impact > Surface Impact Object Types`에서 검사 대상을 지정합니다. 기본값은 `WorldStatic`, `WorldDynamic`이며, 비우면 검사하지 않습니다.
- 메시의 `Blade_Tip` 소켓을 기존 공격 포즈 샘플링으로 추적합니다. 이전 위치에서 현재 위치까지 지정한 오브젝트 유형을 대상으로 Sphere Sweep합니다.
- 각 노티파이 구간에서 비트별 첫 접촉에만 재생합니다. 지형에 피해를 주거나 적 타격 VFX를 호출하지 않습니다.
- 효과의 로컬 +Z축이 표면 법선을 향합니다. `Surface Impact VFX.Offset`으로 위치·회전·크기를 조정할 수 있습니다.
- VFX가 없거나 `Blade_Tip` 소켓이 없으면 해당 비트의 지형 검사를 생략합니다. 칼끝이 실제 충돌 표면에 닿아야 효과가 납니다.
- 애니메이션이 되감기거나 액터가 순간 이동하면 이전 칼끝 샘플을 버립니다. 이미 효과가 난 구간은 다시 재생하지 않습니다.

## 검증 상태

에디터에서 원본 Rain 구간 7개/14개를 읽는 dry run, 소스 diff 공백 검사, 엔진 충돌 API 선언을 확인했습니다. 빌드, 새 노티파이의 실제 몽타주 저장, VFX 지정 및 런타임 접촉 검증은 아직 수행하지 않았습니다.
