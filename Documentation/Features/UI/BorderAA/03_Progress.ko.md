# Border AA 진행도

- [x] 현재 머테리얼·MI·Designer 변환·Brush 설정 읽기 검증.
- [x] 기존 마스터 백업: Saved/TEST_M_UI_Border_AA_before_shear.uasset.
- [x] 쉬어용 M_UI_Border_AA_Shear / MI_UI_Border_AA_Shear 생성·저장.
- [x] 일반 마스터는 기존 coverage 수식으로 복원. 기존 MI 연결 유지.
- [x] 두 머테리얼의 컴파일 통계 확인 및 쉬어 MI 부모 연결 검증.
- [x] 생성 Python 문법 및 diff whitespace 검사.
- [x] TEST_BorderAACoverage.py: 0/3/5/15/30/45도, 726개 경계 표본의
  4096단계 적분 참조 비교 통과. 새 수식 최대 오차 7.17e-9.
- [x] 0.1/0.5/1/2/4픽셀 폭의 적분 면적 보존 수치 검사.
- [ ] 사용자 Designer 확대/축소·움직임에서 원본/쉬어용 시각 비교.
- [ ] 대표 화면의 GPU 시간 측정. 현재 명령 수 외 성능 향상·저하는 확정하지 않음.

C++ 변경이 없어 DLL 빌드는 실행하지 않았다. BP 레이아웃 및 사용자가 편집 중인
PlayerStateWidget의 Brush는 수정하지 않았다.

## 동일 증상 재보고 후

- [x] 세 막대의 실제 쉬어 MI 적용 확인.
- [x] Slate 정점 생성의 변환 후 RoundToFloat 및 UWidget PixelSnapping 상속 경로 추적.
- [x] 세 Image만 Inherit → Disabled 변경. BP 컴파일 오류 0, 저장 완료.
- [x] 실제 Designer 전후 캡처: MCP/capture_widget_designer_result_20261024_145835_790.png /
  capture_widget_designer_result_20261024_150000_128.png.
- [x] TEST_BorderPixelSnapping.py로 동일 캡처의 첫 막대 중심선 변화 비교.
  이는 640×360 캡처의 제한적 진단이며 게임 전체 품질 지표가 아니다.
- [ ] 사용자 실제 게임 해상도·여러 Designer 줌·움직임 조건 재확인.

백업: Saved/TEST_PlayerState_before_PixelSnapping.uasset. 다른 사용자 BP 변경은 유지했다.
