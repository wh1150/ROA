# 장갑형 워커 표현 최적화

## 적용 상태

2026-11-03: 사용자가 이번 최적화 작업에 빌드·UBT를 허용한 뒤 **Development Editor 빌드·링크, 네 BP/DA 이관·저장·검증, 네 몬스터의 PIE 표현 경로 시험을 완료했다.** 아래 구조는 적용된 상태다. 재제작 시에도 dry run → 실행 → 검증 순서를 사용한다.

`ArmoredWalkerDeath.md`, `ArmorVFXComponentMigration.md`의 이전 BP 사망·CPD 0·손상 연출 수명 설명은 과거 구현 기록이다. 현재 사망 표현과 예산의 기준은 이 문서다.

## 문제별 변경

| 검토 항목 | 변경 | 필요한 최종 확인 |
|---|---|---|
| 부위 파괴 프레임의 CPU 스키닝·동적 메시·동기 충돌 생성 | 에디터에서 본별 StaticMesh와 단순 충돌을 미리 제작. DA가 참조하며 전투 중에는 배치·물리 활성화만 수행 | 실제 파괴 자세와 본별 파편 위치, 첫 파괴 CPU 시간 |
| 파편·연기·스파크·폭발·시체의 동시 수 증가 | 월드 단위 자원 예산, 거리 제한, 파편 풀, Niagara ManualRelease 풀 사용 | 다수 동시 파괴의 CPU/GPU·메모리 측정 |
| 몬스터당 SkeletalMesh 13개와 follower pose Tick | 잔류 메시 6개를 1개로 합쳐 총 8개로 감소. follower 자체 pose Tick 비활성화 | 애니메이션과 래그돌 추종, 잔류 파츠 누락·겹침 검사 |
| 살아 있을 때부터 Masked 머티리얼 사용 | 평소에는 기존 Opaque MI 사용, 디졸브 시작 때 공유 Masked MI로 교체 | 평상시 반사·그림자와 디졸브 중 외형 |
| BP Delay·사운드 Notify·액터 수명의 중복 타이밍 | 폭발 Notify 하나가 물리·VFX·사운드·후속 수명을 시작. Notify 누락 시에만 watchdog 실행 | 정상 재생·중단·화면 밖 사망 모두 폭발 1회 |
| CPD 0 충돌과 무기까지 일괄 적용 | `CorpseDissolve` 태그 메시만 CPD 24/25 사용. 시작·재사용 시 초기화 | 분리된 머리·팔다리·가슴 디졸브, 무기 제외 |
| 장갑 수치 컴포넌트에 메시 생성 책임 집중 | `UBossArmorComponent`는 수치·판정·이벤트 유지. `UTerArmorVFXComponent`가 표현 담당 | 기존 보스의 장갑 수치·HUD 회귀 확인 |
| 실제로는 BP에서만 해석하던 ExplosionScale | 몬스터 복사본 Niagara 내부의 Owner.Scale 소비 경로에 사용자 배율 연결 | Niagara 프리뷰·직접 스폰·몬스터 사망의 크기 일치 |
| 수작업 제작과 의미 검증 부재 | C++ 이관 도구, 변경 전 패키지 백업, 프로필 의미 검증, 재제작 경로 제공 | 네 BP 컴파일·프로필 검증 결과와 저장 후 재로딩 |
| 검토용 수백 메시·테스트 맵의 Cook 포함 | Review 두 폴더 NeverCook, 해당 테스트 맵만 비재귀 NeverCook 규칙 | 실제 Cook 결과에서 제외·게임용 의존성 유지 확인 |

이 변경은 정적 코드에서 확인한 비용 경로를 줄인다. 프레임 시간 개선량은 측정 전이므로 수치로 주장하지 않는다. 크런치 원본, 기본형 소드·스피어, 기존 공격 AI/StateTree, HP·장갑 수치, 사용자가 지정한 72개 VFX 배치는 수정 대상이 아니다.

## 이관

일반 C++ 빌드·에디터 재시작 이후, PIE를 중지하고 네 BP·네 배치 DA·공유 사망 에셋·현재 테스트 맵을 저장한다. 실행 도구는 예상 밖 머티리얼, 부모 클래스, 소스 데이터가 발견되면 중단한다.

에디터 Python 콘솔에서 다음 명령을 순서대로 실행할 수 있다. 별도 Python 파일은 필요 없다.

```python
import unreal
print(unreal.TerArmorVFXEditorLibrary.optimize_armored_walkers(True))
# PRECHECK FAILED가 없고 대상이 맞는지 확인한 다음 실행한다.
print(unreal.TerArmorVFXEditorLibrary.optimize_armored_walkers(False))
print(unreal.TerArmorVFXEditorLibrary.validate_armored_walkers())
```

실행 대상은 장갑형 네 BP와 네 프로필, 공통 디졸브 머티리얼과 MI, 몬스터용 사망 Niagara, 사망 시퀀스다. 현재 열린 맵에 대상 몬스터가 있다면 저장된 그 맵의 인스턴스도 갱신한다. 다른 맵의 과거 머티리얼·잔류 메시 오버라이드는 BeginPlay에서 알려진 이전 값에 한해 정규화한다.

생성 에셋은 `/Game/Ter/Enemy/Walker/Mesh/ArmorParts/Optimized/`에 저장한다. 기존 잔류 메시와 검토 BP는 제작 소스로 보존한다. 이관 완료 후 `AndroidDeath` BPC 대신 기존 `ArmorVFX` 컴포넌트와 프로필의 `Death`를 사용한다. BPC 에셋 자체는 삭제하지 않는다. 재실행은 파편·합쳐진 메시를 다시 제작하며 이미 이관된 프로필의 사망 튜닝과 각 부위 VFX 배치를 보존한다.

변경되는 기존 패키지는 `Saved/CodexBackups/ArmorOptimization_날짜/`에 백업한다. 중간 실패는 자동 롤백하지 않는다. 에디터를 저장 없이 닫고 해당 백업 파일을 원래 Content 경로로 복원한 뒤 재실행한다. 신규 생성 에셋은 백업이 없으므로 반환 메시지와 Git 변경 목록에서 별도로 확인한다.

## 예산과 수명

`Project Settings → Armor Presentation`에서 기본값을 조정할 수 있다.

| 설정 | 기본값 | 상한에 도달했을 때 |
|---|---:|---|
| 물리 파편 | 128개/월드 | 가장 오래된 활성 슬롯 재사용 |
| 부위 파괴당 파편 | 32개 | 나머지 생략 |
| 파편 활성화 | 8개/프레임 | 다음 프레임으로 분산. 위치는 활성화 시점의 본 자세로 계산 |
| 순간 Niagara | 24개/월드 | 사망 폭발은 가장 먼 파괴 연출을 교체. 파괴 연출은 더 먼 파괴 연출만 교체하고, 대상이 없으면 생략 |
| 손상 연기·스파크 | 가까운 몬스터 16마리 | 나머지 연출 중지, 0.5초마다 거리 재평가. 이미 표시 중인 몬스터는 거리 15% 우대(히스테리시스) |
| 시체 | 유지 중 16구/월드 (소프트 상한) | 가장 먼 유지 중 시체가 즉시 디졸브 시작. 순간 삭제하지 않음 |
| 상세 표현 거리 | 60m | 파편·순간 폭발·손상 연출 생략 |
| 파편 수명 | 5초 | 물리·충돌 중지, 풀로 반환 |
| 순간 Niagara 최대 수명 | 8초 | 완료되지 않은 연출도 강제 반환 |

최대 부하에서는 먼 시체가 4초보다 일찍 디졸브되거나 파편·VFX가 생략될 수 있다. 파편 속도·회전 범위도 같은 설정의 `Debris` 분류에서 조정한다. 장갑 수치와 피격 판정에는 이 예산을 적용하지 않는다. 게임플레이 액터는 현재 풀링하지 않는다. 미래에 재사용한다면 체력·Combat·이동·AI 상태 복구와 별도로 `ResetPresentationForReuse()`를 호출해야 한다.

장갑 표현 컴포넌트에는 Tick이 없다. 부위 파괴·사망·수명 종료 이벤트와 일회성 타이머를 사용한다. 거리 재평가 반복 타이머는 손상 표현 후보가 있을 때만 존재한다. 타이머는 게임 월드 시간 기준이며 액터별 CustomTimeDilation과 일치하는지는 실기 검증 대상이다.

## 사망·머티리얼 계약

- 프로필 `Death`에 몽타주, 폭발 시스템·소켓·Offset, 사운드, 부위별 속도·회전, 가슴 무작위 속도, 유지·디졸브 시간을 둔다.
- 사망 시퀀스의 1.65초에 `Armored Walker Explosion` Notify가 실행된다. 3초 watchdog은 Notify가 실행되지 않은 경우를 위한 보완이다.
- 현재 사망 몽타주는 소드 A/B `AM_ArmoredWalker_OverloadDeath_Sword`, 스피어 A/B `AM_ArmoredWalker_OverloadDeath_Spear`다. 이전 `AM/AS_ArmoredWalker_MalfunctionDeath`는 비교용으로 남겨 두었고 참조되지 않는다. 아래 "과부하 사망 모션" 참고.
- 폭발 뒤 4초 유지, 1초 디졸브 후 제거한다. CPD 24는 시작 게임 시간, 25는 지속 시간이며 `CorpseDissolve` 메시 전용으로 예약한다.
- 사망 Niagara의 사용자 파라미터는 기존 0.3에 숨겨진 BP 배율 3.2를 합쳐 0.96으로 이관한다. 이후에는 Niagara 자체가 배율을 해석하므로 1이 직접 스폰 기준 원래 크기다. 크런치 원본은 변경하지 않는다.
- 새 파편은 주 본 기준의 강체 근사다. 여러 본에 걸친 삼각형은 기존의 파괴 순간 CPU 스키닝 결과와 미세하게 다를 수 있어 관절 근처 검수가 필요하다.

## 검증 기록

- 소스·설정 diff와 엔진 API 선언 확인.
- NarshaMCP `predictive_check`, `build=false`, `dry_run=true`: 오류 0, 경고 1. 기존 `BPC_ArmoredWalkerDeath`의 `SetShowDamageWhileIntact` 호출 경고이며 함수 시그니처는 유지했다.
- `git diff --check` 통과.
- TerGameEditor Win64 Development: 빌드·링크 통과. 추가한 코드의 컴파일 경고는 정리했고 기존 NarshaMCP 플러그인 의존 경고는 유지한다.
- 이관 실행: `MIGRATION COMPLETE`, 네 BP 컴파일 상태와 프로필 의미 검증 `VALID`. 기존 패키지 25개를 갱신하고 파편 23개·통합 잔류 메시 2개를 생성했다. 정상 이관 백업은 `Saved/CodexBackups/ArmorOptimization_20261103_140739/`에 있다.
- 기존 VFX 배치 72개를 수치로 비교해 위치·회전·스케일 보존을 확인했다. 비교 전 스냅샷은 `Saved/ArmorOptimizationPlacementsBefore.json`이다.
- 에디터를 완전히 종료·재시작한 뒤 저장된 네 BP/프로필 검증이 다시 `VALID`였고, 72개 배치 수치 일치 및 네 프로필의 유지 4초·디졸브 1초 설정도 확인했다.
- 잔류 소스 중 머리는 별도 Skeleton 에셋을 사용했다. 합칠 때 리더 `SK_Walker_Base`의 전체 본 목록을 기준으로 본 이름을 매핑하며 모든 소스의 가중치를 변환한다. 원래 지오메트리의 정점·삼각형 총수 보존도 확인한다.
- PIE 표현 경로 시험: 소드 A/B·스피어 A/B 각각 SkeletalMesh 8개. 부위파괴/사망 이벤트를 직접 전달하고 몽타주를 재생했다. 약 0.17초에 물리 파편 40개, 약 1.97초에 파편 46개와 네 몬스터의 래그돌·몸통/머리 속도, 약 5.97초에 8개 메시 모두의 디졸브 MI 교체, 약 6.97초에 네 시체 제거와 활성 파편 0개를 확인했다. 시험 결과는 `Saved/ArmorOptimizationPIEProbe.json`이다.
- 이 시험은 표현 이벤트와 Notify 이후 경로를 확인한 것이다. 실제 평타/GAS 데미지부터 체력 0에 도달하는 전 구간과 디졸브의 화면 픽셀 변화는 이번 시험에 포함하지 않았다. 테스트 액터는 제거했고 테스트 맵 파일은 저장·수정하지 않았다.
- 패키지/Cook, 멀티플레이, Unreal Insights CPU/GPU 측정, 연출 상한을 초과하는 대규모 부하: 미실행. 수치상 프레임 개선이나 Cook 결과를 확정하지 않는다.

첫 실제 빌드에서 발견된 follower pose 보호 멤버 접근은 공개 `SetLeaderPoseComponent`로, Niagara private 헤더 의존은 exported stack utility로 교체했다. 재컴파일 표시는 exported `MarkNodeRequiresSynchronization`을 사용한다. 이관 코드의 `BlueprintGraph` 모듈 의존성도 추가한 뒤 실제 빌드·링크 성공을 확인했다.

## 2차 수정 (리뷰 반영)

- 사망 몽타주 오버라이드: 워커는 컴포넌트 BeginPlay 이후 ASC를 초기화하고, `UTerCombatComponent`는 초기화 때 오버라이드를 비운다. 그래서 실제 데미지로 사망하면 장갑형 사망 몽타주 대신 일반 몽타주가 재생되고, 폭발이 Notify가 아닌 watchdog으로 넘어갔다. Combat이 초기화를 마칠 때마다 `OnAbilitySystemInitialized`를 발행하고, `UTerArmorVFXComponent`가 이를 받아 오버라이드를 다시 등록한다. 플레이어 가드의 초기화 시 정리 동작은 유지한다.
- 사망 충돌: 폭발 시 래그돌 때문에 액터 충돌을 다시 켜는데, 이전에는 Capsule·HurtBox만 다시 껐다. 이제 BeginPlay에 모든 프리미티브의 충돌 상태를 기록하고, 폭발 때 본체 메시와 `ArmorDeathWeapon` 외에는 모두 끈다. 재사용 리셋도 본체 메시를 포함한 전체를 복원한다.
- 액터 수명: 디졸브가 끝나면 `OnDeathPresentationFinished`를 발행한다. 바인딩이 있으면 수신자(스폰·풀 시스템)가 파괴나 반환을 결정하고, 없으면 기존처럼 `Destroy`한다.
- BP 계약 검증: `UTerArmorWalkerValidator`가 Armor VFX 컴포넌트를 가진 BP를 검사한다. 장갑 엔트리↔프로필 파츠의 EntryId 일치, HurtBox 이름 존재, `ArmorVisual`+EntryId 태그 메시, `CorpseDissolve` 메시 재질이 프로필 Intact에서 파생되는지, `ArmorRemnant_Body`가 합쳐진 잔류 메시를 쓰는지 확인한다.
- 테스트: `Ter.Boss.ArmorResolve` 자동화 테스트가 감쇠 비율, 파괴 후 배율, 고갈 1회, 부위 판정, 구간 중복 소모 방지, 복구를 검사한다.
- BeginPlay의 잔류 메시·머티리얼 정규화는 이전에 저장된 배치 인스턴스용 임시 코드다. 해당 맵들을 다시 저장하면 제거한다.

## 과부하 사망 모션 (2026-11-03)

이전 사망 모션은 전투 대기 자세에서 1.65초간 제자리 떨림만 있어 피격 충격·무게 이동 없이 래그돌로 넘어갔다. 새 모션은 같은 스켈레톤의 사망 모캡(`Hit_Combat_Death_Seq`, 스피어는 `Spear_Hit_Combat_Death_v002`)을 몸의 기반으로 쓰고, 그 위에 기계 오작동 레이어를 얹었다. 60fps, 1.9초.

| 구간 | 내용 |
|---|---|
| 0–0.3초 | 모캡 피격 충격. 0.05–0.10초 히트스톱성 정지 |
| 0.3–0.9초 | 경련 4회(0.38/0.55/0.72/0.84초, 1프레임 스냅·짧은 정지·2프레임 단위 복귀), 0.55초 왼쪽 무릎 꺾임(골반 7cm 하강), 무기 팔부터 힘이 빠짐 |
| 0.9–1.5초 | 모캡 후퇴를 느리게 늘린 위에 가슴 아치·고개 젖힘·팔 벌림, 점점 커지는 진동, 1.07/1.29초 어깨 경련 |
| 1.50–1.62초 | 폭발 전 움츠림 |
| 1.65초 | 몸을 펼치는 폭발 프레임. 모캡이 뒤로 무너지기 시작한 불균형 자세라 래그돌로 자연스럽게 이어진다 |

- 다리는 2본 IK로 모캡의 발 위치에 고정(최대 오차 0.045cm). 소드 변형은 모캡의 `weapon_r1` 트랙을 유지한다.
- Notify: 스파크 소리 0.06/0.38/0.55/0.72/1.07초, `TerDropWeapon` 1.55초, `Armored Walker Explosion` 1.65초. 무기 드롭을 앞당기면 `DropWeapon`이 액터 충돌을 다시 켜 부위 HurtBox가 오래 살아 있으므로 기존 시점을 유지했다.
- 몽타주 블렌드 인 0.1초(피격 프레임이 뭉개지지 않도록), 블렌드 아웃 0.25초.
- 정면 피격 기준 한 종류다. 방향별 변형은 아직 없다.
- 검증: 저장 후 재로드한 키가 생성값과 0.008cm 이내로 일치, 두 몽타주·네 프로필·네 BP 데이터 검증 통과, 실제 장갑형 BP에 새 모션을 프레임별로 세워 정면·측면 BaseColor 캡처로 흐름 확인. 실제 데미지 사망 경로의 PIE 재생과 폭발 연결은 직접 확인이 필요하다.
