# 수겟 홀로그램·부유 추진광 진행 현황

기준: `develop` / `2a037b911`의 미커밋 작업 트리, 2026-11-09 (KST).

- 완료: `M_SugetHoloSocket`, `NS_SugetHoloSocket`, `NS_SugetHoverBoost` 저장. 추진광 머티리얼에 Niagara Mesh Renderer 사용 플래그를 적용했다.
- 완료: `BP_SugetBot_Renew`에 소켓 연결 다섯 개와 귀·꼬리 머티리얼 오버라이드를 저장했다. 사용자 요청으로 변경한 범위는 이 BP와 홀로그램·추진광 에셋이다.
- 확인: 소켓 존재와 BeginPlay 연결, 시스템 참조, 머티리얼 슬롯, 저장된 BP 에셋 의존성, BP 컴파일 오류 없음, Niagara 시스템 컴파일 로그.
- 보정 완료: `_EmoRig/SKM_Suget`의 `Body` 본에 하부 LED 표면을 기준으로 부스트 메시 소켓 두 개를 만들고 `BP_SugetBot_Renew`의 추진 Niagara를 다시 연결했다. 저장 후 메시 소유권, 부모 본, 좌우 상대 위치와 실행 연결을 재확인했다.
- 본 추가 완료: Blender 및 FBX 사본을 `SourceArt/SugetBoostRig`에 저장했다. FBX를 Blender에서 읽어 두 본과 부모를 확인했다. Unreal 메시와 스켈레톤에 두 본을 추가해 저장했다. 기존 24개 본의 부모와 레퍼런스 포즈, 머티리얼 슬롯과 Physics Asset 참조, 새 본의 소켓 연결을 확인했다.
- 세션 상태: 스켈레톤 갱신 후 `A_Suget_CatIdle`이 미저장 상태로 표시된다. 강제 재로드가 자동 승인 검토에서 차단되어 애니메이션 저장이나 재로드 없이 에디터를 열어뒀다.
- 추진광 보정 완료: `L_HUDTest` PIE에서 두 Niagara 컴포넌트와 각 소켓의 월드 위치 차이가 0임을 확인했다. 사용자가 승인한 뒤 PIE를 종료했고, 그 에디터에서 `NS_SugetHoverBoost`의 렌더러 피벗 두 개를 저장했다. 새 피벗의 시작점은 소켓 로컬 원점으로 계산된다. 수정 후 시각 결과는 사용자 확인이 남아 있다.
- 몸체 겹침 보정 완료: 기준 포즈의 몸체·LED 삼각형을 대상으로 추진광 시작부 너비를 샘플링해 교차 거리를 확인했다. 두 카드의 시작점을 분사 방향으로 1.1cm 이동했고 에셋 저장 및 피벗 값 `+10.6cm`를 확인했다.
- FBX 재임포트 완료: `SKM_Suget_BoostParented.fbx`를 기존 `_EmoRig/SKM_Suget`에 실제 임포트하고 메시·스켈레톤을 저장했다. 총 28개 본, `Body → plug_bot_L/R → FX_Boost_*_Socket`, BP의 Niagara 연결과 `A_Suget_CatIdle`의 동일 스켈레톤 참조를 확인했다. 임포트 후 `A_Suget_CatIdle`은 에디터에서 미저장 상태다. 재임포트 전 메시와 스켈레톤 백업은 `Saved/SugetBoostPortBackup/20261109_111847`에 있다.
- 사용자 확인: BP가 사용되는 레벨에서 Play하고 귀·꼬리 발광의 추적, 두 플룸의 방향, 굴절과 밝기를 확인한다.
- 미검증: PIE 시각 결과, 패키징 및 GPU 비용 측정.
