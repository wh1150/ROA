# Shield event clock

NativeHit and Restore use Dynamic Material Parameters index 1 A (`EventClock`).
The stock `FloatFromCurve` has a descending linear 1-to-0 curve and Scale Curve 2.
This range is normalized progress, not seconds. NativeHit's actual lifetime is
0.65 seconds and Restore's is 1.1 seconds. `max(0, 1 - EventClock / 2)` is their
normalized age. The remaining authored dynamic channels are unchanged.

`M_TerShield` uses normalized age plus the MI's `Hit_Time` for impact, and
normalized age * `ShieldEventDuration` for restoration visibility. Keep each
system's particle lifetime matched to its event duration. C++ sets the event
duration once at playback start. A negative material default for EventClock
retains scalar `Hit_Time` / `ShieldAge` preview controls outside Niagara.

Shatter keeps its existing index 1 R clock; no Shatter asset was changed here.
C++ no longer writes `Hit_Time` or `ShieldAge`. Its active-only Tick still tracks
character translation and elapsed lifetime for returning component/MID pairs
to the pool. Idle Tick is disabled. No runtime or build validation was run.

Pre-change assets and source snapshots: `Saved/VFXBackups/ShieldNiagaraClock_20261021`.
