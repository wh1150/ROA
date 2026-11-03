# Crunch 인트로 진행도

- 구현 완료. 다이얼로그, 시퀀스와 LevelStart_Montage, 전투 보류, 타이틀, 보스 제외 탈색, 검정 페이드 복귀.
- 빌드 성공. UE 5.8 TerGameEditor Win64 Development.
- HUDTest PIE 검증. 실제 Crunch AI의 StartCombat을 호출해 몽타주·시네 카메라·타이틀·스텐실이 활성화되고 전투 대상이 비어 있음을 확인했다. 플레이어 카메라 복귀와 타이틀·스텐실 정리 이후 전투 대상이 설정되고 공격 몽타주가 재생됐다.
- 남은 확인. 실제 화면에서 타이틀 구도, 페이드와 탈색 픽셀 경계를 시각적으로 조율한다. 네트워크 시네마틱 동기화와 패키징 동작은 검증 범위에 포함하지 않았다.
Auto4의 카메라 키를 복구하고 Decode Progress 트랙을 저장했다. Sequencer 스크럽에서 6·12·19프레임의 문자열을 검증했다. 복구본의 PIE 구도는 시각 확인 대기 중이다.
후속 변경. 시퀀스 Playback Range를 복귀 기준으로 사용하며 Fade 및 Intro Desaturation 트랙으로 연출을 저작한다. 기존 몽타주 종료 기반 PIE 결과와 구분한다.
