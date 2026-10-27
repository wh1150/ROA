# 설계

요구: MI_Transition_Triangle 계열 삼각형 마스크를 이용한 포스트 프로세스 왜곡. 생성 완료는 중앙→바깥 Progress 0→1, 파괴는 1→0. 경계에 강한 왜곡, 중심부 제거 및 측면 증가, 완료 후 페이드.

기존 플러그인 M_Transition_Triangle을 프로젝트 전용 M_TerShield_TransitionPP로 복제한다. 기존 MF_TriangleGrid/CorrectAspectRatio/ApplyInvert와 방사형 셀 순서 마스크를 재사용한다. 색상 덮기 대신 PostProcessInput0 UV를 경계 법선 방향으로 오프셋한다. ScreenPosition ViewportUV와 SceneTexture 버퍼 UV 변환을 구분하고 ClampSceneTextureUV로 화면 가장자리 밖 샘플을 막는다.

UTerPlayerShieldVFXComponent의 기존 GAS RegenerativeArmor 변경 델리게이트를 사용한다. 양수→0은 파괴, 파괴 대기 상태에서 MaxRegenerativeArmor 도달은 생성 완료다. 초기화는 대기 상태를 끄므로 초기 스냅샷으로 연출되지 않는다. 기존 Niagara Restore도 최대치 도달에 맞춘다.

UTerCameraModifier_ShieldTransition이 소유 카메라의 최종 뷰에 합성한다. BP에 MI·정/역방향 시간·페이드 시간을 노출한다. 새 위젯·레이아웃은 없다. 전환 중 반대 이벤트는 현재 Progress에서 반전한다. 종료 시 카메라 modifier와 MID 참조를 해제하고 ASC 해제/EndPlay 시에도 정리한다.

Runtime MID 파라미터는 시작/반전 때만 설정한다. 셰이더 Time(ignore_pause=false)이 진행·페이드를 계산하고 C++ 월드 시간이 수명만 확인한다. 매 프레임 setter·문자열 생성·임시 수집을 추가하지 않는다. 실제 CPU/GPU 개선 수치는 측정하지 않았다.

완료된 modifier는 GC 전 WeakObjectPtr가 유효할 수 있다. 이벤트 시작 때 카메라 FindCameraModifierByClass로 실제 등록 여부를 조회하고, 제거된 인스턴스를 재사용하지 않는다.

기본 MI 튜닝: DistortionPixels 28 / Smoothness 0.12 / FilledDistortion 0.3. 카메라가 정지된 pause 직후에는 이전 캐시 화면이 남을 수 있으므로 시각 검증은 월드가 진행되는 상태에서 수행한다.

색상은 Custom 출력에 TintColor와 TintStrength를 추가해 가산한다. tintMask=saturate(boundary+Mask*FilledDistortion)*vignette*saturate(Fade). 추가 텍스처 샘플·C++ setter·Tick은 없다. 기존 입력 연결 9개를 보존하고 색상 입력 2개만 추가했다.
