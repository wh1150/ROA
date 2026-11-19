# AI 인수인계
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 갱신 2026-11-19 KST. 사용자 미커밋 변경 포함.

요청 범위: 현재 스킬 배경 터널 머티리얼의 라인/링 두께 분리. 실제 WBP_SkillScreen.Background_Grid 참조로 대상 MI/원본 확인.
M_UI_TunnelPerspective Custom_0은 기존 w=LineWidth/2를 lineMask,ringMask 양쪽에 사용했다. RingWidth scalar(Rings 그룹, default -1)와 custom input을 추가. ringW=max(RingWidth<0?LineWidth:RingWidth,0)/2를 wZ와 ringMask 면적보정에 함께 적용. lineMask와 원근/ray/AA/색/시간연출 식은 보존했다.
대상 MI에 RingWidth=현재 LineWidth0.015 override를 설정. 다른 MI나 runtime LineWidth 사용자는 default -1 fallback으로 동작 보존. 명시적 RingWidth0도 링을 숨기게 되어 zero를 fallback sentinel로 사용하지 않음. shared master 수정은 이 요청의 직접 대상이고 기존 기본동작을 바꾸지 않음.
에디터 Python으로 custom.inputs 기존 구조를 유지한 채 append 후 새scalar연결. 셰이더 재컴파일/저장. 기존/현재 shader는 Tunnel_before.hlsl/Tunnel.hlsl 기록. 향후 전체 재생성에 사용하지 말고 현재 graph와 비교 필요.
추가 Tick/MID/runtime setter 없음. 새 width는 상수 파라미터. 성능 측정 미실행. 실제 MI 두값 재조회/머티리얼 shader stats 확인. PIE는 미실행.
