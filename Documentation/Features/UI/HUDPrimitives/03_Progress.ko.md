# 진행 현황
기준 develop / 36ea4015bf61a184251668478a2fda10abf7b845. 2026-11-18 KST. 미커밋 새 에셋/문서 포함.

## 완료
1개 master/10개 shape mode, 픽셀 크기·색·호·대시·회전·후광 파라미터.
46개 MI Image 레이어의 reference WBP, LOADING TextBlock, 기본 프리셋17개. 원본 공유 UI 변경 없음.
마스터/MI/WBP 저장. WBP BP 재컴파일 success/error_count=0.

## 검증
실제 shader statistics PS251/VS47, pixel texture samples0. 실제 에디터 material node 연결과 opacity mask 확인.
여러 MI의 Shape/Color/LayerSize 등 override 재조회.
디자이너 캡처에서 네이비 배경·그리드·핑크 라벨·링/틱/표식 시각 확인. 캡처에는 디자이너 점선 외곽선도 포함됨.

## 미검증/제한
PIE/패키지/다른 화면비, 실제 CPU/GPU 시간은 미검증. 기존 로딩률과 데이터 바인딩하지 않은 독립 visual reference.
Material/WBP authoring만 수행했으므로 C++ 빌드 없음.
LayerSize와 Image size는 자동 동기화하지 않으며 수동 일치 필요. Time 위상은 재진입 때 초기화되지 않음.

## 다음
사용자가 WBP를 열어 각 Image MI와 파라미터를 편집한다. 실제 화면에 연결하려면 해당 화면의 Overlay에 reference를 배치하고 필요한 데이터 연결만 추가한다. 기존 시스템에 대한 임의 자동 연결은 하지 않는다.
