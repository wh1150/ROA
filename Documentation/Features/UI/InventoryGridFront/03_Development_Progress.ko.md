# Grid Front 점 패턴 진행도

## 2026-10-13

- 요구: 기존 N칸 간격 십자가에 더해 가로·세로 N칸 간격 점 추가.
- M_InventoryGridFront와 MF_InventoryGridFront의 실제 노드·연결 확인.
- 요청 머티리얼의 편집 상태를 저장한 뒤 원본 백업.
- 점 간격·반지름·밝기 파라미터와 원형 점 마스크 추가.
- 기존 UV·GridScale·Color·Opacity 경로 공유, 기존 십자가 유지.
- CustomInput Python 구조체 생성에서 인자 생성자가 지원되지 않아
  기본 생성 후 input_name 속성을 지정하는 방식으로 마무리했다.
- recompile_material 및 save_loaded_asset 성공, PS 105 / VS 47 확인.
- 에디터 미리보기에서 기존 격자와 추가 점 패턴 확인.
- 미리보기 증거: Saved/Screenshots/MCP_20261013_145919.png.

완료: 머티리얼 편집·컴파일·저장·미리보기, 문서 3종.
미검증: PIE 실제 인벤토리의 해상도·Retainer·Designer 축소 배율별 시각 비교.

### 추가 요청 — 점 전용 색상

DotColor를 02 Dots 그룹에 추가했다. 격자·십자가와 점을 각각 RGB로 만든 뒤 Max로 결합한다.
기존 점 기본 색상을 유지하고 DotBrightness의 설명을 DotColor 기준으로 수정했다.
색상 분리 전 머티리얼은 같은 백업 폴더의 before-DotColor 파일로 보관했다.
