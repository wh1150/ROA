# 터널 라인/링 두께 분리
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 사용자 미커밋 변경 포함.

/Game/Ter/UI/Style/Materials/Instances/Skill/MI_UI_TunnelPerspective에서 별도 조절:
- Lines > LineWidth: 깊이 방향으로 뻗는 라인의 두께.
- Rings > RingWidth: 동심원 링의 두께. 0이면 숨김. 음수면 기존 호환 동작으로 LineWidth를 따른다.
현재 두 값은 기존 LineWidth 값인0.015로 연결해 분리 직후의 외형을 유지했다. 링만 얇게 하려면 RingWidth만 낮춘다. 원근/시점/모양/색/등장 연출 변경 없음. 두께는 기존 터널 표면 좌표 기준이며 화면 픽셀 고정 두께가 아니다.
원본 M_UI_TunnelPerspective의 링 폭 입력만 추가했다. 다른 MI는 기본 RingWidth=-1이므로 기존 LineWidth 공유 동작 유지. 새 머티리얼 생성/부모 교체, C++/BP/View Binding 변경 없음.
에디터에서 머티리얼 재컴파일과 대상 MI 저장/값 재조회 완료. PIE/시각 결과는 미실행. MI에서 RingWidth만 바꿔 링만 변하는지, LineWidth만 바꿔 라인만 변하는지 확인한다.
