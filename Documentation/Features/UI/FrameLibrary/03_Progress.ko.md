# UI 프레임 라이브러리 진행 현황

2026-11-13 KST, `develop` / `c35e48fa9`와 미커밋 변경 기준.

## 최신 후속 · 모듈 엔트리 크기

- 원인 확인. 제목 배경은 40 높이의 SizeBox에 Panel_Angled를 표시한다. 아이콘 Brush는 32×32이며 기존 Overlay 슬롯은 Fill/Fill이었다.
- 반영. 열린 `WBP_ModuleEntry`의 SocketIcon 슬롯을 Center/Center로 변경했다. 메모리 속성 재조회와 ModuleInfo Designer 표시를 확인했다.
- 남은 단계. 해당 위젯에 선행 미저장 편집이 있어 디스크에는 저장하지 않았다. 사용자가 기존 편집과 함께 저장한다. 실제 PIE의 아이콘 크기 및 해상도별 렌더링은 미검증이다.

## 후속 수정 · 비율 보정 및 흰색 정규화

- 완료. 공용 부모와 14개 인스턴스를 저장했다. 패널·타일·바의 보호 영역을 설정하고 Grid와 Cross는 비율 맞춤을 사용한다. 기본 RGB는 모두 흰색이며 각 레이어의 기존 알파는 유지했다.
- 확인. 수정된 15개 에셋 검증 VALID, 오류·경고 0. 머티리얼 통계에서 픽셀 텍스처 샘플은 1개다. 기존 ModuleInfo Designer에서 흰색 프레임 표시를 확인했다.
- 미검증. 전체 14종의 다양한 크기에서의 시각 비교와 PIE는 미실행이다.
- 근거. `Saved/UIFrameLibrary/FixedSizingVerification.json`과 `Saved/UIFrameLibrary/BeforeFixedSizing`.

## 최초 제작

- 완료. 패널 5종, 소형 프레임 4종, 바 5종의 마스크와 인스턴스, 공통 부모를 제작하고 저장했다. 새 에셋은 총 29개다.
- 확인. 데이터 검증은 29개 모두 VALID, 오류·경고 0. 부모의 UI 도메인·블렌드 모드와 14개의 대응 마스크 및 색상·투명도 파라미터를 확인했다. 머티리얼 통계의 픽셀 텍스처 샘플은 1개다.
- 확인. 생성된 14종 비교 이미지의 배치와 실루엣을 레퍼런스와 비교했다. 해당 이미지는 마스크 원본을 합성한 미리보기다.
- 범위. 기존 화면에 일괄 교체를 적용하는 작업은 포함되지 않았다. 사용자는 WBP 디자이너에서 원하는 프레임을 적용한다.
- 미검증. WBP 뷰포트와 실제 게임에서의 합성 결과 및 다양한 화면 비율은 미확인이다. 이번 작업에서 C++ 빌드·PIE는 실행하지 않았다.
- 근거. `Saved/UIFrameLibrary/FrameContactSheet.png`, `Saved/UIFrameLibrary/Verification.json`.
