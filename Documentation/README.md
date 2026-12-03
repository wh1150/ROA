# Ter 프로젝트 문서

기능별 문서는 `Features`, 공통 기반은 `Core`, 성능 개선 기록은 `Optimization`에서 관리한다. 각 문서의 기준일과 구현·기획 구분을 확인한다. 이번 폴더 정리는 구현 상태 전체를 재검증한 작업이 아니다.

## 전투

- [전투 시스템 개요와 문서 목록](Features/Combat/README.md)
- [공격 데이터·실행 상태 구조](Features/Combat/Attack/AttackStructRefactor.ko.md)
- [콤보·차지 사용 안내](Features/Combat/Attack/Combo_And_Charge_Guide.ko.md)
- [가드](Features/Combat/Guard/Guard.ko.md)
- [피격 모션 경직 조기 해제 (EndHitReaction)](Features/Combat/HitReaction/HitReaction.ko.md)
- [버스트 슬롯 강화 모듈](Features/Combat/BurstUpgradeModule/BurstSlotUpgradeModule.ko.md)
- [협공 시스템](Features/Combat/CooperativeAttack/CooperativeAttack.ko.md)
- [협공 애니메이션 제작](Features/Combat/CooperativeAttack/CooperativeAttackAnimation.ko.md)
- [협공 비트 모델](Features/Combat/CooperativeAttack/CoopBitsModel.ko.md)
- [검기 사용 안내](Features/Combat/SwordWave/SwordWave.ko.md)

## 애니메이션

- [플레이어 애니메이션 제작 가이드](Features/Animation/PlayerAnimationGuide.ko.md)
- [리타깃 에디터 설정](Features/Animation/Retargeting/Retargeting_Editor_Guide.md)
- [IK Retargeter 기능](Features/Animation/Retargeting/IK_Retargeter_Features.md)
- [양손검 리타깃 문제 해결 기록](Features/Animation/Retargeting/Sword_Retargeting_Notes_Draft.md)
- [SchoolGirl 라이브 리타깃](Features/Animation/Retargeting/Live_Retarget_SchoolGirl.ko.md)
- [SchoolGirl 라이브 리타깃 문제 해결](Features/Animation/Retargeting/Live_Retarget_SchoolGirl_Troubleshooting.ko.md)
- [GASP 여성형 포즈](Features/Animation/MotionMatching/GASP_FemininePoseGuide.md)
- [GASP 모션 매칭·이동 속도](Features/Animation/MotionMatching/GASP_MotionMatching_RunSpeed.ko.md)
- [시선 처리](Features/Animation/LookAt/README.md)
- [캐릭터 벽 관통 보정](Features/Animation/WallCorrection/Character_Wall_Correction.ko.md)
- [날개 Actor 전환 (빌드·PIE 검증 대기)](Features/Character/Wing/WingActorMigration.ko.md)
- [뮤리엘 날개 상태 제어·BP 수정·외부 요청](Features/Character/Wing/WingStateControl.ko.md)
- [날개 태그 기반 상태 머신 (설계 초안)](Features/Character/Wing/WingTagStateMachine.ko.md)

## 이펙트·카메라

- [공격·피격 VFX 프로필 관리](Features/VFX/HitProfiles.ko.md)
- [공격 VFX DA·스크래치 설정](Features/Combat/Attack/HitVFXProfiles.ko.md)
- [Ribbon 무기 트레일 제작·점검 가이드](Features/VFX/WeaponTrail/RibbonVFXGuide.ko.md)
- [검흔 시스템](Features/VFX/WeaponScar/WeaponScar.md)
- [플레이어 잔상 시스템 사용 안내](Features/VFX/Afterimage/Afterimage.ko.md)
- [몬스터 검흔 머티리얼 테스트](Features/VFX/WeaponScar/MonsterScarDecal.md)
- [화면 연출 파이프라인 (ScreenEffect)](Features/Camera/ScreenEffect/ScreenEffectPipeline.ko.md)
- [화면 디스토션 Notify](Features/Camera/CameraDistortionNotify.ko.md) (R7 이후 사용 중지, 화면 연출 파이프라인의 `Player.Attack.Emphasis` 엔트리로 대체)

## 스킬

- [스킬 시스템과 스킬 UI](Features/Skill/SkillSystem.ko.md)

## 기존 문서

- [공통 시간·슬로모션·히트스톱 (Time Control Subsystem)](Core/TimeControl/TimeControlSubsystem.ko.md)
- [Game Feature 개발 기준](GameFeatures.md)
- [Experience 로딩·PSO·텍스처](Core/PSO/ExperienceLoading_PSO_Texture.md)
- [대화 시스템](Features/Dialogue/README.md)
- [스게봇 폴더 구성](Features/SugetFolderStructure.ko.md)
- [스게봇 StateTree](Features/SugetStateTree.md)
- [스게봇 페인트](Features/SugetBodyPaint.md)
- [스게봇 Experience 프리로드](Features/SugetExperiencePreload.md)
- [맵 생성](Features/Map/MapGenerator.md)

캐릭터 세부 작업은 `Features/Character`, UI는 `Features/UI`, 편집 도구는 `Features/Tools`, 성능 개선 기록은 `Optimization`에 기존 구조대로 남아 있다.

## 문서 관리

- 기능 문서는 역할, 실행 흐름, 설정 방법, 관련 코드·에셋, 제약·확인 방법을 중심으로 작성한다.
- 이전 구현 문서는 해당 기능의 `Archive`에 보관하고, 문서 상단에 현재 문서 링크를 표시한다.
- 이미지와 다이어그램 생성 스크립트는 해당 기능의 `images` 아래에 둔다. 링크는 문서 기준 상대 경로를 사용한다.
- 기존 `docs`의 문서·이미지를 유지하면서 이 폴더에 기능별 정리본을 복사했다. `docs/.obsidian`과 기존 문서 경로도 그대로 유지한다.
