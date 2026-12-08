# 라이플 워커 연사 탄 수 설정

기준 `develop` / `88464ccc6`. 갱신 2026-12-08 KST. 미커밋 변경 포함.

요청 범위는 돌격소총 워커 공격 GA의 최소·최대 탄 수 설정과 기존 워커에서 해당 GA를 선택할 수 있게 하는 연결이다.

1. 에디터 빌드 후 `TerGA_AssaultRifleWalkerAttack`을 부모로 하는 GA BP를 만든다. 예시 경로는 `/Game/Ter/Enemy/Walker/AssaultRifleWalker/Blueprint/GA_AssaultRifleWalkerAttack`이다.
2. GA BP의 Class Defaults에서 **Combat → Burst**를 연다. 일반 사격은 **Minimum Shot Count / Maximum Shot Count**, 집중·필중 사격은 **Minimum Precision Shot Count / Maximum Precision Shot Count**로 조절한다. 두 범위의 기본값은 각각 3/3이며 같은 값이면 고정이다. 범위는 양 끝을 포함한다.
3. `/Game/Ter/Enemy/Walker/AssaultRifleWalker/Blueprint/BP_TerAssaultRifleWalker`의 Class Defaults에서 **Combat → Burst → Assault Rifle Attack Ability**에 GA BP를 할당한다. 캐릭터 BP의 부모는 `ATerAssaultRifleWalkerCharacter`다.
4. 일반 2/2, 집중·필중 4/4로 설정하고 각 유형이 지정한 탄 수로 끝나는지 확인한다. 집중·필중을 3/5로 바꿔 완료된 연사가 3~5발 사이인지 확인한다. 연사 중 피격 후 재개하거나 대기 중 사격권을 받아 집중·필중으로 전환하는 경우도 확인한다.

이번 작업에서 BP 에셋 생성과 할당은 수행하지 않았다. GA를 할당하지 않은 기존 워커는 기본 3발 공격을 사용한다.
