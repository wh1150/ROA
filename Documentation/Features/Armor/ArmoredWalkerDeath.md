# 장갑형 워커 사망

> 2026-11-03 최적화 이후 현재 구현은 [ArmorPresentationOptimization.md](ArmorPresentationOptimization.md)를 따른다. 아래 BPC·Delay·CPD 0 설명은 이전 구현 기록이다. 현재는 `ArmorVFX` 컴포넌트와 프로필 DA의 `Death`, 폭발 Notify, CPD 24/25를 사용한다.

소드 A/B와 스피어 A/B 네 장갑형에만 적용한다. 기본형의 사망 설정은 변경하지 않는다.

## 순서

1. 사망 반응에서 `AM_ArmoredWalker_MalfunctionDeath`를 재생한다. 전투 대기 자세를 기준으로 관절이 멈칫하며 떨리는 전용 시퀀스를 만들었다. 전기음과 함께 남은 부위의 연기·스파크를 활성화한다.
2. 시퀀스 1.55초에 기존 `TerDropWeapon` Notify로 무기를 놓는다.
3. 사망 이벤트 1.65초 뒤 가슴에서 큰 폭발을 생성하고 메인 메시를 래그돌로 전환한다. `head`, `upperarm_l/r`, `thigh_l/r` 관절을 끊고 각 부위에 바깥 방향 속도와 회전을 준다. 장갑과 잔류 부품은 기존 메인 본 추종을 유지한다.
4. 폭발 후 4초간 유지한 뒤 약 1초 동안 픽셀 조각 형태로 디졸브한다. 폭발 5초 뒤 시체 액터를 제거한다.

## 에셋

- `/Game/Ter/Enemy/Walker/Death/AS_ArmoredWalker_MalfunctionDeath`
- `/Game/Ter/Enemy/Walker/Death/AM_ArmoredWalker_MalfunctionDeath`
- `/Game/Ter/Enemy/Walker/Death/BPC_ArmoredWalkerDeath`
- `/Game/Ter/VFX/Enemy/ArmoredWalker/Death/NS_ArmoredWalker_DeathMissileImpact`
- `/Game/Ter/Enemy/Walker/Death/M_ArmoredWalker_Corpse`
- `/Game/Ter/Enemy/Walker/Death/MI_ArmoredWalker_Corpse_Base`
- `/Game/Ter/Enemy/Walker/Death/MI_ArmoredWalker_Corpse_Armor`

네 BP의 `AndroidDeath` 컴포넌트는 하나의 공통 BPC를 공유한다. 사망 반응에서만 `StartMalfunctionDeath`를 호출한다. 발도/비발도 양쪽 Death 몽타주를 지정했고, 테스트 맵의 소드 A/B 인스턴스에 남은 이전 Death 설정도 갱신했다. 폭발 시스템은 아래 몬스터용 복사본을 사용하며 크런치 원본은 수정하지 않았다. 타이밍·속도·회전·폭발 크기는 공통 BPC 그래프에서 조절한다.

미사용 복사본 `NS_ArmoredWalker_DeathExplosion`, `NS_ArmoredWalker_DeathMissileImpact_Upward`는 참조가 없음을 확인한 후 삭제했다. 삭제 전 파일은 `Saved/CodexBackups/UnusedDeathVFX_날짜/`에 보관했다. 크런치 원본과 현재 사용 중인 아래 복사본은 유지한다.

현재 사망 폭발은 일반 `NS_Crunch_MissileImpact`를 `NS_ArmoredWalker_DeathMissileImpact`로 별도 복제하여 사용한다. `User.ExplosionScale`은 사용자가 이전 복사본에서 조정한 값 0.3을 이어받았다. 기존 BP의 읽기·곱하기·활성화 연결은 유지한다. 실제 합성 스케일은 `3.2 × 0.3 = 0.96`이며, 즉시 SimCache 캡처에서 10개 이미터를 확인했다.

복사본 Niagara의 User Parameters에 `User.ExplosionScale`(Float, 기본값 1)을 추가했다. 값을 저장하면 다음 사망 폭발에 적용된다. `BPC_ArmoredWalkerDeath`가 비활성 상태로 시스템을 생성한 뒤 파라미터를 읽고 기존 컴포넌트 Scale 3.2에 곱한 다음 Activate한다. 따라서 0.5=절반, 1=기존 크기, 2=두 배다. 7개 이미터의 기존 크기·위치·속도 계산을 그대로 사용하며 원본 시스템은 변경하지 않는다. BP가 소비하는 파라미터이므로 Niagara 에디터 단독 미리보기의 크기를 직접 바꾸지는 않는다. PIE 사망 이벤트 시험에서 값 2 → 실제 월드 스케일 `(6.4,6.4,6.4)`·활성 상태를 확인했다. 시험 후 기본값 1을 복구해 저장했고 BP/시스템 2개 에셋 검증을 통과했다.

후속 조정: 사망 폭발 Scale은 `(0.8,0.8,0.8)`에서 `(3.2,3.2,3.2)`로 4배 확대했다. 다섯 부위의 선형·회전 임펄스는 최초 설정의 70%로 줄였다. 수정한 11개 핀 값을 다시 읽어 확인했고 공통 BPC 컴파일·저장을 완료했다. 이 수치 조정 후 화면상 재생 확인은 별도다.

2026-11-03 추가 조정: 머리·팔다리의 선형·회전 임펄스를 직전 값의 70%로 다시 낮췄다(최초 설정의 49%). 모든 관절 절단이 끝난 후 몸통 `pelvis`에도 무게와 무관한 속도 변화를 준다. 위쪽 월드 Z를 중심으로 반각 60도 원뿔 안의 랜덤 방향 × 350cm/s를 사용하며, 회전은 랜덤 축 × 180도/s다. 아래로 바로 떨어지는 방향은 제외하고 수평 방향은 매번 무작위로 고른다. 폭발 크기·디졸브·정리 시간은 유지한다. PIE 사망 이벤트 시험에서 폭발 직후 몸통 선형 속도 `(-6.0,165.6,80.1)`cm/s와 회전 속도를 확인했다. 값은 관절·충돌·중력의 영향을 받은 측정 결과다. 공통 BPC 컴파일과 에셋 검증을 완료했다.

디졸브는 원본 `M_Robot` 및 워커 MI를 복제한 장갑형 전용 머티리얼을 사용한다. 기존 색상·노멀·ORM 설정을 보존하고 Masked Opacity Mask만 추가한다. 네 BP의 본체·외장·잔류 장갑 23개 슬롯씩과 테스트 맵의 소드 A/B 인스턴스를 교체했다. 기본형은 원본을 계속 사용한다. 무기 머티리얼은 교체하지 않으며 시체 제거 시 함께 정리된다. 앞서 떨어진 장갑 파편은 기존의 별도 5초 수명을 유지한다.

폭발 직후 `ScheduleCorpseDissolve`가 MeshComponent들을 한 번 순회하여 Custom Primitive Data 0번에 `현재 GameTime + 4`를 기록한다. 머티리얼 Time으로 1초 진행도를 계산하므로 BP Tick·반복 타이머·MID 생성이 필요 없다. 시작 시간 0은 살아 있는 상태이며 완전 표시한다. 원본 머티리얼에는 이 데이터 사용이 없다. 후속 기능이 Custom Primitive Data 0번을 사용할 경우 충돌을 검토해야 한다.

## 검증

- 네 BP와 BPC의 컴파일 상태 정상, 관련 BP/애니메이션/Niagara/DA 총 13개 에셋 검증 통과.
- 장갑 파괴 반응에서는 사망 제어가 시작되지 않고 Death 반응에서만 시작됨을 시험용 액터로 확인.
- PIE 시험용 액터에 사망 이벤트를 직접 전달하여 1.65초 뒤 물리 활성화, 각 관절의 서로 다른 위치·속도, 시체 수명을 확인했다. 예를 들어 폭발 약 0.85초 후 머리는 Z 약 586cm, 양팔은 Y 약 78/1154cm로 분리되었다.
- 메인 워커 메시의 삼각형이 지정한 절단 부위 경계를 가로지르지 않는 구조를 확인했다.
- 플레이어 공격으로 HP를 소진하는 전체 사망 경로와 최종 화면의 연출 품질은 별도 플레이 확인이 필요하다. 직접 이벤트 시험은 이 전체 경로를 검증하지 않는다.
- 시험용 BP와 배치 액터는 제거했다. C++ 빌드는 실행하지 않았다.
- 디졸브 추가 후 관련 8개 에셋 검증 통과. 에디터 시험 액터의 모든 본체/장갑 메시가 디졸브 파라미터 인덱스 0을 사용하는 것을 확인했다. PIE 사망 이벤트 시험에서 GameTime 1.4에 시작, 폭발 뒤 시작 시간 데이터 7.066668(약 1.6667초 + 4초)을 확인했고, 사망 후 7초 시점에 액터 제거도 확인했다. 최종 픽셀 디졸브 모양의 화면 검수는 별도다.
- 2026-11-03 디졸브 미표시 수정: 복사된 머티리얼의 `OpacityMask.UseConstant=True, Constant=1`이 연결된 디졸브 표현식을 무시하고 있었다. UE의 `ConnectMaterialProperty`는 표현식만 연결하므로 이 플래그를 명시적으로 False로 변경했다. CPD·타이밍·사망 BP는 유지했다. 실제 SceneCapture 렌더링에서 동일 시험 개체의 전경 픽셀이 초기 1,369 → 중간 1,061 → 완료 0으로 감소함을 확인했다. 수정 전에는 단계에 관계없이 1,369로 유지되어 실패를 재현했다. 머티리얼/MI 3개 검증 통과, 진단용 표현식·액터·캡처는 제거했다. 생성 스크립트에도 플래그 해제를 추가했다.

변경 전 네 BP 및 테스트 맵의 백업은 `Saved/CodexBackups/AndroidDeath_날짜/`에 있다.
