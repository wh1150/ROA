"""Crunch 점프 내려찍기 애니메이션(AS_Crunch_JumpSlam)을 다시 만든다.

사용법: 에디터 Output Log 하단 입력창을 Python으로 바꾸고 아래를 실행한다.
    py "C:/UE_Project/Ter/Tools/Animation/CrunchJumpSlam/rebuild_jumpslam.py"

아래 값만 바꾼 뒤 다시 실행하면 된다. AIR_FRAMES를 바꾸지 않으면 프레임 수가 유지되므로
AM_Crunch_JumpSlam의 세그먼트 Rate / Notify / 섹션 설정은 그대로 유지된다.
속도(상승·낙하·내려치기·내려찍은 뒤 유지 시간)는 여기서 바꾸지 말고 Montage 세그먼트 Play Rate로 조절한다.
"""
import importlib
import os
import sys

# ---- 조절 값 ----
HEIGHT = 500.0             # 최고점 높이(cm). Motion Warping은 수평 거리만 바꾸므로 이 높이가 그대로 쓰인다.
FORWARD = 300.0            # 타겟이 없을 때의 기본 전진 거리(cm). 타겟이 있으면 Motion Warping이 5~15m 거리로 맞춘다.
AIR_FRAMES = 35            # 발이 뜬 뒤(14) 착지까지의 프레임 수(30fps, Rate 1 기준). 바꾸면 Montage를 다시 맞춰야 한다.
APEX_RATIO = 0.58          # 체공 시간 중 상승 비율. 0.5보다 크면 천천히 올라가고 빠르게 떨어진다.
SLAM_FRAMES = 6            # 착지 직전 팔을 내려치는 프레임 수. 착지 프레임에 주먹이 땅에 닿는다.
SLAM_EASE = 2.0            # 내려치기 가속 정도. 1이면 일정한 속도, 클수록 끝에서 빠르게 내려친다.
BACK_DEG = 8.0             # 체공 중 상체를 뒤로 젖히는 각도
SLAM_BEND = 45.0           # 내려찍을 때 상체를 숙이는 각도
STANCE_HALF_WIDTH = 75.0   # 착지 시 발 사이 거리의 절반(cm)
ELBOW_Z = 44.0             # 내려찍을 때 팔꿈치 관절 높이(cm). 팔이 바닥에 떠 보이면 낮추고, 파묻히면 높인다.
KNUCKLE_Z = 5.0            # 내려찍을 때 주먹 관절 목표 높이(cm)
# 팔 타이밍 (AS 프레임). 0~ARMS_DROP_START: 상체만 숙이고 팔은 서 있을 때 모양 그대로.
# 웅크림이 끝나는 11프레임에서 밀어내기 시작, 15프레임에 발이 뜬다. Windup 세그먼트(0~11)의 Rate가 팔 내리는 속도에도 적용된다.
ARMS_DROP_START = 9        # 도약 직전 팔을 뒤로 빠르게 내리기 시작하는 프레임
ARMS_DROP_END = 11         # 팔을 다 내린 프레임
ARMS_UP_START = 17         # 발이 뜬 뒤 잠깐 쉬었다가 팔을 올리기 시작하는 프레임
ARMS_UP_END = 22           # 팔이 완전히 위로 올라가는 프레임 (처음에 빠르고 끝에서 감속)
BACKSWING_DEG = 20.0       # 내린 위팔을 수직 아래에서 뒤로 젖히는 각도. 주먹이 땅에 닿으면 자동으로 더 뒤로 젖힌다.
ELBOW_DOWN = 0.4           # 팔을 내렸을 때 팔꿈치를 펴는 정도(0=서 있을 때처럼 굽힘, 1=다 폄). 웅크릴 때 주먹이 땅에 닿지 않게 한다.

ASSET = "AS_Crunch_JumpSlam"
EXPECTED_FRAMES = 103      # Montage가 기대하는 길이. 다르면 Montage 세그먼트를 다시 맞춰야 한다.

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import bake
import jumpslam
importlib.reload(bake)
importlib.reload(jumpslam)

import unreal

T_LIFT = 14
# 체공 프레임에 맞춰 공중 자세(Jump_Apex) 재생 속도를 정한다. 착지 직전 동작(PreLand 5) + 착지 흡수(2)가 뒤에 붙는다.
apex_frames = AIR_FRAMES - 7
# 하체/타이밍 바탕: 서 있는 Idle_Combat → 도약 직전(11)까지 서서히 웅크림 → 도약 → 체공 → 착지 흡수 → 착지 후 0.3초 정지.
seg = bake.bake(ASSET, [
    {"anim": "Idle_Combat", "start": 0.0, "end": 0.0, "hold": {"at": 0.0, "extra": 11 / 30}},
    {"anim": "Jump_Start", "start": 0.0, "end": 1 / 30, "hold": {"at": 1 / 30, "extra": 0.35}, "blend_frames": 11},
    {"anim": "Jump_Start", "start": 1 / 30, "end": 7 / 30, "blend_frames": 1},
    {"anim": "Jump_Apex", "start": 0.0, "end": 10 / 30, "rate": (10 / 30) / (apex_frames / 30), "blend_frames": 1},
    {"anim": "Jump_PreLand", "start": 0.0, "end": 5 / 30, "blend_frames": 1},
    {"anim": "Jump_Land", "start": 0.0, "end": 6 / 30, "rate": 3.0, "blend_frames": 1},
    {"anim": "Jump_Land", "start": 6 / 30, "end": 1.7, "blend_frames": 0, "hold": {"at": 6 / 30, "extra": 0.3}},
], True)["segments"]

# 몸이 땅에 닿는 프레임 = 착지 흡수가 가장 깊은 프레임 = 주먹이 땅을 치는 프레임.
impact = int(round(seg[6]["start_s"] * 30))
apex = T_LIFT + int(round((impact - T_LIFT) * APEX_RATIO))
result = jumpslam.build(
    ASSET, height=HEIGHT, forward=FORWARD, back_deg=BACK_DEG, slam_bend=SLAM_BEND,
    stance_half_width=STANCE_HALF_WIDTH, elbow_z=ELBOW_Z, knuckle_z=KNUCKLE_Z,
    arms_drop_start=ARMS_DROP_START, arms_drop_end=ARMS_DROP_END, arms_up_start=ARMS_UP_START, arms_up_end=ARMS_UP_END,
    backswing_deg=BACKSWING_DEG, elbow_down=ELBOW_DOWN,
    t_lift=T_LIFT, t_apex=apex, t_fall=apex + 1, t_land=impact, f_over=apex, f_impact=impact,
    arms_down_start=impact - SLAM_FRAMES, slam_ease=SLAM_EASE, legs_blend_start=impact - SLAM_FRAMES, slam_hold=9)
result.update({"apex_frame": apex, "impact_frame": impact})
unreal.log("[CrunchJumpSlam] rebuilt: {}".format(result))
if result["frames"] != EXPECTED_FRAMES:
    unreal.log_warning("[CrunchJumpSlam] frame count {} != {}: AM_Crunch_JumpSlam segments need to be re-aligned."
                       .format(result["frames"], EXPECTED_FRAMES))
