# 시네마틱 스킵 안내

develop / 241a274e4 · 2026-12-09 KST · 미커밋 변경 포함

`/Game/Ter/Cinematic/UI/WBP_CinematicText`의 부모는 `TerCinematicTextWidget`이다. `SkipKeyHint`에는 공용 키 힌트와 `IA_CinematicSkip`을 사용한다. 기존 `KeyHint` 이름도 지원한다. 스킵 가능한 시네마틱에서 F를 중간에 놓고 다시 끝까지 눌러 진행도 초기화와 스킵을 확인한다.

## 진행 바 표시 보완

2026-12-09 KST · develop / 241a274e4 · 미커밋 변경 포함

F를 누를 때 Ter.Cinematic.Debug 1의 Hold 값과 키 힌트의 진행 바가 같이 오르는지 확인한다.
