# 이벤트 스폰 후 플레이어 인식
기준 develop / e46736da36991de48f4b0ce981de42eac83eef10 · 2026-11-23 09:19 +09:00 · 미커밋 변경 포함

빌드 및 에디터 재시작 후 Dialogue Editor에서 Prologue_3_Ambush_SwordWalker.dialogue.json을 새로 읽고 Save + Compile 한다. 생성 대상은 /Game/Ter/Localization/Dialogue/Scripts/Prologue/PDA_TerDialogue_Prologue_3_Ambush_SwordWalker다. World.Spawn Action의 Role은 Wave1, Wait Policy는 Wait For Completion, Force Detect Player After Spawn은 켜짐으로 소스에 적용했다. 호스트의 Wave1에 SwordWalker 스포너를 연결한다. 트리거를 먼 거리에서 밟아 스폰 완료 후 워커가 플레이어를 향해 다가오는지 확인하고, 체크를 끈 다른 이벤트는 기존 인식 동작인지 확인한다.
