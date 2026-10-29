# 공격 화면 디스토션 Notify

몽타주의 `Ter Camera Distortion` Notify는 발동 시점만 지정한다.
공통 설정은 `/Game/Ter/Camera/DA_Player_CameraEffect` → Effects → Distortion에서 편집한다.

- Material: Post Process 머티리얼/MI 소프트 참조. 기본 경로는 M_AttackDistortion.
- Duration / Strength / Strength Curve: 실제 초 단위 시간, 강도, X=진행도 0~1·Y=강도 배율.
- Strength Parameter Name: 머티리얼 Scalar 이름(기본 DistortionStrength).
- Chromatic Aberration: 사용 여부, 강도(0~5), 독립 지속 시간과 커브.

기존 6개 Notify의 동일한 값(왜곡 .5초/1, 색수차 .75초/1 및 기존 커브)을 공통 설정으로 이관했다.
버스트뿐 아니라 AM_Charged_Strong_Slash도 같은 설정을 사용한다. 개별 Notify의 외형 속성은 제거했다.

카메라 BeginPlay에서 Material을 비동기 요청하고 카메라 수명 동안 로드 핸들을 유지한다.
EndPlay에서 해제하며 발동 순간 동기 로딩은 없다. 로드 완료 전 발동하면 왜곡만 생략한다.
런타임에서 Material 경로를 바꾸는 용도는 지원하지 않는다. 에셋 편집 후 새 플레이에서 확인한다.

최종 왜곡 강도는 Strength × max(0, 커브 값)이다. 커브 미지정 시 일정한 강도를 사용한다.
새 요청은 기존 왜곡을 교체하며, 시네마틱 차단 시 종료된다. 메시지 라우터가 아닌 Notify 직접 호출이다.

M_AttackDistortion의 UVAmplitude, WaveFrequency, WaveCycles는 MI에서 조절할 수 있다.
DistortionProgress에는 실제 시간 기준 진행도 0~1이 전달된다.
