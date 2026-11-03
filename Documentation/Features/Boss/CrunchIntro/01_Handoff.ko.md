# Crunch 인트로 인수인계

1. `BP_BossCrunch → Components → CrunchIntro`에서 `Intro Dialogue`, `Intro Sequence`, `Intro Montage`, `Desaturation Material`, `Return Fade Duration`을 조정한다. Return Fade Duration은 복귀 후 페이드 인 시간(초)이다.
2. Ter Dialogue Editor에서 `CrunchStartCombat`을 열면 `CinematicOnly` 그래프의 Action이 `Ter.Dialogue.Action.PlayBossIntro`를 요청한다. 수정 후 Save + Compile을 실행한다.
3. `LS_Crunch_CombatStart`의 Camera Cuts와 카메라 Transform 키를 편집한다. 런타임 원점은 Crunch 위치와 Yaw다. `CRUNCH Title → Transform`에서 타이틀의 위치와 가로 스케일 키를 조절한다. 보스 모션은 컴포넌트에서 몽타주로 재생한다.
4. `M_CrunchIntroDesaturation`은 포스트 프로세스에서 화면을 회색으로 만들고, 현재 화면에서 보이는 보스 메시 픽셀의 색상을 유지한다. BossStencil은 런타임에 자동 지정한다.
5. HUDTest에서 새 PIE를 열고 Crunch가 플레이어와 교전하게 한다. 몽타주 동안 공격이 나오지 않고 플레이어 시점으로 복귀한 뒤 공격이 시작되는지 확인한다.
`CRUNCH Title → Decode Progress`의 0과 1 키를 옮겨 복호화 타이밍을 조절한다. 타이틀 문구와 셔플 문자는 타이틀 스폰 템플릿의 Crunch Title 설정에서 변경한다.
Playback Range 끝에서 플레이어 카메라로 복귀한다. Fade 트랙으로 마지막 컷이 검게 덮이는 시점을 편집하고, Intro Desaturation → Blend Weight에서 월드 탈색 강도를 조절한다.
