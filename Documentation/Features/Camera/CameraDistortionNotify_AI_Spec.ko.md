# 공통 카메라 왜곡 설계

요구: 동일한 몽타주 개별 설정 제거, BP/데이터 에셋에서 공통 외형 편집, 기본 머티리얼 소프트 참조.
Content/Ter의 해당 Notify 참조 몽타주 6개를 Unreal AnimationLibrary로 읽어 전체 속성 일치 확인 후 이관.

FTerCameraDistortionSettings는 UTerCameraEffectSet.Distortion에 저장한다.
Notify → ATerPlayerCameraManager.PlayCameraDistortion → 기존 EffectModifier 실행 경로를 유지한다.
기존 데이터 에셋은 Experience에서 로드하며 Material은 카메라 BeginPlay에서 비동기 선로딩한다.
카메라가 StreamableHandle을 소유하고 EndPlay에서 해제한다. Notify에서 로드/캐시/수집하지 않는다.
로드 완료 전 요청은 왜곡을 생략하며 색수차는 별도 설정대로 실행한다.
기존 Duration/커브/재요청/차단 의미는 유지한다. UI 레이아웃·메시지 구조는 변경하지 않는다.

마이그레이션 전 백업: Saved/Backups/SharedCameraDistortion.
기존 값 증거: Saved/CameraDistortionNotifyAudit.json.
