# Parry residual flow / 2026-10-23

## Authored direction
The previous pair of symmetric side emitters produced two continuous-looking jets. They are disabled, retained inside each Niagara system for recovery.
Residual particles now originate near the contact point. A local static vector field applies a force around an approximate torso region; it does not set particle positions or lock them onto a spline. Initial velocity remains an impact impulse, drag removes energy, and low-amplitude curl breaks up the wake.
This is an authored body-avoidance impression, not skeletal-mesh collision or runtime body tracking.

## Editable controls
- Normal: NS_TerParry / 09_CurlingEmbers. 22 particles; lifetime 0.24-0.48 s; initial speed 230-560 cm/s; cone angle 68 degrees.
- Perfect: NS_TerPerfectParry / 13_CurlingEmbers. 72 particles; lifetime 0.36-0.80 s; initial speed 260-760 cm/s; cone angle 76 degrees.
- Sample Vector Field / VectorField / Field: VF_TerParry_Wake.
- Sample Vector Field / FieldTranslate, FieldScale: place and size the approximate torso/wake region in effect-local space (+Y is rearward with current weapon rotation offset).
- Apply Vector Field / Vector Field Intensity as Force: 550 normal, 750 perfect. Reduced from 1800/2200 so the field only bends the broad initial scatter. Velocity intensity is 0; no velocity locking.
- Drag / Drag: 2.2 normal, 1.8 perfect. Raise for faster energy loss.
- RandomRangeFloat under Add Velocity: initial speed range.
- RandomRangeVector under SystemLocation001: contact-volume scatter from (-30,-10,-16) to (34,10,22) cm, not two side sources.
- Color / Color from Curve: existing colour/alpha curves retained.
- FloatFromCurve001 under Curl Noise Force: existing turbulence curve, scaled to 0.24 normal / 0.28 perfect; noise frequency 0.018 for broader bends.
- Contact sparks remain separate from the rearward residual flow. Perfect NE_Stab_Sparks remains Self / Once.

## Perfect impact spark revision
- Restored 02_ShortGlint as the perfect-only thin horizontal flash. Disabled 07_CurvedMetalStreaks and 10_DigitalCrossline remain in the system for recovery.
- 03_MetalSparks: 22 particles, lifetime 0.065-0.17 s, random sprite size (0.65,9) to (1.65,34) cm, speed 300-820 cm/s, drag 5.
- 04_FineSparks: 30 particles, lifetime 0.11-0.30 s, random sprite size (0.35,3) to (0.95,16) cm, speed 220-760 cm/s, drag 3.5.
- The previous sprite lengths were 84-224 cm and 42-147 cm respectively; shortening these removes long streaks even after the dedicated beam layers are disabled.
- Existing Color from Curve RGBA and dynamic material parameters remain editable. Contact flash, refraction and smoke ring are retained.

## Vector field source
Source/VF_TerParry_Wake.fga is included for manual reimport. Imported grid: 24 x 40 x 12; local bounds (-130,-45,-90) to (130,320,90), in cm. The main lateral force is concentrated before the approximate torso center (Y about 70 cm); the wake contains weak, spatially varying bends. CPU access is enabled on the field asset.

## References and interpretation
- Sekiro demonstration supplied by user: https://www.youtube.com/watch?v=MDWHJ9T-H08 . This is Malevolence mod footage; do not treat its additional flames or supernatural attacks as proof of vanilla parry construction.
- Nier Counter demonstration: https://www.youtube.com/watch?v=5NIgUtocmHk . Keep defensive contact separate from counterattack impact. The implementation reference is small-scale scatter and quick cleanup, not a claim about the original game's vector-field implementation.
- Stellar Blade combat footage: https://www.youtube.com/watch?v=x2iTYll0ZC0 . Separate contact highlights from enemy weapon electricity and subsequent attacks.
- These timing, counts and force values are project authoring choices, not measurements of the reference games.

No explicit compile, PIE simulation or visual acceptance test was run for this revision, in accordance with the user's review preference.
