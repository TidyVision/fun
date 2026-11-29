// v8.4.11: the Windows link set, carried by the source so a bare cl.exe line
// needs no .vcxproj (field-directed compile command):
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "propsys.lib")
#pragma comment(lib, "comdlg32.lib")   // v9.1.5: GetSaveFileNameA -- the diagnosis log's save dialog
#pragma comment(lib, "Avrt.lib")

// ============================================================================
//  twinspeak v8.4.11 -- ASIO-STRICT bit-exact engine (no resampler anywhere)
//
//  MISSION: one 8ch shared capture of a VAC cable fans out (memcpy only) into
//  independent per-leg pipelines -- leg1 = Realtek FL/FR + LFE fold (5.1),
//  leg2 = Adesso Xtream S5 (center-only), leg3 = THE REARS ON ONE DEVICE
//  (stereo: L = ch7+ch5 at gain_rl, R = ch8+ch6 at gain_rr; optional: an
//  EMPTY device keeps the rears silent) -- WASAPI exclusive (v9.0.1: the
//  one transport; WDM-KS removed), every sample bit-exact, no resampler
//  or pitch path anywhere. delay1/2_ms +
//  offset3_ms are whole-ms prefills on the raw ring; drift is measured,
//  never resampled (v8.1.0) -- v8.4.7 SLOW SYNC: every leg EXCEPT the first
//  holds its settled offset to leg1's play boundary (a 16-frame drop/pad at
//  most every 100 ms, v8.4.9; no key, no UI), and v8.4.11 adds the old
//  warden's 5 ms / 2 s BITE on top so slow creep is corrected, never
//  accepted; the cable clock itself stays measure-only.
//
//  ARCHITECTURE (v8.1.0 -- THE STRIPPED PATH):
//    VAC cable (8ch shared capture, exclusive)
//      +--> leg1.raw ring (the fan-out) --> the switch mixes INLINE --> Realtek
//      |      mix: FL=L+gain_lfe*LFE, FR=R+gain_lfe*LFE, FC/LFE/rear slots
//      |      = driven silence (the rears AND the sides live on leg3/leg4;
//      |      v8.4.6 folds the sides onto the rear legs)
//      +--> leg2.raw ring (the fan-out) --> the switch mixes INLINE (out2 first)
//      |      gates: ch3 zero -> mix muted; ch3 == Windows stereo-upmix
//      |      fingerprint -> muted; mix: both outs = ch3 only, rest muted
//      +--> leg3.raw (v8.4.11: THE REARS ON ONE DEVICE, OPTIONAL)
//             mix: out L = gain_rl*(ch7+ch5), out R = gain_rr*(ch8+ch6) --
//             the rear pair at plain gain + THE v8.4.6 SIDE FOLD (the
//             sides ch5/ch6 ride their same-side rear OUTPUT at their
//             gain; out1's side slots stay ZERO so the sides never play
//             anywhere but here), each lane gated BY ITSELF (ch7/ch8/
//             ch5/ch6 zero -> that lane's term muted; the mix skips only
//             when ALL FOUR lanes are zero); EMPTY device = leg silent
//      v8.4.5: EVERY leg sums the universal keep-alive at the device layer
//      -- 20 Hz @ 0.1% on the driven slots (leg1: FL/FR only), through
//      every gate and every gap: a gated leg is PROGRAM-silent, never
//      device-silent
//    The buffer switch pops the leg's raw ring DIRECTLY -- there are no out
//    rings, no pump threads, no ring-depth targets, no replay/drop-correct/
//    escalation machinery and no capture-burst accounting (v8.1.0). A
//    shortfall plays SILENCE and is counted; capture excess evicts oldest at
//    the raw cap. delay1/2_ms is a silence PREFILL on the raw ring. The
//    WASAPI event paces every switch (v9.0.1: one constant 128-fr x3
//    request on every leg) -- no busy wait anywhere in the engine.
//
//  CHANGELOG (condensed; full notes in CHANGELOG.txt):
//    v9.6.6 THE LATENCY KNOB (field: "This works. Now, I want to reduce the
//            latency to 10ms max instead of it being like 24ms max as I
//            observe"). The observed 24 ms was the no-delay leg's RING --
//            the packet servo's target: anchor = 2 x the negotiated period
//            (the device buffer, 16 ms -- a pre-packet-mode model: the
//            device buffer sits DOWNSTREAM of the ring; holding ring-space
//            for it double-counted) + kPktFloorFr = 384 (8 ms, "one VAC
//            burst" -- the burst bridge AGAIN). THE SIM (scripts/
//            sim_target.cpp, the field's ~528 fr / ~10.5 ms quanta): 16 ms
//            = zero held frames, 14 = ~19 fr/s held tails, 12 = ~23,
//            10 = ~50 (a 1-3 frame repeat at callback edges, ~1 ms of
//            repeated audio per second), and the source's own quantum is
//            the hard floor below that. THE CHANGES:
//            (a) latency_ms (ini + ini-rewrite list, default 10, clamped
//            [0,200] then span-safe): in packet mode the servo's anchor IS
//            the knob -- target = delay + latency_ms exactly, clamped >=
//            one negotiated period so the engaged span always fits.
//            packet_mode = off keeps the warden's device-buffer anchor.
//            (b) kPktFloorFr 384 -> 96 (2 ms): the LOOKAHEAD only -- the
//            burst-bridge job moved into the knob, ending the
//            bridge + bridge double-count.
//            (c) THE PARTIAL POP, RESTORED UNDER THE TOTAL FLOOR: the
//            v9.5.0c all-or-nothing guard turned every burst trough under
//            one span into a WHOLE held period; with the ring riding the
//            quanta that was every burst. The engaged path now pops
//            min(take, usable-above-the-delay-floor) -- the sampler
//            produces what its window allows (the carry is chunk-relative
//            and stays exact), the callback tail repeats the last mixed
//            frame for the few missing outputs, and only a usable depth of
//            ZERO holds the whole callback (the old semantics). The
//            v9.6.5 total floor is untouched: the pop can never reach
//            below delayFrames.
//            (d) The start log prints the live target with the tradeoff
//            table; the ini header documents the knob. NO UI row (ini
//            only, like the other tuning keys).
//    v9.6.5 THE DELAY-PREFILL COLLAPSE (field: "I still get no delayN_ms
//            accountability -- that's the whole point of the knobs"). The
//            v9.6.4 log proved the knobs parsed and the 64 ms prefill was
//            pushed -- and the ring still ended the run at 0.6 ms, the
//            devbuf meter measuring "path diff -0.1 ms" (NO delay at
//            all) and the drift +64.9 being the KNOB PHANTOM (the metric's
//            +delayFrames compensation with no delay left in the ring to
//            back it). THE CHAIN, sim-proven (scripts/sim_drain.cpp):
//            (1) THE START ALIGN skips the late leg's quiet head -- on a
//            thin open-window backlog the skip spends the very PREFILL
//            the pop floor exists to keep, dropping the ring UNDER its
//            own delayFrames floor (the field: 40 fr skipped, ring 3052
//            against a 3072 floor);
//            (2) THE ENGAGED PUMP PATH's delay-floor guard only armed
//            when avail >= delayFrames -- the SUB-FLOOR region was
//            unguarded. The first engaged period ate ~take frames of the
//            delay itself (the sim: 3052 -> 2663 in ONE period), and
//            under the field's starved bursty VAC delivery (626 late
//            switches, the capture watchdog firing) the ring never got
//            the sustained surplus it needed -- it parked on the
//            capture-burst equilibrium at ~one period (raw 0.0-7.1 ms,
//            every reading a different phase of the sawtooth) for the
//            whole run. THE FIX, three parts:
//            (a) THE TOTAL FLOOR in the pump: usable = avail -
//            delayFrames (0 at/under the floor) in the engaged path too
//            -- a take above it pops NOTHING. The sub-floor region can
//            no longer bleed, whatever opens it;
//            (b) THE ALIGN'S FLOOR CAP: the skip is bounded by
//            count - delayFrames - anchorFrames in addition to the quiet
//            head -- the align can never CREATE a sub-floor ring; the
//            residual stagger rides to the delay-neutral steer;
//            (c) THE LEDGER REVERT: v9.6.4's prefillRemaining decrements
//            (align + start trim) broke the v6.4 SELF-CANCELLATION that
//            keeps seqTail == the true stream position -- every skip
//            surfaced as a phantom drift offset (the +0.9 of the +64.9).
//            prefillRemaining is seqTail credit ONLY; the pop floor reads
//            ring depth. NO new ini key, NO UI row.
//    v9.6.4 THE START-ALIGN REPAIR (field: "I still get the center device
//            delay ... a rare case where leg1 doesn't even apply an offset
//            at all ... delays very inconsistent even with delay1_ms high").
//            AUDIT FIRST: every sync path (event servo, packet steer,
//            reopen landing, pump pop floors, warden bite) re-derived --
//            all delay-neutral and prefill-true. THE BUG was the START
//            ALIGN's clip, run once after every start/apply-restart:
//            (1) it bounded the late leg's skip by the DEPTH DIFFERENCE
//            vs the reference -- which is mostly the KNOBS' difference in
//            disguise (delay1_ms high + delay2_ms ~0 => a NEGATIVE
//            "excess") -- so the align silently declined and the USB
//            center's start stagger rode as a PERMANENT offset, re-rolled
//            on every restart (the "very inconsistent delays");
//            (2) with the start order reversed (the reference early, leg1
//            late), the same bound let the skip run PAST the prefill into
//            real content -- leg1's 68 ms bootstrap consumed whole (the
//            rare "no offset at all");
//            (3) the 250 ms first-switch wait gave up on slow USB opens
//            outright ("alignment skipped") -- every leg's stagger rode.
//            THE FIX: the skip is bounded by the leg's own QUIET HEAD --
//            remaining PREFILL SILENCE (prefillRemaining, the pop floor's
//            own account) plus the bit-zero run behind it (new
//            Ring::quietHead -- peekZero's counting twin). A knob can
//            never inflate the bound, a note can never be eaten; skipped
//            prefill comes off prefillRemaining so it is spent once. The
//            wait is 2 s (USB enumeration class). THE START TRIM gets the
//            same bound: a slow open that lapped the cap left CONTENT at
//            the head (evictions already shifted it), and the old unbounded
//            trim ate it; now it clips to the quiet head and lets the
//            servo drain the residue. NO new ini key, NO UI row.
//    v9.6.3 FIELD ROUND (three asks):
//            (a) THE DELAY-COMPENSATED DRIFT: the health line's drift
//                column (and the warden baseline + err built on it) now
//                accounts for delay1_ms/delay2_ms -- the delay prefill is
//                seq-less silence, so the raw seqTail difference carried
//                the knob as a constant (st0-st1 = delay2Fr - delay1Fr +
//                trueDrift); each leg's own prefill is added back out and
//                the column reads the TRUE clock-level difference (0.0 =
//                matched clocks whatever the knobs say). The warden's
//                baseline texts updated to say so.
//            (b) THE TICK TEST AT 0 dBFS: twinspeak-tick-0db.wav -- the
//                1500 Hz / 7.5 ms burst is peak-normalized to exactly
//                32767 (the old file was pre-scaled 0.3 = -10.5 dB). The
//                -0db suffix VERSIONS the generator: the existence gate
//                writes the full-scale file fresh instead of re-opening a
//                stale quiet copy (the old twinspeak-tick.wav, if present,
//                is simply never opened again).
//            (c) THE audio_clock COMBO now uses the same EDITABLE dropdown
//                style as the leg1-4 device rows (CBS_DROPDOWN, the dark
//                edit + list; it was list-only CBS_DROPDOWNLIST). The
//                four fixed entries and the picked value are unchanged.
//    v9.6.2 THE PITCH FIX (the field: "the center device sounds like it's
//            pitched up. Why is this?"). The v9.6.1 steer compared the two
//            legs' RAW seqTail counters -- but a seqTail advances in
//            DEVICE-TICK STAIRCASES (one bite per period), so the raw
//            difference is a lattice of 0/+-period frames (at 384x2:
//            0/+-384 fr = 0/+-8 ms) whose SIGN is the devices' startup
//            phase. The 16-fr dead-band is 24x smaller than the lattice
//            tooth: the steer stepped the same way every look, railed its
//            (+-1776 fr) travel in ~3 s, and the center's servo followed
//            the railed setpoint -- a sustained ~10000 ppm ratio bend
//            (~18 cents of pitch; the direction is the device pair's
//            phase, the field's center is the pitched-up phase). THREE
//            compounding flaws, all fixed and sim-proven:
//            (a) THE APPLIED TRIM WAS NEVER CLAMPED -- only the log-line
//                integer capped at +-4000 ppm; the double that bends the
//                ratio ran unbounded. Clamped now, with the integrator
//                reined to its ceiling (anti-windup).
//            (b) THE METRIC was not what the ears hear. The fix is the
//                INTERPOLATED-BOUNDARY metric: each leg publishes (pop
//                boundary = seqTail + delay, QPC instant) per switch
//                under a 64-bit seqlock; the reader adds the linear
//                interpolation through the current bite (elapsed x rate x
//                ratio) SYMMETRICALLY on both legs. The interpolated
//                difference is FLAT (the staircases become lines); the
//                devices' callback phase rides as a bounded CONSTANT (<=
//                one period) -- a real inter-leg offset the steer
//                corrects ONCE as a depth shift, never a sustained bend.
//                (The naive asymmetric "subtract one leg's bite" leaves a
//                sawtooth; a pure drain "DAC cursor" carries the phase as
//                if it were misalignment -- both sim-proven failure
//                modes.) The delay prefills cancel inside the boundary
//                (delay-neutral, as v8.4.15 intended).
//            (c) THE CASCADE: the steer (outer loop) may only step when
//                the depth servo (inner loop) is QUIET (|perr| inside the
//                engage band), one look per 200 ms, 30 fr/look max; and a
//                steer step RESETS the servo's PI integrator (the target
//                moved -- a fresh settle; the sim proved the integrator
//                hangover otherwise bends pitch ~1000 ppm for minutes).
//                Sim result: startup transient <= ~110 ppm (0.2 cents,
//                sub-audible), settled trim < 50 ppm, vs the v9.6.1
//                PERMANENT ~10000 ppm. warden-mode syncToFirst reads the
//                same interpolated-boundary metric; the steer travel is
//                the bite + one period of phase bias (+-624 fr);
//                audio_clock = off still syncs nothing.
//    v9.6.1 THE AUDIO CLOCK (field-directed: "Just the delay consistency//    v9.6.1 THE AUDIO CLOCK (field-directed: "Just the delay consistency
//            is the problem now. I want to now have an audio_clock
//            setting inside the ini and inside the GUI as well ... the
//            reason why I want an audio clock is because it had worked
//            with the realtek(r) audio device. ... Have the audio clock
//            make sure it even syncs to every audio clock, also adding
//            by the legs' delay ms values to compensate. I want to do
//            384x2 for the exclusive request now.").
//            THE SIGN FIX FIRST: the v9.6.0 steer had its metric
//            INVERTED -- it computed off = (seqTail_L+dL)-(seqTail_1+d1)
//            (the negative of the field-proven v8.4.15 error) and then
//            steered by -off, landing at +err: a LATE leg got a POSITIVE
//            setpoint bump and drifted AWAY from leg1 until the +-240
//            clamp -- the exact "delay consistency is the problem now"
//            report. The metric is now the reference's own expression
//            verbatim (err = (seqTail_ref+d_ref)-(seqTail_L+d_L); + =
//            LATE), and the steer is the EXACT-EQUILIBRIUM form:
//            steer = (anchor_ref - anchor_L) - err. At equilibrium
//            (depth_L = target_L) the slave's boundary lands EXACTLY on
//            the reference's -- even when the two legs negotiated
//            DIFFERENT periods/buffering (anchor differences are the
//            setpoint, the measured offset is ground away) -- and the
//            legs' delay_ms prefills ride inside the metric (a delay on
//            any leg can never drag the others: the delay-neutral
//            discipline, unchanged).
//            THE SETTING: audio_clock = leg1 | leg2 | leg3 | off (ini +
//            GUI, default leg1 -- the Realtek, the field's proven
//            master). Every OTHER enabled leg syncs to the configured
//            reference in BOTH modes: packet mode through the corrected
//            steer (the rate-bend path), warden mode through
//            syncToFirst (which follows the same reference now), and
//            the reopen landing lands on the reference's backlog. The
//            reference leg itself is owned by its own depth guard
//            (masterDepthGuard) exactly as leg1 always was. off = no
//            cross-leg sync at all (the v9.4.0 independent-legs
//            behavior, the reference carries nothing).
//            384x2: the exclusive buffer request moves to 384 fr x2
//            periods (768 fr total, the same 16 ms of device buffer --
//            the same cushion the field proved, now split so a period
//            boundary lands every 8 ms: half the wait before a landing
//            trim or a steer step is even VISIBLE, the same total
//            buffering so the late-switch margin is unchanged).
//    v9.6.0 THE CONSISTENCY ROUND (the audit fixes: cross-device sync was
//            dead in BOTH modes, starvation was a hole, the final clamp
//            was a crackle generator, and the capture had no watchdog).
//            (1) THE SYNC TOKEN SPLIT: masterDepthGuard and syncToFirst
//            shared ONE rate-limit token (L.lastSyncMs) -- the master's
//            guard always spent it first, so syncToFirst's body NEVER ran:
//            the only cross-leg correction in packet_mode = off was dead
//            code, unreachable since the field it read was stamped a few
//            lines above. syncToFirst gets its OWN token (lastXSyncMs).
//            (2) THE PACKET-MODE CROSS-LEG STEER: packet mode had NO
//            cross-leg mechanism at all -- each leg independently held
//            delay+anchor+floor, so any period/buffer/start difference
//            between devices was a PERMANENT inter-leg offset only the
//            delay knobs could trim. The slave legs' servo target now
//            tracks LEG1's boundary (the delay-neutral metric,
//            syncToFirst's own arithmetic, clamp +-240 fr, freeze on a
//            dead/yielded/settling reference) -- a late leg grinds its
//            backlog through the SAME PI + slew anti-wobble discipline
//            (<= 0.2 ppm/period near target), never a skip.
//            (3) THE HOLD FILL: a packet-mode starvation break left the
//            period's tail as hard SILENCE -- a hole, a click, exactly
//            when the ring was driest. The tail now repeats the last
//            mixed frame (the v8.4.7 pad semantics the comments always
//            promised): mid-period breaks hold the period's own last
//            frame, a whole-period break holds the previous period's
//            tail. The pop-floor idle (a silent cable parked on its
//            delay prefill) keeps its silence -- idle is not starvation.
//            (4) THE SOFT KNEE: the keep-alive sum ended in a HARD +-1.0
//            clamp -- leg1's mix sums up to six terms per output slot
//            and hot 5.1/stereo routinely crossed full scale, so every
//            loud peak flat-topped (the crackle no servo could fix). The
//            knee is a C1-continuous tangent curve from 0.95 (exact
//            below the knee, asymptote 1.0), applied at the device layer
//            and at leg2's center-EQ clamp.
//            (5) THE ANCHOR RECONCILIATION: anchorFrames was set ONCE at
//            boot (1.5 x the REQUESTED period) and never followed the
//            device -- a watchdog reopen that landed shared, or a driver
//            that negotiated periods x N, left the servo aiming at the
//            OLD mode's anchor forever (a permanent trim bend = pitch
//            error). legUpdateAnchor() recomputes it from the REAL
//            internalPeriodSizeInFrames x internalPeriods (cross-rate
//            converted) at EVERY (re)open.
//            (6) THE CAPTURE WATCHDOG: the source feeding every leg had
//            NONE -- a capture thread that died outside a power event
//            left every leg parked on its delay prefill forever. Same
//            v3.8 test as the legs (stale > 5 s), with the IDLE
//            carve-out: a silent source legitimately stops heartbeating,
//            so the watchdog only fires when the source's own sessions
//            are ACTIVE (the stream should be running and is not).
//            (7) THE RESUME GATE: power-resume rebuilt the capture
//            UNCONDITIONALLY -- a healthy stream was torn down on every
//            wake (gap + settle + servo reseed, every time). The
//            no-shutdown rule now covers the capture too: a heartbeat
//            that survived the sleep is live, untouched.
//            (8) PERIOD-NORMALIZED EMAs: the servo's EMA alphas were
//            hardwired to the 768-fr request (768/48000, 96/48000) with
//            once-per-period updates -- a leg on any OTHER negotiated
//            period (the align_modes shared fallback, a driver clamp)
//            ran time constants scaled by actualPeriod/768 (at 96 fr the
//            "8 s" slow EMA was 1 s -- exactly the load-wave wobble
//            v9.5.5 was built to kill). The alphas are now computed from
//            THIS leg's real period: tau is 1 s / 8 s of REAL TIME on
//            every device.
//            (9) THE CORE MAP: the ticket wrap landed audio threads on
//            LP 0 (the core reserved for DPCs/ISRs) on small machines,
//            and never guaranteed the mains their own core. New map:
//            LP 0 is NEVER an audio core; leg1 always gets its own LP;
//            the rears wrap to the capture's LP (the tiny fan-out
//            callback) before ever sharing the mains.
//            (10) THE RT LOG: the late-switch warning and the depth/sync
//            guard lines logged from the DEVICE CALLBACK -- a critical
//            section + vfprintf + fflush taken exactly when the thread
//            was already late, stretching a small glitch into a long
//            one. rtlog() is a single-producer lock-free line ring
//            (one vsnprintf into a slot, one release store); the health
//            thread drains it once a second.
//            (11) THE BITE'S VERDICT WINDOW: the quiet-window bite
//            tested the chunk JUST PLAYED but dropped the OLDEST frames
//            (the ones about to play NEXT) -- a burst starting right
//            after a silent chunk skipped 5 ms of program. Ring::peekZero
//            tests the frames the drop will actually consume.
//            (12) THE REOPEN FADE-IN: a watchdog/landing reopen started
//            at full level on the first mixed frame -- the hard cut at
//            the gap (DAC wake, landing discard) could step. The first
//            5 ms after a reopen landing ramp in from silence.
//            THE PSYCHOACOUSTIC LFE CHAIN (field-directed, the Equalizer
//            APO recipe hardcoded): every ch4 fold (leg1's built-in fold
//            + leg4's fold to leg2/leg3) now runs HP 42 Hz x2 Q 0.707
//            (24 dB/oct -- the 3-inch driver never flaps on sub-bass it
//            cannot move), PK 60 Hz +3.0 dB Q 1.4 and PK 90 Hz +2.0 dB
//            Q 1.4 (the missing-fundamental boosts -- the brain
//            reconstructs the 30-40 Hz fundamental the HP removed), and
//            PK 125 Hz -2.0 dB Q 2.0 (the cabinet-resonance scoop), five
//            RBJ biquads in-engine, always on, silence contract and all.
//            LATENCY/PITCH STANCE (field-directed: "lowest latency whilst
//            still having the most minimal pitch oscillation"): the
//            v9.5.6 geometry stands (768 fr x1 exclusive request, 384 fr
//            floor -- sim-proven, both cut by the same loop sims that
//            proved the servo); the pitch wins come from the anchor now
//            matching reality (#5 -- a wrong anchor was a PERMANENT trim
//            bend), the time-normalized EMAs (#8), and the steer riding
//            the proven PI+slew discipline (#2) instead of skips.
//    v9.5.0 PACKET MODE (field-directed: "have a packet mode system built
//            into twinspeak where it immediately corrects any mismatches
//            and also resamples in the most efficient way to a device's
//            selected sample rate if the 48khz sample rate of the current
//            frame data doesn't match what the device plays"). Every leg
//            gets a PER-PACKET trim servo + async sampler:
//            ratio = nominal(48000/deviceRate) * (1 + trim_ppm * 1e-6),
//            trim_ppm = clamp(50 * err, +-4000 ppm), err = ring depth -
//            (delay + anchor) measured EVERY packet. A clock mismatch (the
//            Adesso center device running dry and glitching out) is
//            absorbed CONTINUOUSLY as an inaudible sub-0.1% rate bend --
//            the ring never runs dry, no 2-s warden bite, no held frame,
//            no skip. At trim == 0 and nominal == 1.0 the switch takes the
//            BIT-EXACT BYPASS (the v9.4.0 pop path, byte-identical); the
//            servo is pure-P and self-nulls back to it on matched clocks.
//            DEVICE RATE MISMATCH: a leg whose negotiated rate is not
//            48000 re-opens AT the device's native rate and the ENGINE
//            resamples 48k -> device rate itself (Hermite / Catmull-Rom,
//            4-point, 8ch, wrap-free) -- miniaudio's converter is out of
//            the path by construction, and the v6.0 pitch warning becomes
//            a packet-mode honesty line. packet_mode = on is the default;
//            off restores the v9.4.0 clock discipline exactly (warden
//            bites, sync servo, no resampler, warning back).
//            v9.5.0c (the field report: pitch up + crackle on non-48k
//            legs): three coupled flaws in the first cut, all found by
//            the full-loop simulation (scripts/loop_sim.cpp). (1) THE
//            STRANDED CARRY: an output-limited exit lands the phase
//            carry in (-3,-2], below the 3-knot window floor -- every
//            following chunk died at entry (j=0), the leg fell to raw
//            48k frames at 44.1k = +8.8% pitch, or with part 8's reset
//            a 3-frame skip EVERY period = crackle; the fallback also
//            wrote produced > want PAST the callback buffer. Fix: a
//            4-KNOT HISTORY (floor -3, prime 4) + a re-track that
//            plays min(n,want) raw and advances the curve by exactly
//            what played (no skip, no overrun). (2) THE OVER-GRAB
//            LEAK: take = ceil(phase + want*ratio + 2) popped ~ratio
//            frames more per packet than the sampler read -- ~345
//            fr/s at 44.1k, a drain the servo answered with a
//            saturated -4000 ppm bend (pitch error) while the ring
//            sawtoothed to dryout. Fix: the EXACT KNOT SPAN --
//            floor(ph + (want-1)*ratio) + 3, prime-aware, nothing
//            discarded. (3) STARVATION: the servo's zero-centered
//            dead-band let the ring ride below the span's lookahead;
//            the partial pop short-changed the period (tail silence =
//            clicks). Fix: the LOOKAHEAD FLOOR (target = delay +
//            anchor + 8) + the PARTIAL-POP GUARD (avail < take ->
//            hold, never a partial pop). loop_sim at 22.05k/44.1k/
//            48k/88.2k/96k x -1000..+10000 ppm skew: frame
//            conservation EXACT, ratio 1.00000, zero short periods.
//            v9.5.0b (in-sandbox hardening, harness-directed): the ratio
//            base is 48000/deviceRate (source frames per device frame --
//            the first cut had it inverted); floor() replaces a
//            truncating cast on the carried (-2,0) lookahead; the knot
//            window is >= (an off-by-one read sc[n]); bypass packets
//            track hist+phase so an engage is frame-exact; a thin chunk
//            resets the curve (no stale carry); the native-rate re-open
//            is packet-mode-only (off keeps the v9.4.0 path whole).
//            Harness: harness4.cpp proves the sampler (bypass exactness,
//            continuity at engage, sine purity at 44.1k) and the servo
//            (a +1000 ppm sink never dries the ring; a burst drains).
//    v9.4.0 THE OUTPUT-AS-SOURCE (field-directed: "have it so that you can
//            select an output ... and that output replaces the input routing
//            to be the output routing instead for stuff like Virtual Audio
//            Cable by VB"; the crackle was VAC's own, pre-dating twinspeak).
//            input_is_output = on turns input_device into the name of a
//            RENDER endpoint (e.g. "CABLE Input (Virtual Audio Cable)"):
//            the capture side stops opening capture endpoints and opens that
//            render endpoint as its source instead -- the one door Windows
//            gives a reader for an explicit output's data (a loopback
//            client on the named endpoint ID; NOT what-you-hear mix capture,
//            NOT the default-mix tap). The stream then routes exactly as
//            before: FL/FR -> leg1, ch3 -> leg2 (or the center fold), the
//            rears/sides -> leg3, LFE folds per gain_lfe -- the speakers
//            keep their channels; only the SOURCE of the data changes.
//            NOTHING is written back to any endpoint: a one-way read has no
//            echo path (the v7-era "loopback-sounding echo" was twinspeak
//            re-feeding audio, a routing bug fixed then and impossible in
//            this path by construction). Shared mode only -- Windows has no
//            exclusive loopback; exclusive is neither attempted nor hinted.
//            VOLUME: the tap is post-volume by Windows architecture, so the
//            engine's volume-follow multiply is SKIPPED in this mode -- the
//            endpoint's own slider is honored natively, once (applying the
//            multiply again would square the slider). IDLE: a loopback
//            reader is event-paced and simply stays parked while the
//            endpoint renders nothing -- no callback storm, no watchdog
//            misfire; the moment audio flows, frames arrive. The input
//            picker in the GUI lists render endpoints too (marked
//            " -- output"); picking one sets input_is_output automatically,
//            and the picker round-trips through the ini like every key.
//            HARD GUARD: a source that resolves to an OUTPUT LEG's own
//            endpoint is refused at start (routing a leg back into itself
//            is the echo bug wearing a new hat).
//            Harness: harness3.cpp proves the decision table (mode/needle/
//            self-route/shared-only) against the extracted resolver.
//    v9.5.1 RENDER-ONLY SOURCE (field-directed: "I'm just gonna have it so
//            only the outputs are on the cable input list, so no more
//            inputs and definitely no more of that ' -- input' postfix").
//            The input picker lists RENDER endpoints only, PLAIN names,
//            no " -- output" marker anywhere (not in the list, not in the
//            box, not in the ini); input_is_output is always on (the key
//            stays in the schema so old files load clean, but it is
//            accepted and ignored -- always on). Capture endpoints are
//            not offered: a cable workflow sources a render endpoint
//            (VB VAC's "CABLE Input"), and the resolve banner says
//            exactly which endpoint the needle hit. A legacy entry still
//            carrying the old marker is stripped on load.
//    v9.5.1c THE CAPTURE INPUT LIST RESTORED (field-directed: "I just
//            need the capture input list restored (only have outputs)").
//            v9.5.1's render-only picker deleted the capture fill in
//            guiEnumNames -- an overreach: the engine's source path
//            stayed dual-mode the whole time; only the picker and the
//            config layer were locked to render. Restored the v9.5.0
//            shape: the picker lists capture names first (untagged),
//            then render names tagged " -- output"; input_is_output
//            toggles again (on = output-as-source loopback; off = the
//            v9.3.2 capture path); the box shows the marker when on;
//            the ini template documents both modes. The engine side
//            (resolve + open + watchdog + volume gate) needed no
//            change -- it was already dual-mode; harness3 G/H/I/J
//            prove both paths, K proves the tag round-trip.
//    v9.5.1b THE BUILD FIX (the field's MSVC line): the v9.5.1 rewrite of
//            the volume-fallback banner dropped the comma between the
//            format string and g_cfg.inputDevice.c_str() -- C2146 at the
//            build line. The sandbox gates (brace balance, preprocessing,
//            extracted-harness compiles) never fully parsed the file;
//            scripts/syntax_check.py now runs a REAL g++ -fsyntax-only
//            parse over the whole translation unit (same stub headers as
//            the structural check), so a pure-syntax break anywhere in
//            the file fails the gate that ships it.
//    v9.5.1 ROUND 2 (the four field symptoms -- all one root cluster,
//            the loopback tap's burst cadence + two v9.4.0 assumptions
//            the field disproved):
//            TWEETING: the v9.5.0 servo steered the RAW ring depth;
//            VAC delivers loopback audio in ~10 ms bursts, so the depth
//            sawtooths +-240 fr at burst rate and the servo chased every
//            tooth with a saturated +-4000 ppm ratio wobble (a warble
//            riding the music). The servo now steers a ~1 s EMA of the
//            depth with an engage/release hysteresis (on |8| fr, off
//            |2|): a matched clock rides the bit-exact bypass through
//            burst jitter; loop_sim_v2 proves 2 trim sign flips over
//            9000 burst periods (v9.5.0: thousands).
//            DELAY: while the cable renders silence the loopback reader
//            is idle, and BOTH pop paths could eat the delay PREFILL
//            chasing the period (bypass: no floor; engaged: take frames
//            a period) -- every silent gap collapsed delayN_ms to ~0.
//            The pop floor is delayFrames in both paths (loop_sim_v2:
//            ring min 2880.8 against a 2880 fr floor through a 5 s
//            idle); the shortfall plays zeros, the prefill survives,
//            the first frame of the next burst lands exactly delayMs
//            late. 'short' counts only while audio FLOWS (capture
//            heartbeat fresh): the "+250/250/0/0" phantom was the idle
//            itself, counted as starvation. 'off' prints idle while
//            the capture is idle (no delta to divide -- the stale ppm
//            the field rightly distrusted).
//            VOLUME/MUTE: the v9.4.0 loopback skip of the volume
//            multiply is REVERTED -- the field proved VAC's tap is
//            PRE-volume (muting the cable input left every speaker
//            playing). The cable input's own endpoint (input_device's
//            render endpoint) is THE volume endpoint: volume_endpoint
//            is retired from the ini, the GUI and the needle cascades
//            (input_device, then the generic cable match); slider AND
//            mute apply in every mode.
//            OUT2_FIRST: retired (key + GUI pill) -- the center-first
//            open/start order is integrated; the key is accepted and
//            ignored on old files. The servo floor is 512 fr (one full
//            burst of headroom) and the raw ring carries 200 ms over
//            the delay. Harnesses: harness3 J/K re-prove the vg gate
//            and the tag-less input row; loop_sim_v2.cpp proves the
//            servo v2 (burst, idle, 44.1k, conservation).
//    v9.5.9 THE EXTERNAL TICK WAV (field-directed: "the audio delay
//            is not consistent per device on the tick test. Just
//            rewrite the tick test so it generates a 8 channel wav
//            file featuring the same tick test except you also open
//            it immediately after. When the tick test has already
//            been generated, just open it. I want that fixed,
//            because I strictly require that there be consistent
//            latency across devices, and that tick test code that
//            currently exists isn't cutting it."). The v7.0.0
//            injection summed the SAME samples at the SAME
//            capture-seq position on every leg with NO latency
//            compensation ("the flam IS the data") -- per-device
//            delay differences were its MEASUREMENT, so consistency
//            was impossible by construction. The test is now a REAL
//            FILE: twinspeak-tick.wav beside the INI -- 48 kHz, 8ch,
//            16-bit PCM, the same 1500 Hz / 7.5 ms / 0.3 / 120 bpm /
//            8 beats tick on ch1-4 (FL/FR/FC/LFE -- exactly the
//            channels the mask-copy-mask fan-out keeps for leg1 and
//            leg2), ch5-8 digital silence. The button: if the file
//            exists it is OPENED, if not it is generated once and
//            opened (ShellExecuteA, the associated player). One
//            submission through the system graph = one shared-mode
//            mixer = the same latency class on every device in it.
//            RETIRED with the injection: tickSum, tickRender,
//            g_tickWave, the v9.5.8 ride-through and idle-timeline
//            ledger (their only consumer), the auto-stop timer
//            branch, the STOP side of the button, the restart
//            voiding. g_tickOn stays as a tombstone (never armed).
//            The no-shutdown rule and the v9.5.6 geometry stand.
//    v9.5.8 THE MINIMAL ROUND: TICK FIX + NO-SHUTDOWN, GEOMETRY
//            REVERTED (field-directed: "Now the delayN_ms doesn't work
//            immediately and it's very unstable, leading to 1250 late
//            switches again. Revert it to this and just fix the tick
//            test and also have the no-shutdown rule. And be minimal.
//            I want to be careful.").
//            THE REVERT: the v9.5.7 4 ms/2-period geometry is GONE;
//            the base is the field-built v9.5.6 (768 fr bite, periods
//            1, EMA 768/96, slews 0.2/5.0, anchor 1.5x) untouched.
//            The 957 field log shows why: a 2-period exclusive buffer
//            serves the WHOLE buffer per callback (~8 ms) with zero
//            headroom -- every switch arrived late (29,955 by the
//            log's end) and the delay knobs chased that storm.
//            THE TICK FIX (the v9.5.7 finding, geometry-free): the
//            tick anchored beat zero on the CAPTURE timeline; a
//            silent cable (the test's own moment) delivers no
//            callbacks, `captured` parked, beat zero never arrived.
//            (1) the anchor moves to leg1's LIVE ledger (seqTail);
//            (2) THE IDLE-TIMELINE LEDGER -- while the capture
//            heartbeat is stale (>250 ms) each switch advances the
//            leg's own ledger by the UNCOVERED frames only (the pop
//            loop already advanced the covered ones; scaled by
//            pktRatio; monotonic CAS -- capture re-takes the timeline
//            on resume, the ledger can never go backward);
//            (3) THE RIDE-THROUGH -- the switch sums the tick over
//            the pop loop's unfilled frames, like the keep-alive.
//            THE NO-SHUTDOWN RULE (the v9.5.7 audit, minimal form):
//            the yield RELEASE closed a live DAC mid-play and a
//            failed re-grab was terminal. (1) the yield is a SOFT
//            PARK: the flag parks the pump, the stream never closes,
//            the re-grab is retired with the release; (2) the resume
//            rebuild touches only stale-heartbeat legs (>5 s);
//            (3) THE V3.8 WATCHDOG RUNS every tick (stale >5 s or
//            never-fired past the boot grace -> reopen by name),
//            with a failed reopen retrying every 10 s FOREVER
//            (colLastMs). Only LIVE devices are protected from
//            shutdown; dead ones are recovered.
//    v9.5.6 THE LATENCY CUT + THE GLIDE RATIO (field-directed: "Now
//            reduce the latency and patch the pitch oscillation even
//            further. Right now, I'm hanging on like 20ms of
//            latency.").
//            THE STACK at 48k/delay-0/WASAPI (~20 ms measured):
//            device exclusive request kOutPeriods 2 x 768 fr = 32 ms
//            (the dominant term, mostly slack) + ring target 704 fr
//            = 14.7 ms (anchor 2x negotiated + floor 512). THE CUT,
//            each piece sim-proven: kOutPeriods 2 -> 1 (the request
//            halves, 32 -> 16 ms; the stride slack was KS-era
//            belt-and-suspenders), kPktFloorFr 512 -> 384 (8.0 ms;
//            the CORRECTED deadline-form load-jitter sim -- the old
//            fmod(t, interval(t)) model skipped releases when the
//            interval waved, starving the run 0.4% and faking a
//            dryout that mis-sized the floor -- troughs 443.6 fr
//            above the delay floor at 384 with zero flow-time
//            shorts), anchor 2x -> 1.5x negotiated (the callback
//            interval is the physics). Net ~20 -> ~10-12 ms on
//            WASAPI legs.
//            THE GLIDE RATIO: pktRatio now takes the UNROUNDED
//            applied trim (double) -- the 1-ppm integer stairs, the
//            last pitch quantization (max 5 ppm/packet), are gone;
//            pitch changes are an exact continuous glide at
//            <= 0.2 ppm/period. The integer trim survives only in
//            the log line and the engage gate.
//    v9.5.5 SERVO v5 HOLD-AND-SMOOTH (field-directed: "I still get
//            the pitch oscillation even with this. I don't want to
//            hold a constant ppm. I want to have literally the least
//            oscillation possible. My cpu has variable load, so
//            reduce the pitch oscillation even further to the point
//            you don't hear it anymore.").
//            THE DEEPER ROOT the v9.5.4 round missed: the servo
//            sampled ring depth PER CHUNK at whatever burst phase
//            each chunk caught -- VAC's ~10 ms delivery bursts put a
//            +288..518 fr phase bias on every sample, and CPU load
//            waves modulate the burst cadence, so the MEASURED depth
//            wobbles with load even with clocks matched. F2's P term
//            answered that wobbling measurement every packet (50 ppm
//            per frame of error): the persistent headphone wobble
//            (sim: F2 under load waves -- |dTrim| max 950..1300 ppm,
//            28-30 audible-class steps per 2.4 min).
//            SERVO v5 (loop-model-proven; every gated heuristic
//            tried first -- hold-and-step, freeze bands, integral
//            clamps -- either wobbled or limit-cycled, see
//            hunt_jitter.py): sample ONCE PER PERIOD (first chunk,
//            a fixed burst phase), steer a tau~8 s slow EMA via PI
//            (Kp 2, Ki 5e-4) with back-calculation anti-windup (Kb
//            0.1) -- unconditionally stable, exactly convergent --
//            and SLEW-LIMIT the applied trim: <= 0.2 ppm/period
//            near target (0.0036 cents/s, below any pitch-motion
//            hearing threshold), 5 ppm/period only while far (a
//            brief glide). Measured (loop_sim_v2): 60/150/441/1000
//            ppm sinks -- |dTrim| mean 0.3 ppm max 5 ppm, ZERO big
//            steps (F2: 14.6/450); 150 ppm over 15 min: trim +150.0
//            then FROZEN; under load jitter: v5 max 5 ppm (F2 max
//            950..1300); delays/44.1k/idle: ratio 1.00000, zero
//            flow-time shorts, conservation exact.
//    v9.5.4 SERVO v3, THE PI BIAS + THE OFF-METER'S CLEAN WINDOW
//            (field-directed: "This actually works, but I don't want
//            that headphone pitch oscillate thing like I get with
//            jbl tune 510t. The gui status text's off text is also
//            inaccurate only because it fluctuates sometimes and it
//            doesn't really update in time. Is there even a way to
//            fix this ever?").
//            THE WOBBLE: servo v2 is pure P under an engage/relax
//            latch, and a real DAC crystal (+-20..150 ppm) limit-
//            cycles it: relax -> drift -> engage at -450 ppm ->
//            squash -> relax, ~14-28 cycles/min -- the trim square-
//            waves 0 <-> -450 ppm at 0.2-0.5 Hz, an ~8-cent warble
//            speakers mask and HEADPHONES do not (the JBL Tune
//            510T report; a 44.1k endpoint is the worst case --
//            permanently engaged, the hunt rides the P-term).
//            Servo v3 is the textbook PI, saturation-frozen with a
//            deep heal (form F2, hunt_final.py -- two intermediate
//            forms died in the sweep: the pure integrator learned
//            burst transients, and the learn-window form limit-
//            cycled a 60 ppm offset 139 latch flips: P engaged
//            -350 ppm for a 60 ppm problem and swept the error
//            through the band faster than the integrator could
//            follow). F2: the bias LEARNS everywhere inside the
//            engage band (|EMA err| <= 8 fr, kI = 0.05 ppm/frame)
//            and is FROZEN outside it (startup descents and burst
//            drains are transients, never learned); inside the
//            relax band (|err| < 2 fr) it HEALS at 0.05 ppm/packet
//            -- matched clocks drain to the bit-exact bypass (tail
//            std 0) while a true equilibrium's learn rate
//            outpaces the heal and holds. P acts only outside the
//            dead-band; relax requires the bias spent (|bias| <
//            1 ppm, snapped to 0). hunt_final.py F2: 60 ppm -> 1
//            latch flip, held trim within +-0.13 cents of the
//            offset; 150 -> 1 flip; 441 -> 1; 1000 -> 1 (exact);
//            matched+seeded and T+4096 -> the bypass, tail std 0.
//            The whole sweep: hunt_final.py.
//            THE OFF TEXT: the meter divided ONE second of ring-
//            counter deltas -- the ~10 ms burst sawtooth (+-240 fr)
//            beat against the window (the "fluctuates"), and the
//            first window after an idle was catch-up backlog (the
//            "doesn't update in time"). The window is now FIVE
//            consecutive fully-flowing seconds, divided once
//            (~+-2 ppm quantization); a window spanning an idle is
//            discarded whole; after a resume the meter prints
//            warm (n/5) until the first window closes. (v9.5.4b:
//            the first cut advanced the baselines unbraced and
//            re-closed the window every second after the first --
//            a saturating latch plus a cycling phase fixes both.)
//    v9.5.3 THE 16 ms PACKET (field-directed: "There are less late
//            switches than before now. But not all of it. So I would
//            do a 16ms packet mode"). The 12 ms bite did what the
//            v9.5.2 math said -- the late-switch counter fell hard --
//            but not to zero: the center device still rides the stale
//            edge, its service stride a bigger multiple of the period
//            than 12 ms of cushion buys. Same lever, one more notch:
//            kOutPeriodFrames 576 -> 768 (16.0 ms of service),
//            periods still 2 (a 1536-fr / 32.0 ms cushion) -- and
//            16 ms is where consumer USB DACs live natively (16 whole
//            1-ms USB frames, past the 10 ms shared-mode Windows
//            default), so the request now sits INSIDE the silicon's
//            comfort zone. kPktEmaAlpha scales 576/48000 -> 768/48000
//            (the ~1 s EMA stays a second of REAL time; the P-gain is
//            time-invariant by construction). The anchor (2 x the
//            negotiated period), the health line, the lateness meter,
//            the start trim and the start align follow the negotiated
//            period as always; leg alignment stays frame-exact; the
//            8192-fr scratch swallows the bite whole. No new ini key,
//            no UI row; old inis load identically. Cost: the per-leg
//            device path grows 4 ms more (12->16 ms period, 24->32 ms
//            cushion), both legs together -- alignment preserved, the
//            est-path line prints it live. loop_sim_v2 at 768: ratio
//            1.00000 on every flowing run (matched/skewed clocks,
//            0/25/60 ms delays, 44.1k sinks); through 5 s idle gaps
//            the pop floor holds the delay prefill (worst case
//            +54.8 fr over the floor: 44.1k + 60 ms delay + 5 s
//            idle) and the shorts land inside the idle, by design
//            -- zero FLOW-time shorts; trim sign flips 2-8 per 9000
//            periods, frame conservation exact (pushed - popped ==
//            ring end - start to the frame); harness4 S/T at
//            the 768-anchor 1536: the sink converges -1000 ppm with
//            0 sign flips (min depth 2009.9, target 2048), a 4096-fr
//            burst drains home (2056.4) with 3 flips, bypass->engage
//            frame-exact.
//    v9.5.2 THE 12 ms PACKET (field-directed: "I would do a 12ms packet
//            mode instead. I think that's what I want, since clearly
//            consumer usb speakers aren't designed for 4ms buffers").
//            The 2026-11-20 log (v9.5.1, output-as-source): both legs
//            phase-locked into late service at the 192-fr request --
//            leg1 an 8.15 ms stride, leg2 a 12.91 ms stride, margins
//            -0.15/-4.96 ms, "the DAC crossed into stale audio", the
//            meter counting 169-176k late switches. The same close as
//            v9.3.2's log: 4 ms is below what consumer USB DACs
//            service, and v8.0.0 already proved no priority fixes a
//            stride. kOutPeriodFrames 192 -> 576 (12.0 ms), periods
//            still 2 (a 24 ms cushion): every stride the field showed
//            now lands with margin, and the anchor/health/servo follow
//            the negotiated period as they always have. kPktEmaAlpha
//            scales 192/48000 -> 576/48000 so the servo's ~1 s average
//            stays a second of REAL time (the P-gain is time-invariant:
//            error and correction both scale with the period). No new
//            ini key, no UI row; old inis load identically. Cost: the
//            per-leg device path grows 8 ms (4->12 ms period + 8->24
//            ms cushion... the est-path line prints it live); leg
//            ALIGNMENT is frame-exact and moves with it, so the
//            calibration holds. loop_sim_v2 at 576: ratio 1.00000,
//            delay floors held, zero flow-time shorts, conservation
//            exact; harness4 S/T at 576-anchor 1152: servo settled,
//            burst drained, no flip-flop.
//    v9.5.1d OUTPUTS-ONLY, PLAIN PICKER (field-directed: v9.5.1c
//            restored the capture list -- not what "only the outputs
//            on the cable input list, no more inputs" asked for). The
//            capture-input picker now lists RENDER endpoints ONLY,
//            plain names -- no capture fill, no " -- output" tag; the
//            box shows the plain name; input_is_output defaults ON
//            (the outputs-only workflow IS output-as-source); a legacy
//            tagged entry still strips on load, so old inis keep
//            resolving exactly as they did. The engine (resolve/open/
//            guard/volume) is untouched -- dual-mode since v9.4.0;
//            harness3 K re-proves the store rule.
//    v9.3.2 THE FREEZE FIX (field: "now this freezes my screen as
//            playing above a frozen desktop). The crackle fix's worker
//            parked on the futex with a 250 ms timeout, but its seqlock
//            read loop had an exit for "fresh round" and for "engine stop"
//            and NONE for "stable but stale" -- so the first time a park
//            timed out with no new round (parallel_mix toggled off, blocks
//            under kMixCrewMinFrames, or the adaptive skip's own cooldown
//            pausing dispatches), the worker spun the read at 100% CPU: no
//            yield, no syscall, at ABOVE_NORMAL on a pinned core. Five
//            burners starve every NORMAL thread beneath them -- DWM, the
//            shell, input rendering -- while the TIME_CRITICAL audio
//            threads preempt the burners and keep playing. The fix: parking
//            is a LOOP (re-check the seq word after every wake or timeout),
//            a stable-but-stale read goes back to the park, and the
//            mid-write (odd-seq) spin yields after 1024 pauses -- no branch
//            in the worker can burn unbounded. The harness gained scenario
//            F (idle a live crew past many park timeouts, meter the
//            workers' real thread CPU: it must stay ~zero) -- on v9.3.1 it
//            burned 2212 ms over 1.5 s; on v9.3.2 it is 0 ms.
//    v9.3.1 THE CRACKLE FIX (field: "legitimately starts to crackle...
//            like some buzzing" under v9.3.0). The math was never the
//            problem (the harness proved bit-equality); the TIMING was.
//            v9.3.0's dispatch parked the workers on a CRITICAL_SECTION and
//            the audio callback woke them with WakeAllConditionVariable --
//            entering a kernel lock SHARED WITH NORMAL-PRIORITY WORKERS on
//            the RT thread, 250x/sec. That is textbook priority inversion:
//            whenever a worker held the CS (or the wake hand-off stalled),
//            the MMCSS-boosted leg1 device thread blocked in the kernel
//            behind a LOWER-priority thread; one blocked entry = one missed
//            4 ms period = one repeated/glitched period; sustained = the
//            buzz the field heard. (The estimator pool's CS+CV dispatch is
//            safe because its dispatcher is a NORMAL-priority background
//            coordinator -- never an audio thread.) THE FIX, three layers:
//            (1) THE RT DISCIPLINE -- the mix thread now NEVER enters any
//            kernel lock, never allocates, never blocks: dispatch is a
//            futex doorbell (WaitOnAddress/WakeByAddressAll on the seq
//            word, Win8+ via GetProcAddress, spin+Sleep fallback), and the
//            RT thread only ever does atomic stores plus the one wake
//            syscall. (2) THE PLACEMENT -- the five lane workers pin
//            TOP-DOWN from the machine's last LP (the estimator pool's
//            pattern: the audio core map holds LP 1..5, so the crew never
//            contends an audio core on any but the smallest machines) and
//            run at ABOVE_NORMAL: the RT threads always preempt a lane
//            worker, never the reverse. (3) THE ADAPTIVE SKIP -- when the
//            crew is not winning (32 consecutive rounds adopting < 2 of 5
//            lanes), it stands down for 32 rounds of pure serial (zero
//            crew overhead on the RT thread), then re-arms and probes: a
//            busy machine settles into a mostly-serial duty cycle instead
//            of burning the RT thread on futile syscalls. New meters in
//            the stop log (rounds / lane ADOPTS / assists / skips) -- if
//            adopts stays near zero on your machine, the crew is honestly
//            telling you the serial mix is the right engine there.
//    v9.3.0 THE MIX CREW (field-directed: "do the thing that's not done
//            yet" -- v9.2.0's deliberately-skipped half: the audio flow's
//            mix itself on the threads). Leg1's filter LANES -- the
//            center's HRTF+XTC chain, the two surround-bass biquads, the
//            two rear-comb lines, the only per-sample state machines in
//            the engine's mix -- now run CONCURRENTLY, one worker per
//            lane, on a persistent five-thread crew (the estimator pool's
//            exact park/wake pattern). THE CONTRACT HELDS: byte-identical
//            output to v9.2.0 (each lane is the same op sequence lifted
//            verbatim into mixCrewLane; the two output sums keep their
//            original expression order -- that order IS the bit-exactness;
//            lane state is snapshotted before dispatch and committed only
//            by leg1's own thread after the merge, so the single-owner
//            discipline never breaks). THE MERGE NEVER WAITS: the mix
//            thread feeds the estimator's SPSC ring and runs the LONGEST
//            lane itself (the head start), then ONE pass over the lanes --
//            landed lanes are adopted, a lane that missed is self-completed
//            inline on the same snapshot (identical ops, identical result);
//            a stalled worker costs nothing but the scan. A straggler
//            publishing an old round is ignored by the round tag; buffers
//            are only rewritten after the next dispatch, which the mix
//            thread issues strictly after its merge. FTZ/DAZ is set on
//            every worker (a lane must flush denormals exactly like the
//            serial loop). ini: parallel_mix (default ON; off = the crew
//            idles and mixCrewLeg1 IS the serial mix -- one code path, no
//            drift between builds; blocks under 64 frames also run inline:
//            the handoff would cost more than the work). The center chain
//            (cvRun) is now a pure state-in/state-out core shared by both
//            paths. Meters: g_mixCrewRounds/g_mixCrewAssists, logged at
//            engine stop ("the crew idles (N rounds, M lane assists)").
//    v9.2.0 THE AUDIO FLOW ON ALL CORES (field-directed: "Make it so this
//            runs on all cores ... I mean having the audio flow run on all
//            threads"). The flow was already five MMCSS device threads
//            (capture + one per leg) and the v9.1.3 estimator pool was
//            already "one thread per processor" -- but two things were
//            quietly false:
//            1) THE POOL ONLY KNEW GROUP 0. GetNativeSystemInfo().
//               dwNumberOfProcessors predates processor groups: above 64
//               logical processors it reports only the PRIMARY group, and on
//               Windows 10 a plain process is BORN inside that one group --
//               every CreateThread lands there no matter how many are made.
//               "One thread per processor" was really "one thread per
//               processor of group 0": a 128-LP machine ran the estimator on
//               64 of its cores. THE FIX (cpuTopoProbe): the Win7 group APIs
//               (GetActiveProcessorGroupCount + GetActiveProcessorCount per
//               group, direct kernel32 -- GetNativeSystemInfo stays the
//               fallback) count EVERY group, each pool worker pins itself
//               with SetThreadGroupAffinity (the one API that moves a thread
//               into a group the process was not born in), kCvcMaxWorkers
//               rises 64 -> 512 (the 341 ms window is 16384 samples; at 512
//               workers a slice is 32 samples -- past that, extra threads
//               buy only wakeups), and a CreateThread that fails under
//               memory pressure now TRIMS the participant set at the first
//               hole (the old code left a phantom the coordinator waited on
//               forever -- the verdict never published).
//            2) THE AUDIO THREADS COULD STACK. Five device threads, zero
//               affinity: the scheduler was free to run capture and all four
//               legs on ONE core, and under load it did. Each device thread
//               now pins to ITS OWN core at first callback (boostDeviceThread
//               grew a coreIdx: capture -> LP 1, leg1..4 -> LP 2..5 -- LP 0
//               stays with the system, where the DPC/ISR bias lives), pinned
//               AFTER the MMCSS registration so the explicit affinity is
//               final, STABLE across watchdog reopens (the replacement
//               thread lands on the same core the dead one had). The pool's
//               workers pin TOP-DOWN (total-1-i) so the background estimator
//               starts away from the audio cores; on hybrid CPUs the low LPs
//               are the P-cores, so the flow gets the fast cores and the
//               estimator the E-cores first. A failed pin leaves the thread
//               floating -- nothing else changes.
//            WHAT IS DELIBERATELY NOT DONE: the per-callback DSP is NOT
//            fanned out to the pool. At the 768-fr request (16.0 ms of
//            service) a switch's mix is ~768 frames x 8 lanes of multiply-
//            adds -- still single-digit microseconds, inline and bit-exact.
//            Waking a pool for that means a condition-variable handoff whose
//            WORST case (a worker preempted the instant it was woken) is
//            longer than the whole callback, on the real-time path, with the
//            DAC's cushion as the only shock absorber -- the classic way to
//            turn a stable engine into a crackling one. Parallelism is for
//            the WORK (the estimator's 341 ms windows); the audio flow's
//            cores are kept SEPARATE instead, which is what "runs on all
//            cores" means for a real-time engine: every core available to
//            the machine, none shared, none contended.
//            NO ini key, NO UI row. The startup log now states the pool's
//            true span ("N threads, one per logical processor across G
//            groups").
//    v9.1.9 (THIS WAS WRITTEN BY THE REAL TIDYVISION THIS TIME) MCCSS Pro Audio Priority Support
//    v9.1.8 THE BOOT CHIME WAITS FOR A WORKING DEVICE (field-directed:
//            "But I still don't hear the chime, even with enable_chime.
//            Alright, have it play just 400ms later to ensure thee device
//            even works."). THE DIAGNOSIS: the boot chime was consumed by
//            leg1's FIRST ~134 ms of device callbacks -- callbacks that
//            fire inside the device-open window (the exclusive
//            negotiation, the boot yield, the USB amp still waking) BEFORE
//            the DAC is actually producing sound; by the time real audio
//            flowed, the blip was long gone into the open black hole. THE
//            FIX: the boot arm no longer fires at engine start -- leg1's
//            own device thread arms it after it has SERVED 400 ms of real
//            callbacks (kChimeBootFr 19200 frames: the device open, the
//            DAC clocked, the amp fed), so the chime plays exactly 400 ms
//            into the working stream and is heard. A BOOT-YIELDED leg
//            counts nothing while released -- the wait starts when the
//            stream actually runs. The leg2-reopen arm is unchanged (leg1
//            is long past 400 ms by then). NO ini key, NO UI row.
//    v9.1.7 THE CHIME PLAYS ON THE MAINS (field-directed: "But I don't
//            hear the chime playing directly from the center channel
//            output when leg2's device is blank. You know what, I'm just
//            gonna have them play on the mains."). The v9.1.6 ride through
//            the input's ch3 depended on the center routing to sound, and
//            on an EMPTY leg2 the virtual-center fold's shaping (the XTC
//            subtraction, the mask blend, gain_center) ate the 134 ms blip
//            -- inaudible in the field. The chime is a UI CUE, not program
//            audio, and a cue must always sound: it is summed at LEG1's
//            DEVICE layer now, both L+R of the mains, not volume-followed
//            (the v6.2 out2 contract, moved to out1) -- independent of the
//            center routing entirely, identical with leg2 set or EMPTY.
//            The capture-side injection is REVERTED whole (capCallback is
//            the dumb fan-out again -- the idle path was bit-exact, so
//            nothing else changes), and g_chimeIdx's single owner is leg1's
//            device thread (only idx==0 loads g_chimeSel). The arm points
//            are unchanged: engine start + every leg2 reopen (3 s guard).
//            NO ini key, NO UI row.
//    v9.1.6 THE CHIME RIDES THE INPUT'S CENTER CHANNEL (field-directed:
//            "have the chime play directly on the input's center channel,
//            not on leg2"). The signature blip used to be summed at leg2's
//            DEVICE layer (sumLegExtras, out2's L+R only, not
//            volume-followed) -- which meant an EMPTY leg2 never heard it
//            at all. Now the CAPTURE callback sums the armed chime onto
//            the cable's ch3 (0-based 2) in one scratch copy of the block
//            (idle = the block is pushed untouched, bit-exact), so the
//            chime is genuinely center content: it rides leg2's device --
//            the center EQ and gain_center and the volume follower with
//            everything else -- when one exists, and the v9.1.1 virtual-
//            center fold onto the mains when leg2 is EMPTY. Ownership
//            moves with it: the capture thread owns g_chimeIdx now, and
//            sumLegExtras shrinks to the keep-alive alone (its run-based
//            path, harness-proven bit-exact, is the only path). The proof
//            meter will show the chime in 'center in' -- it IS center
//            content now. The arm points are unchanged (engine start +
//            every leg2 reopen, the 3 s flapping guard). NO ini key, NO
//            UI row.
//    v9.1.5 THE PANE IS GONE -- THE STATUS BAND + THE DIAGNOSIS DOWNLOAD
//            (field-directed: "I would like to just not have the console
//            show on the GUI at all and just have the status text on there,
//            and there'd be a 'download log for diagnosis' button that pops
//            up a generic 'save file' window showing you where to save it
//            at"). THREE pieces:
//            1) THE LOG PANE IS RETIRED WHOLE: the EDIT control, its
//               subclass painter, its buffer blit, its two CTLCOLOR
//               branches, the v9.1.2 auto-follow (its whole purpose was the
//               pane) and both drain paths are gone; the window shrinks
//               880x796 -> 880x542 (KLOG_BOTTOM 770 -> 516: the hint band
//               now sits directly under the status band). The theme's
//               cLogBg/cLog/g_brLog stay defined (applyTheme untouched) --
//               they are simply unused by any control now.
//            2) THE LOG LIVES IN THE RING: with no pane to drain into, the
//               uncapped g_logRing (v9.1.2's promise stands) is the WHOLE
//               engine history -- nothing is ever lost, health lines keep
//               their own g_lastHealth slot for the status band, and the
//               ring grows only as fast as the engine talks.
//            3) DOWNLOAD LOG FOR DIAGNOSIS: a bottom-bar-style button in
//               the freed band (560..866, opposite the keyboard hints)
//               opens the GENERIC save-file dialog (GetSaveFileNameA,
//               comdlg32 -- default name twinspeak-diagnosis.log in the
//               ini's folder), then writes the ring snapshot CRLF-normalized
//               under a small header (version, timestamp, the last health
//               line). NO ini key, NO engine change.
//    v9.1.4 LEG4 -- THE LFE FOLD TO AN EXISTING LEG (field-directed: "have a
//            leg4, specific to LFE folding to an existing leg device only,
//            where if the selected device is playing on a leg that it
//            essentially adds the LFE channel of the frame to the L and R
//            channels of that specific device. I want this, because now I'm
//            wanting my adesso to be my mains and my 2.1 surround analog
//            speakers as the rear and surround source, with leg4's device
//            being the said 2.1 surround analog speakers since all it would
//            do is basically add bass to it"). output_device4 is UN-RETIRED
//            with a new meaning: leg4 NEVER opens a device of its own (a
//            WASAPI EXCLUSIVE stream cannot open twice -- the fold is the
//            only way a shared device gets bass). At start its needle is
//            resolved and matched against the legs that are actually
//            playing, by RESOLVED endpoint id: a match to leg2 turns the
//            LFE fold on there (gain_lfe * ch4 on BOTH of the leg's
//            outputs, the center EQ's silence contract intact -- a dead ch3
//            with live LFE still passes the bass), a match to leg3 adds the
//            bass to the rears/surround device (the field's exact ask: the
//            2.1 speakers as the rear+surround source, leg4 adding the
//            sub's channel to them), and a match to leg1 is reported idle
//            (the mains already fold the LFE by design). No match -- or an
//            empty needle, or a needle that resolves to nothing (a soft
//            note in the log, never an error) -- and leg4 stays IDLE. The
//            fold target's mask opens ch4 (0-based 3) so the silence
//            compression sees a live LFE lane; gain_lfe remains the ONE
//            knob. Also in passing: the v9.1.1 route banner still said the
//            center fold was "a plain gain_center sum, no filter" -- it
//            says the virtual center now. NO new gain key, NO new ini key
//            beyond output_device4's return, the UI gains one combo row
//            (the left column reflowed: leg4 at 256, volume_endpoint 290,
//            REFRESH 318, the note 352).
//    v9.1.3 THE MASK BLEND + THE PARALLEL ROBUSTNESS ESTIMATOR + NO BOTTOM
//            (field-directed: "I want to combine HRTF and phase-shuffled
//            comb-correction by a float mask value that's calculated by
//            their own 'robust to wrong geometry' calculation, done in an
//            optimized manner (no simd, just make it parallel on all
//            threads). Also, I still see a bottom on the console. Why is
//            this though?"). THREE changes:
//            1) THE MASK BLEND: the virtual center is a blend of TWO
//               chains now -- chain A, the v9.1.1 HRTF + XTC (feedforward,
//               no poles, cannot resonate), and chain B, THE PHASE-
//               SHUFFLED COMB CORRECTION: the recursive shuffler comb that
//               inverts the phantom's acoustic comb exactly,
//                 y[n] = g*y[n - 2tau] + x[n] - x[n - tau],   g = 0.85,
//               the factored inverse 1/(1 + e^-jwt): its numerator kills
//               DC/LF by itself (no bass damage), and the regularized
//               pole lifts the acoustic nulls back flat. Both chains
//               share tau (12.48 fr) and the same two-tap fractional
//               delay; the mix thread lerps them per sample by the
//               SMOOTHED mask (one pole toward the estimator's verdict).
//            2) THE ROBUSTNESS ESTIMATOR: the mask target is computed
//               every round from the center's own recent window (up to
//               341 ms) -- THE COMB-EXPOSURE FIGURE: the max normalized
//               autocorrelation of the center across the fixed combs' own
//               periods {12, 13, 24, 25}. Content that is itself
//               comb-like at those periods (synths, metallic resonances)
//               is exactly where a fixed-geometry comb's wrong-geometry
//               exposure bites -- the figure measures that exposure
//               directly from the data path (no microphone, no geometry
//               assumptions). Exposure below 0.25 = pure chain A (the
//               sound the field approved stays the default); above 0.65
//               the shuffler blends in, up to half. THE PARALLELISM: a
//               persistent pool of one thread per processor
//               (GetNativeSystemInfo; no std::thread include, no SIMD --
//               plain partial sums over disjoint slices) computes the
//               four lag sums each round; the coordinator (which takes
//               slice 0 itself) merges the parts and publishes the
//               verdict through an atomic, generation-counted so a slow
//               worker can never pollute the next round. The center's
//               samples reach it through an SPSC ring the mix thread
//               feeds (the writer drops the oldest frame on overrun; a
//               starved ring keeps the last verdict). The pool and the
//               coordinator live and die with the engine
//               (centerVirtualInit / centerVirtualShutdown).
//            3) NO BOTTOM: the "bottom" was the CARET'S LINE -- every log
//               line ended with its own newline, so the caret lived on a
//               trailing EMPTY line, and EM_SCROLLCARET (a minimal-scroll
//               primitive) parked the view with that empty line at the
//               edge, thumb shy of the end. The append now strips the
//               chunk's TRAILING breaks and carries its own LEADING break
//               (the caret ends ON the last text line), and a follow pins
//               the view with EM_LINESCROLL clamped into range -- the
//               absolute bottom, no dead row, thumb seated. NO ini key,
//               NO UI row.
//    v9.1.2 THE PAGE-0 NOTE + THE REOPEN COLD START + THE UNCAPPED LOG
//            (field-directed, three asks in one release: "make it so
//            there's a description right below the 'launch at windows
//            startup' that tells you ..." -- the field's own text,
//            summarized by request; "account for device disconnects and
//            reconnects, as I found they can cause some weird low-sounding
//            crackling within it"; "the console text keeps cutting off. Is
//            there a console text buffer size? If so, that needs removed.
//            Also have it auto-follow to the bottom if the scrolling is 2
//            lines away to the absolute bottom"). THREE changes, nothing
//            else touched:
//            1) THE PAGE-0 NOTE: a 4-line small-font note right below the
//               startup row, the field's text summarized: empty leg2 = the
//               simulated center (the mains must be a stereo pair, the sub
//               included; the center plays via HRTF + XTC); empty leg3 =
//               the simulated surround + rears (the 0.51 ms comb rears,
//               the frequency-boosted L/R phase-inversion surround, wider
//               than the L/R pair alone can place). NO controls moved.
//            2) THE REOPEN COLD START: a disconnect/reconnect left the
//               fold's filter state holding PRE-GAP samples -- after the
//               reopen landing, the first mixed chunks smeared the stale
//               bass through the surround-bass biquad, the 0.51 ms comb
//               lines and the virtual center's XTC/HRTF lines (the field's
//               "low-sounding crackling"). landReopenedRing now flushes
//               the reopened leg's OWN state (leg1: the surround bass +
//               the rear comb + the virtual center; leg2: the center EQ)
//               -- the first post-gap mix starts cold: a hard cut at the
//               gap, never a smear. The keep-alive's per-leg phase index
//               survives reopens by design (phase-continuous, no click);
//               yields ride the same watchdog path and are covered.
//            3) THE UNCAPPED CONSOLE + THE AUTO-FOLLOW: the text history
//               had TWO caps -- the tlog ring trimmed itself at 64 KB
//               (text lost while the window is closed/tray-only) and the
//               pane's v8.4.19 A/B rotation DELETED the oldest half every
//               64 KB (the visible "cutting off"). BOTH are retired: the
//               ring grows unbounded, the pane is one append-only history
//               (g_logA/g_logB are gone whole; every append is the same
//               WM_SETREDRAW-batched end-insert). Before each append the
//               pane measures its own scroll (first visible line vs the
//               wrapped line count and the client height): within TWO
//               LINES of the absolute bottom, the append scrolls to the
//               bottom (the old always-follow); scrolled UP, the view is
//               left exactly where the user parked it. NO engine change,
//               NO ini key, NO UI row beyond the note's own text.
//    v9.1.1 THE VIRTUAL CENTER -- THE HRTF + XTC FOLD (field-directed: "Also,
//            if leg2 is blank, I would want the center channel be folded to
//            the mains too, just with an HRTF Convolution + Crosstalk
//            Cancellation (XTC)"). The plain mono center fold (the in-head
//            phantom: the same cf on both mains) is REPLACED -- leg2 empty
//            now folds ch3 onto the mains through a virtual 0-degree center
//            speaker, built from two pieces:
//            1) THE CROSSTALK CANCELLATION (the shuffler canceller): y = x
//               - a * hp(x[n - 0.26 ms]), a = 0.70. The speaker pair's own
//               acoustic comb (D + C*e^-jwt -- the thing that makes a
//               phantom sound in-head) is pre-notched, so the acoustic sum
//               at the ears lands flat and only the second-order residual
//               (1 - a^2*e^-2jwt) remains. 0.26 ms is the crosstalk delay
//               of a +-30-degree triangle (12.48 frames at 48 kHz -- the
//               rear comb's first-order fractional-delay pattern, taps 12/
//               13 at 0.52/0.48). The SUBTRACTED branch is highpassed at
//               700 Hz (RBJ, Q 0.707) -- band-limited XTC: the cancellation
//               never touches dialogue bass, where the phantom is harmless
//               and exact cancellation is physically impossible (C == D).
//            2) THE HRTF CONVOLUTION: a synthesized 0-degree kernel -- the
//               direct impulse, the concha wall tap (+0.30 @ 0.125 ms,
//               which interferes into the ~4 kHz frontal notch), the
//               pinna's secondary (-0.22 @ 0.354 ms) and a small torso tap
//               (+0.10 @ 0.625 ms), normalized to unit DC. TRUE FIR
//               convolution over a 32-frame line, executed across its four
//               nonzero taps. It is NOT a measured KEMAR IR -- it is the
//               minimal frontal-spectrum kernel; gain_center still owns the
//               level. The output lands on BOTH mains (symmetric at 0
//               degrees: no image shift, the image stays dead center --
//               only the timbre and the externalization change).
//            CONTRACT: the ch3 lane gates the chain lane-by-lane (an
//            all-zero block RESETS the HP state and both lines and
//            contributes exactly zero, g*0 = 0), and a skipped bit-zero
//            block flushes it (centerVirtualFlushZ, the v8.5.1 pattern).
//            With leg2 SET the branch never runs (bit-identical to v9.1.0);
//            with ch3 silent the terms are exact zeros. NO new ini key, NO
//            UI row.
//    v9.1.0 THE REAR COMB FOLD + THE SUPER-WIDE SPLIT (field-directed, after
//            the first v9.1.0 microphone-calibration line was undone whole:
//            "I found that you could just add a 0.51ms delay for the whole
//            comb folder specific to your rear channels only if your leg3
//            device is blank. So, I'd like that instead. And also, if leg3's
//            device is not blank, then the surround channel should route to
//            the mains (with the phase filter, as mentioned) at 60% volume
//            because the dedicated rear speaker would do most of the work
//            for you, but also routing the surround to the dedicated rear
//            speakers at 60% volume as well, to get that full super wide
//            effect ... on equalizer APO you could in theory make a comb
//            filter of 0.51ms and get the same rear effect coming from my
//            mains as the simulation part where leg3's device is blank").
//            TWO behaviors, nothing else touched:
//            1) THE REAR COMB FOLD (leg3 EMPTY): the rear fold's term no
//               longer lands direct -- it runs through a FEEDFORWARD COMB,
//               y = x + x delayed by 0.51 ms, the exact EQ-APO recipe that
//               produces the rear effect from the mains alone. 0.51 ms is
//               24.48 frames at 48 kHz -- a first-order fractional delay
//               (the 24- and 25-frame taps, lerped 0.52/0.48; no resampler,
//               no pitch path -- a per-lane two-tap filter with one shared
//               write cursor). REAR CHANNELS ONLY (ch7 RL / ch8 RR; the
//               surround's wide fold is untouched) and EMPTY-LEG3 ONLY (a
//               real rear device carries the rears natively, no comb
//               anywhere). Feedforward means a lane drains itself in 25
//               frames -- no ringing -- but the silence contract holds
//               lane-by-lane anyway: an all-zero rear lane RESETS its line
//               and contributes exactly zero (g*0 = 0), and a skipped
//               bit-zero block flushes both lines (the v8.5.1 flush
//               pattern, rearCombFlushZ). Where the comb is inactive the
//               terms are 0.0f * 0.0f = +0.0f and x + 0.0f = x: every other
//               path stays byte-identical to v9.0.2.
//            2) THE SUPER-WIDE SPLIT (leg3 SET): the surround fold is no
//               longer leg3-exclusive -- the sides (ch5 SL / ch6 SR) fold
//               onto the MAINS with the v8.4.27 matrix phase trick at 60%
//               (kSurroundSplit x gain_sl/gain_sr: the phase filter, since
//               the dedicated rear speaker does most of the work), AND the
//               sides still ride the rear device's own outputs at 60%
//               (kSurroundSplit x gain_rl/gain_rr, the v8.4.6 side fold
//               scaled) -- surround plays on BOTH at once, the full super-
//               wide effect. The surround bass restore follows: its lane
//               scan drops the g_rearFold condition (the filter serves the
//               surround wherever the surround plays), and leg1's mask
//               opens ch5/ch6 in BOTH cases (the rear slots ch7/ch8 still
//               open only on an empty leg3). The rears themselves keep
//               their full knob on leg3 and NEVER comb there. NO new ini
//               key, NO UI row.
//    v9.0.2 THE THREE-LINE STATUS BAR (field-directed: "I need the status
//            text (the one saying 'engine started') to show 3 lines instead
//            of one"). The GUI status band is three 18px rows now: row 1
//            the engine state ("engine stopped/started/RUNNING/stopping"),
//            row 2 the health front four (raw1 | raw2 | vol | off), row 3
//            the health back four (short | evict | drift | err) -- the old
//            single line appended all of it and clipped past ~106 mono
//            chars. The band grows 18 -> 54 px (y 458..512), the log pane
//            moves 480 -> 516 with KLOG_BOTTOM 734 -> 770, the client grows
//            760 -> 796 (the min==max track and the DPI ledger follow the
//            same constants). Short one-off texts ("ini saved") land on
//            row 1 alone; each row ellipsizes at the band edge, never a
//            hard cut. Drive-by: the console frame rect around the pane
//            still drew v8.4.19's 114px height -- it hugs the pane's full
//            254px now, exactly as its own comment always claimed.
//    v9.0.1 THE WASAPI-ONLY ENGINE + THE CONSTANT BUFFER SIZE AGAIN + THE
//            3-LINE STATUS + THE FIXED WINDOW (field-directed: "I'd just
//            remove WDM-KS from c++ and find any issues that could
//            potentially ruin the audio flow's perfect state, like a lag.
//            Just something minimal that would make it turn into the optimum
//            state that it is. I favor a constant buffer size again. Make
//            this v9.0.1." -- then, same session: "make the console status
//            have three lines instead of just one"; "I don't want the
//            console to cut off anymore. I want it so the text is always
//            culled down to the precise line number"; "Also make the window
//            unresizable too."). FIVE changes, nothing else touched -- the
//            mix, the mask fan-out, the delay prefills, the keep-alive and
//            the center/surround EQs are byte-identical to v8.5.1:
//            1) WDM-KS IS REMOVED WHOLE: the KsCreatePin/WaveRT pin block,
//               the pacing thread, the lapse guard, the backendN keys and
//               their one-time migration, --list-ks and every KS branch in
//               the boot / watchdog / yield / start / banner / devbuf paths.
//               WASAPI EXCLUSIVE (miniaudio event mode, "Pro Audio") is the
//               ONE transport. backendN lines in an old ini are read-and-
//               ignored like every other retired key (they load clean), and
//               endpoint volume pinning applies to every leg again -- there
//               is no pin that bypasses the endpoint any more. The v8.0.0
//               kernel-loop bet (a register-paced deadline the scheduler
//               cannot miss) is retired with it.
//            2) THE CONSTANT BUFFER SIZE AGAIN: the engine asks for FRAMES,
//               not a millisecond hint -- kOutPeriodFrames 128 x 3 periods
//               on EVERY WASAPI leg (the v8.4.24 field-validated geometry:
//               a 2.67 ms switch, ~375 switches/s, a 384-fr / 8.0 ms
//               exclusive buffer). Every leg runs the same CONSTANT bite
//               regardless of what each driver would round a 1 ms hint to,
//               and the event-mode cushion (the two periods the DAC still
//               holds when the event fires, 5.3 ms) equals the KS write
//               lead it replaces -- a late service has the SAME margin
//               before the DAC grazes the edge, without a pacer thread to
//               feed. The anchor/ring math (2 x the negotiated period) and
//               the exclusive-buffer alignment path are unchanged; only the
//               REQUEST is constant now.
//            3) THE DEAD LASTBLOCK COPY: bufferSwitchFill no longer saves
//               each switch's tail into lastBlock -- its only consumer was
//               the KS lapse guard's re-prime, which is gone with the
//               backend. One memcpy + bookkeeping per switch removed from
//               the hot path; the fields stay (lastCap/lastN/haveLast keep
//               the Leg layout) but are inert. NO new ini key, NO UI row.
//            4) THE THREE-LINE CONSOLE STATUS, NEVER CUT OFF: the single
//               \r health line is retired on the console; the same fields
//               paint as a three-line block -- line 1 the buffers (raw1/
//               raw2/vol), line 2 the clocks (off/drift/err), line 3 the
//               faults (short/evict) -- culled to the LIVE console width
//               (whole fields drop, least important first, never a mid-
//               field cut, never a wrap), redrawn in place at its anchor
//               row, exactly three lines at every width including 80 cols.
//               Event lines (reopen, warden, hint) land above the block;
//               the next tick re-anchors below them. The GUI status bar
//               keeps its ONE line and twinspeak.log keeps the 10 s single
//               line -- both byte-identical to v8.5.1 (the "raw1 " prefix
//               contract and grep-ability stand). g_logGen counts every
//               print under g_logCS for the re-anchor test.
//            5) THE FIXED WINDOW: WS_THICKFRAME and WS_MAXIMIZEBOX are off
//               the control window's style -- a classic fixed-size frame
//               (thin border, caption, minimize + close; no resize edges,
//               no maximize, no snap, no caption-double-click). The
//               WM_GETMINMAXINFO min==max track (v7.5.3c stood it down for
//               the resize test) returns, pinned to the designed client
//               size at the current DPI; WM_DPICHANGED re-derives the
//               scale and sizes the window itself, so a monitor change
//               still lands the right frame. Tray surrogate untouched.
//    v8.5.1 THE SURROUND BASS RESTORE (field-directed: "add a sort of 200hz
//            bass boost taking from the original audio with a 2db boost to
//            the audio phase specific to the two surround channels ... the
//            audio phase effect thing makes it sound hollow and I want that
//            patched"). THE DIAGNOSIS: the v8.4.26/27 wide surround fold is
//            the matrix-encoding phase trick -- each surround feeds its own
//            side in-phase and the OPPOSITE side inverted at half gain --
//            and the inverted copy partially CANCELS the surround's own
//            bass at the seat (bass is omnidirectional and the polarity
//            survives the air path at 200 Hz: the two speakers sum
//            coherently to ~0.5x, a ~6 dB dip in the surround's low band --
//            THE HOLLOW). THE PATCH: new surround_bass keys -- an RBJ
//            peaking biquad (default 200 Hz, +2.0 dB, Q 0.8, ON) run on
//            ch5/ch6's ORIGINAL pre-trick samples BEFORE the fold; ONE
//            filter feeds BOTH fold paths (own side and cross) so the
//            matrix ratios stay exact. The center EQ's silence contract,
//            per lane: an all-zero surround block RESETS its filter and
//            never feeds it, so a silent lane still contributes exactly
//            zero (the fold stays bit-exact on silence); off = the
//            bit-exact fold. Fold-path only: with a rear device set the
//            surround plays natively -- no trick, no hollow, no boost.
//            NO UI row.
//    v8.5.0 THE FOLD THAT FINALLY FOLDS + THE SURROUND GAINS
//            (field-directed: "I have the output leg3 device name set to
//            be empty and the rear and surround channels are not folding
//            to the mains (leg1) by their left and right ... include a new
//            gain_sl and gain_sr (surround volumes) just so I have a
//            second four-element compacted group below the first one with
//            the l/r/rl/rr"). (1) THE FOLD-FLAG BOOT-ORDER BUG -- THE
//            ACTUAL LEAK: g_rearFold was read from g_leg[2].disabled
//            BEFORE the flag was ever assigned (the assignment sat 20
//            lines below), so the fold was born false forever and the
//            rear/surround channels never folded to the mains regardless
//            of the ini. The flag is now read AFTER the assignment.
//            (2) THE REARS JOIN THE FOLD: an empty leg3 folds RL (ch7)
//            direct onto L and RR (ch8) direct onto R -- the rears' own
//            specific type -- plus the surrounds (ch5 SL, ch6 SR) folding
//            WIDE (in-phase on their own side, inverted at half gain on
//            the opposite side -- the matrix-encoding phase trick). (3)
//            THE SURROUND GAINS: new gain_sl/gain_sr keys scale the
//            surround channels wherever they play (leg3's own mix and the
//            mains fold), and the GAIN column gains a SECOND compacted
//            quad -- gain_lfe / gain_center / gain_sl / gain_sr -- below
//            the first. NO UI row beyond the quad itself.
//    v8.4.27 THE WIDE SURROUND FOLD + THE 287 HZ PICK (field-directed:
//            "fold the rear and surround onto the mains (l and r) if leg3
//            [is empty] ... the rears get their own specific type and the
//            surround gets the wide stuff ... have the default center eq
//            frequency be 287 instead"). (1) THE FOLD TAKES THE REARS TOO:
//            an empty leg3 folds RL (ch7) direct onto L and RR (ch8)
//            direct onto R -- the rears' own specific type. (2) THE WIDE
//            SURROUND: SL (ch5) and SR (ch6) fold with the matrix-encoding
//            phase trick -- in-phase on their own side, INVERTED at half
//            gain on the opposite side -- so the surround pushes outward
//            instead of smearing the front image. (3) The default center
//            EQ frequency is 287 Hz. NO new ini key, NO UI row.
//    v8.4.26 THE FLOOR GUARD, EVERY LEG + THE REAR FOLD (field-directed:
//            "on vlc, I got hit with this staticey noise whenever the
//            center channel started actually playing there ... whenever
//            the leg3's audio device is blank, it should automatically
//            fold onto the mains (no delaying, just have it so you
//            basically recreate matrix encoding effect for both surround
//            left and surround right)"). (1) THE FLOOR GUARD, EVERY LEG:
//            the log caught leg2's ring riding 0-4 ms with troughs at 0.0
//            (raw2 = 0.0) -- the servo's +-5 ms dead-band tolerated a
//            margin BELOW the device-buffer floor, and the starved
//            switches played silence holes INTO the center content the
//            moment it got loud enough to hear (the staticey noise on
//            VLC's center). The floor guard now runs for EVERY leg: a
//            margin at/below the device-buffer floor takes the pad budget
//            immediately, 5 ms over takes the bite -- the servo keeps
//            tracking leg1 above the floor, and the floor itself can
//            never starve. (2) THE REAR FOLD: an EMPTY leg3 folds the
//            surround onto the mains -- SL onto L, SR onto R at
//            gain_rl/gain_rr, the LFE fold's pattern with no delay -- so
//            the surround content plays through the fronts (the
//            matrix-encoding effect) with no rear device at all. The
//            first mask opens ch5/ch6 for leg1 when the fold is active.
//            NO new ini key, NO UI row.
//    v8.4.25 THE PROOF METER (field-directed: "Even then, I still get the
//            center channel l+r automatic l+r mono mix if said center's
//            zero. Why is this so complicated?"). The center leak was never
//            twinspeak's code -- the mask provably delivers only ch3 to the
//            S5, and the phantom lives in the CAPTURED ch3 itself:
//            audiodg's stereo->8ch channel matrix (FC = (L+R)/2) on the
//            cable's shared playback side, written BEFORE twinspeak's
//            capture reads it. No engine-side mask can subtract a signal
//            the engine never received separately. THE METER: the peak
//            |ch3| of the raw captured data is measured pre-volume
//            pre-mask on every leg1 chunk and reported every 10 s
//            ('center in'): 0.0 = the cable's ch3 is genuinely silent (any
//            L+R heard on the center is NOT in twinspeak's data path);
//            nonzero with a stereo-only stream list = audiodg's matrix
//            phantom, named by the v8.4.24 streams window. THE KILL is one
//            Windows setting outside twinspeak: the cable's endpoint
//            format -> stereo (Sound panel -> Line 1 -> Advanced -> 2ch
//            48000 Hz) -- audiodg then mixes stereo->stereo (no matrix)
//            and VAC zeroes the unused channels into the 8ch capture.
//    v8.4.24 THE STREAM WINDOW + THE NEVER-ZERO WOBBLE + THE 128x3 BITE
//            (field-directed: "I want to just access all of the streams
//            active right now that are coming from the input and basically
//            keepalive all of the output's channels by 20hz with 0.1%
//            volume whilst also making it so that a single keepalive
//            sample never lands at a 0 (if it does, land it at a 1) ...
//            I would now like a kOutPeriodMs of 1 instead of 4 because now
//            I want 128 fr x 3"). (1) THE STREAM WINDOW: every 10 s the
//            health tick enumerates the ACTIVE audio sessions on the
//            cable's playback endpoint (pid per session) -- the streams
//            audiodg is mixing into the cable this second. THE PHANTOM
//            EXPLAINED: the mask faithfully delivers what the cable
//            carries, and the cable's ch3 carries audiodg's stereo->8ch
//            channel matrix (FC = (L+R)/2) for every stereo app stream --
//            the transport (WDM-KS/WaveRT) is not the upmixer; audiodg's
//            shared-mode matrix is, on the cable's playback side. The
//            stream list names the sources, so an L+R ghost in ch3 traces
//            to the exact app producing it. THE SOURCE-SIDE KILL: set the
//            cable's Windows endpoint format to stereo (Sound panel ->
//            Line 1 -> Advanced -> 2ch 48000 Hz) -- audiodg then mixes
//            stereo->stereo (no matrix) and VAC zeroes the unused channels
//            into the 8ch capture. (2) THE NEVER-ZERO WOBBLE: the
//            keep-alive table's exact zero-crossing samples (two per
//            cycle) are bumped to one s16 LSB -- a driven output never
//            carries an exact-zero sample for any silence detector to key
//            on. (3) kOutPeriodMs back to 1 and the KS bite 128 fr x 3
//            (loop 384, lead 256) on the same 100 ns poller. NO new ini
//            key, NO UI row.
//    v8.4.23 THE MASK-COPY-MASK FAN-OUT (field-directed: "make sure that
//            there are copies of the input 8-channel audio data for every
//            single device you're sending the data to so that there's no
//            possible upmix risk and no staticey crackling ... No more
//            dithering, too. And no more of that center gate too, since it
//            has one massive flaw (only detecting zero samples and not
//            accounting for other games having complex noise which it
//            mistakes as no center gate) ... I would now like 4ms frame
//            callback on the same most responsive poller"). THE ARCHITECTURE:
//            each leg's raw ring is the private copy of the whole 8ch
//            capture; the switch MASKS the popped chunk to the leg's own
//            channels (leg1: ch1+ch2 (+ch4 for the LFE fold, +ch3 for the
//            center fold on an empty leg2); leg2: ch3; leg3: ch5-8), the
//            mix copies the kept channels into the stereo output, and the
//            SECOND MASK is the output itself -- every device stream is
//            requested 2ch L+R, so no channel conversion can exist anywhere
//            downstream (no upmix risk by construction). RETIRED with it:
//            the center gate, the lane gates and their device-layer
//            verdicts, the upmix guard (the field's "complex noise"
//            false-positive flaw), and the TPDF dither (v8.4.22 -- the
//            masked pipeline has no truncation-structure problem to hide).
//            The 4 ms frame callback: kOutPeriodMs 4 (the WASAPI request)
//            and the KS bite 192 fr x3 (loop 576, lead 384) on the same
//            100 ns poller. The anchor scales with the real device buffer
//            (2 x the negotiated period). NO new ini key, NO UI row.
//    v8.4.22 THE PAPER CRINKLE, KILLED TWICE (field-directed: "I still
//            hear crackling coming from specific types of sound. It's
//            like a paper crinkling type sound except it's distortion ...
//            whenever twinspeak mixes ambient sky noise with another
//            game's scroll sound that it distorts really badly ... I
//            think this only happens on the center channel. Although,
//            how do you disable that windows upmix I get to begin with
//            so I don't have to do that center gate anymore?"). TWO
//            mechanisms, both fixed: (1) THE GUARD'S FALSE POSITIVES --
//            the log showed the upmix guard ENGAGING with coefficients
//            that SWUNG per block (1.84/0.13 -> 0.45/0.70 -> 2.00/1.54
//            within a minute): the true engine phantom is a FIXED matrix
//            (its fit recovers the same a/b every hit), so those swings
//            were GENUINE game center content falsely matching the
//            fingerprint -- and every false engagement hard-zeroed the
//            center mid-sound (the paper-crinkle chop). A hit now
//            engages only when the fit is STABLE against the previous
//            hit (|a-a'| <= 0.15 && |b-b'| <= 0.15): the fixed phantom
//            engages on the second consecutive hit (~2 ms -- still the
//            moment it is detected), swinging content never engages at
//            all. (2) TPDF DITHER for 16-bit device legs: the mix
//            pipeline is f32 and miniaudio's f32->s16 conversion
//            truncates -- the error is correlated with the signal, and
//            at volume_follow's reduced levels it reads as paper
//            crinkling on quiet sounds (the S5 negotiates 16-bit; leg1's
//            24-bit never crinkled). Two uniform draws summed, +-1 LSB
//            of the s16 target, applied after the mix on non-skipped
//            chunks: the truncation error decorrelates into benign
//            broadband noise ~-90 dBFS. (3) THE UPMIX KILL SWITCH: the
//            cable's playback endpoint runs its SysFx chain (Speaker
//            Fill et al) which spreads stereo app streams INTO the
//            phantom -- PKEY_AudioEndpoint_Disable_SysFx is now written
//            to the cable's playback endpoint once per engine start (the
//            Sound control panel's "Disable all enhancements" checkbox,
//            automated; the manual path remains). The upmix guard STAYS
//            -- it is still the only thing that can kill the basic
//            engine matrix phantom (FC = (L+R)/2), but it now does so
//            without touching genuine center. NO new ini key, NO UI row.
//    v8.4.21 THE QUIET-WINDOW DRIFT CORRECTION + THE TRAY DIES WITH THE
//            PROCESS (field-directed: "have a drift correction method
//            that doesn't cause any crackling whatsoever ... upon exit
//            the system tray icon just gets killed along with it so
//            there aren't so many whenever you open up system tray ...
//            they're all stale from last sessions"). (1) THE
//            QUIET-WINDOW DRIFT CORRECTION: a LATE bite is now ARMED by
//            the guard/servo (biteDue) and EXECUTED by the switch loop
//            only inside a digital-silence window -- the chunk whose mix
//            produces zero (leg0: the whole 8ch block bit-zero; the
//            gated legs: their own lane verdicts). A skip inside
//            silence is bit-silent and cannot click. The valve: past
//            10 ms of accumulated drift (2 x the bite) the drop
//            executes regardless -- 10 ms of desync is worse than one
//            gentle skip per hours of continuous content. The EARLY
//            pad stays immediate: a held sample cannot click, and it
//            is the anti-starvation tool. Also fixed in passing: the
//            master's EARLY pad budget armed but was never delivered
//            (the v8.4.20 signature change) -- masterDepthGuard now
//            returns the pad like the servo. (2) THE TRAY DIES WITH
//            THE PROCESS: logoff/shutdown kill the process without
//            WM_DESTROY, and every such session left a stale icon
//            behind -- the field's tray full of dead twinspeak icons.
//            WM_ENDSESSION removes the icon first (both the panel and
//            the tray surrogate share the handler), the console
//            control handler removes it on CTRL_SHUTDOWN/CTRL_LOGOFF,
//            and atexit(trayRemove) is the belt for every other normal
//            exit. NO new ini key, NO UI row.
//    v8.4.20 THE REFERENCE IS LEG1 AGAIN (field-directed: "I would just go
//            back to having the cable clock be leg1, because I think the
//            mains are the better choice of matter anyway ... you're
//            syncing against an existing hardware device's clock (which
//            has this crystal built inside it anyway)"). The v8.4.17
//            cable-clock pinning is REVERTED: the CABLE's shared-mode
//            "clock" is audiodg's soft mix schedule -- no crystal, all
//            jitter -- while LEG1 is an existing hardware device with a
//            real crystal inside it, and the mains are the anchor the
//            ears calibrate against. The two-mechanism split returns:
//            masterDepthGuard owns LEG1's ring depth (bloat + the mains'
//            own drift), and syncToFirst is RESTORED for the slaves --
//            sync to LEG1's boundary with v8.4.15's delay-neutral metric
//            (each leg subtracts its own delay), v8.4.16's bite-only
//            corrections, v8.4.13's no-baseline error, v8.4.19's pad
//            budget on the EARLY side, and no re-latch anywhere. The
//            v8.4.14 deferred landing lands a slave at leg1's real
//            backlog + its own prefill (floored at its device-buffer
//            anchor). The WaveRT note stands: the cable runs the WaveRT
//            port driver (the field's choice -- WaveCyclic is the deep
//            blip-crackle), so the capture hint's WaveRT advice is the
//            confirmation, not a fault. NO new ini key, NO UI row.
//    v8.4.19 THE OFFICIAL POLISH (field-directed: "surprisingly enough,
//            that's all I want to fix for a full official polish").
//            THREE pieces: (1) THE PAD BUDGET -- the center crackle was
//            the EARLY pad refilling only ~47 frames per 2 s at the
//            field's 48-frame WASAPI callbacks (the hold-region clamp
//            caps a pad at frameCount-1), which the Realtek-vs-cable
//            sink (~500 ppm) cancelled exactly -- the ring sank under
//            its own prefill ("it's reading 60ms as the baseline at
//            minimum") and the content crackled at the troughs. One
//            EARLY bite is now a 240-frame PAD BUDGET delivered across
//            consecutive switches: 5 ms/s of refill, five times the
//            sink -- the floor recovers in seconds and the budget
//            stands down. (2) THE TWO-BUFFER CONSOLE: the log pane's
//            history lives in two string buffers -- A (older) and B
//            (newer); appends land in B, and when B passes its cap A is
//            DELETED and B moves into A's slot (a pointer move -- the
//            first element is set to the second), B starting empty: the
//            earliest text dies with the rotation, exactly like a
//            command prompt shedding its oldest rows. The edit's text
//            is rebuilt only on a rotation; between rotations an append
//            is the cheap end-insert. (3) THE LOG PANE GREW 140 px
//            (client 620 -> 760, the pane 114 -> 254 -- same watermark
//            band below), and the CONFIGURATION tab's description is
//            the tick-test prep note: "We recommend you wait 10 seconds
//            before doing the tick test to prepare the audio buffer
//            preload for accurate latency compensation measurements
//            between each audio device." NO new ini key, NO UI row
//            beyond the note's own text.
//    v8.4.18 THE ANCHOR IS THE DEVICE BUFFER (field-directed: "I want to
//            erase that 10ms delay" -- after seeing raw1 ride 71.7-75.7
//            over delay1_ms = 68). The flat 10 ms anchor (capture delivery
//            + device buffer + slack) is replaced by the LEG'S REAL DEVICE
//            BUFFER: L.anchorFrames = 2 x the negotiated period -- 192 fr
//            = 4.0 ms on the field's WASAPI legs, 768 fr on a KS leg --
//            set once at ring init. THAT buffer is the sound card's own
//            pre-load and the floor physics allows: a margin-0 pipeline is
//            the DAC reading silence (the "crossed into stale audio"
//            static), so 4 ms is the honest minimum, not a chosen one.
//            The 6 ms of former slack is erased: the guard's band is now
//            [device buffer, device buffer + 5 ms] -- LATE bites above it,
//            the EARLY pad at the floor itself (over <= 0), so a leg can
//            never sink under its card's appetite. raw1 = 68 + 4-9 ms with
//            delay1_ms = 68; the start trim and the reopen landing target
//            the same floor. NO new ini key, NO UI row.
//    v8.4.17 EVERY LEG SYNCED TO THE CABLE CLOCK (field-directed: "Why
//            would I sync each leg to the cable clock instead of to leg1?
//            Yes, it's what I'd want, but how come? I would most
//            definitely implement this to the c++ to remove the need to
//            account for delayNms values manually."). The cross-leg servo
//            (syncToFirst) and the master-only depth guard are MERGED
//            into ONE depthGuard that runs for EVERY leg: each leg pins
//            its own play boundary to THE CABLE CLOCK -- freshest capture
//            minus (its own delay + the 10 ms anchor) -- by dropping
//            (late) or held-sample padding (early) in 5 ms warden bites.
//            WHY: leg1's boundary was only ever a proxy for the cable
//            with leg1's own drift and margin noise folded in -- the
//            servo imported both into every slave's error and coupled the
//            corrections (a master bite forced slave bites). The cable is
//            the content; each leg now corrects only its own hardware's
//            drift, once, independently, and the inter-leg sync the servo
//            chased falls out BY CONSTRUCTION (two legs at the same
//            anchor are separated by exactly delay1 - delay2). THE DELAY
//            ACCOUNTING SHRINKS TO ONE LOCAL SUBTRACTION PER LEG in one
//            function -- the cross-terms behind the v8.4.12 landing bug
//            and the v8.4.15 servo bug cannot be written anymore. The
//            reopen landing lands every leg at its OWN delay + anchor (no
//            cross-leg read), leg1's master specialness is gone (a
//            yielded or hung leg1 freezes nothing), syncToFirst /
//            kSyncSettleMs / kSyncRefDeadMs / kDepthDeadbandFr are
//            deleted, and the EARLY pad now self-heals a fast crystal's
//            shallow ring on every leg instead of starving it. Trade:
//            inter-leg offset tolerance is the 5 ms bite dead-band --
//            inaudible between speakers. NO new ini key, NO UI row.
//    v8.4.16 THE WIDE NUDGE IS RETIRED (field-directed: "I see the center
//            channel crackling ... I would legitimately remove the
//            16-sample drift corrector and see what happens. Because at
//            this point it's probably causing the crackling"). CONFIRMED,
//            and it was worse than suspected: the nudges corrected EVERY
//            100 ms window against an err that carries the two rings'
//            capture-burst PHASE jitter -- both rings eat identical
//            capture bursts, each device pops on its own cadence, so the
//            delay-neutral margins' difference wanders several ms with
//            ZERO clock drift -- and the 0.25 ms dead-band let every
//            wander through: up to ten 333 us skips a second, on the
//            center (the only active servo leg). THE WIDE NUDGE (v8.4.9)
//            IS GONE, from the servo AND the master's depth guard (same
//            path, same crackle, on the mains): corrections are the
//            WARDEN BITE ONLY -- a 240-frame (5 ms) drop or held-sample
//            pad, at most one per 2 s, taken only when TRUE drift has
//            accumulated past 5 ms. At realistic ppm rates that is one
//            gentle correction every many minutes; between bites the
//            inter-leg offset rides at most ~5 ms -- far inside what two
//            speakers resolve. kSyncNudgeMs survives as the servo's LOOK
//            window; kSyncNudgeFr/kSyncDeadBandFr are gone. NO new ini
//            key, NO UI row.
//    v8.4.15 THE DELAY-NEUTRAL METRIC + THE STALL RESYNC RETIRED + THE
//            REALTIME PRIVILEGE ENABLE (field-directed: "Make sure that
//            leg1, leg2, and leg3 all be subtracted by their individual
//            delays (delay1_ms, delay2_ms, and delay3_ms) ... so that
//            measurements are accurate ... I don't want a device being
//            silent to reopen (if at all) ... make setting the process
//            priority to real-time work"). (1) THE DELAY-NEUTRAL METRIC:
//            the user set delay1_ms = 68 and watched raw2 climb to
//            roughly 68 -- CONFIRMED in code: the servo's raw seqTail
//            difference included the MASTER's calibration delay, so it
//            read the center 68 ms early and padded raw2 up to the
//            mains' DELAYED boundary -- the calibration defeated by its
//            own servo. The error is now measured between the UNDELAYED
//            boundaries: each leg's seqTail is shifted forward by its
//            own delay (leg1 = delay1_ms, leg2 = delay2_ms, leg3 =
//            offset3_ms), i.e. err = (depth2 - delay2) - (depth1 -
//            delay1) -- the backlogs ABOVE the configured delays, the
//            prefills untouched. The depth guard and the reopen landing
//            already measured delay-subtracted; the servo was the last
//            delay-contaminated meter. (2) THE STALL RESYNC IS RETIRED:
//            a starved leg plays the keep-alive through the hole and a
//            silent stream loses nothing -- the 3 s starvation reopen
//            was pure churn (the ding, the restart window, the landing).
//            The heartbeat WATCHDOG still reopens a thread that stopped
//            SWITCHING entirely (a dead device never returns alone); a
//            leg that merely starves rides the next capture burst.
//            (3) THE REALTIME PRIVILEGE: SeIncreaseBasePriorityPrivilege
//            is now explicitly ENABLED before SetPriorityClass -- the
//            privilege is often held-but-disabled at launch, which made
//            REALTIME refuse even under an administrator. NO new ini
//            key, NO UI row.
//    v8.4.14 THE DEFERRED REOPEN LANDING (field-directed, with the log:
//            "Just heard a second ding which raised raw2 to 43. This is
//            getting me suspicious."). The ding is the reopen chime
//            (armChime fires on every leg2 reopen); the 43 was the
//            v8.4.12 landing being UNDONE: dropReopenBacklog trimmed the
//            ring to its anchor AT REOPEN TIME, but the new device takes
//            hundreds of ms to actually start consuming, and in that
//            window the capture kept pushing and refilled the ring back
//            toward its cap -- the field log's own sequence (stall resync
//            + watchdog reopen on the S5, then "sync out2: 2064 fr late"
//            = exactly 43 ms, mid-grind). The first pop saw ~160 ms of
//            backlog and the servo spent ~25 s grinding it. THE FIX: a
//            reopen only MARKS the leg (relandPending); the NEW device
//            thread lands its own ring at its FIRST buffer switch
//            (landReopenedRing, called from bufferSwitchFill) -- the
//            discard and the first pop are one instant apart, nothing can
//            refill in between, and the landing target is the servo's own
//            (r2 = max(r1, anchor) + own prefill), floored at the depth
//            guard's 10 ms anchor so the restart's first fill cannot
//            starve on a capture gap. NO new ini key, NO UI row.
//    v8.4.13 NO BASELINE (field-directed, eight idle minutes + one glance:
//            "I do see a slow creep in delay on both raw1 and raw2 ... raw1
//            is at 8 and raw2 is at 12-16 ... I just saw raw2 jump to like
//            70 after raw1 went to 11 and then 7. This is suspicious."). raw2
//            PARKED at raw1 + ~60 ms while the servo sat silent was the
//            settle latch -- the LAST acceptance path v8.4.12 missed: two
//            seconds after any reopen it captured whatever off happened to
//            be, and if a burst (or the tail of a grind -- 60 ms takes ~10 s
//            at the warden's 5.7 ms/s) was still in the rings, the bloat
//            became the servo's TRUTH: it then defended raw2 = raw1 + bloat
//            with pads and drops like any other calibration. The baseline
//            also random-walked up a few ms per event -- the raw2-4-8-ms-
//            over-raw1 creep. THE FIX: syncBase/kSyncUnlatched are RETIRED
//            whole -- the servo's error IS the measured offset now (err =
//            off); the settle gate is a pure startup hush; the reopen
//            landing is r2 = r1 exactly. A nonzero settled offset was
//            startup skew, and startup skew is drift to be corrected, not
//            held. NO new ini key, NO UI row.
//    v8.4.12 THE DEPTH GUARD + THE DELAY-CORRECTED LANDING + NO RE-LATCH
//            (field-directed, one hour of field data: "I left it sitting
//            there for an hour ... I still get raw2 drift. Somehow, I got
//            it to get to 62ms ... Maybe delay1_ms is being added to the
//            drift corrector (which it shouldn't have)? ... whenever I
//            open e.g. obs that raw2 jumps to 162ms"). THREE mechanisms,
//            all confirmed in code: (1) THE DELAY LEAK -- the user's
//            hypothesis, CONFIRMED, but in the REOPEN path, not the
//            servo: dropReopenBacklog landed a reopened slave at leg1's
//            FULL ring depth + held -- and leg1's depth includes the
//            delay1_ms prefill -- so with delay1 = 68 every reopen put
//            ~68 ms of phantom backlog on raw2 (the "62 ms"), which the
//            servo then spent ~11 s grinding back off; the landing is
//            now delay-corrected (leg1's REAL backlog + held + the
//            slave's own prefill). (2) THE DEPTH GUARD -- the servo's
//            off = r2 - r1 is the REAL-backlog DIFFERENCE, blind to
//            COMMON-MODE ring growth: a shared-mode capture burst
//            (audiodg starved under load -- exactly an OBS open)
//            permanently added its size to EVERY ring, ratchet by
//            ratchet, and a big spike pinned them at the power-of-two
//            caps (8192 fr = 170.7 ms at delay 0 -- the "162 ms").
//            NOTHING drained depth back down; now the master's real
//            backlog is pinned to a 10 ms anchor past a 5 ms dead-band,
//            dropping the oldest frames at the warden's exact pacing
//            (16 fr / 100 ms, 240 fr / 2 s), and the slaves drain with
//            it through the err loop -- the legs drain TOGETHER, the
//            calibration intact, logged as 'depth out1'. (3) NO
//            RE-LATCH -- the v8.4.11 step test retired: both it and the
//            old |err| test silently ACCEPTED bloat as a new baseline;
//            a jump is now ground back like any other error, and only a
//            reopen re-arms the baseline (the settle gate). NO new ini
//            key, NO UI row.
//    v8.4.11 THE INSTANT ZERO, THE WARDEN BITE, THE ONE REAR LEG + THE
//            384x3 BITE (field-directed: "I still hear this center channel
//            upmix ... I think the audio device drifting is from the fact
//            the sample size is still a tad too small ... I want it so
//            it's 384 samples with 3 buffers instead ... raw2 is increasing
//            in offset over time without me knowing it ... something
//            happens and raw2 increases up to like 36ms ... Apply the same
//            thing to rear L and rear R, but combine both to just be one
//            leg3 so you only have to handle one device of the rear at
//            once"). (1) THE INSTANT ZERO: the upmix guard's 2.5 ms fade
//            is RETIRED -- a fingerprint HIT zeroes the chunk that
//            produced it on the spot (the fade was the leak: every engage
//            let ~120 frames of a*FL+b*FR through at ramping gain, the
//            field audibly; deepseek's diagnosis, confirmed in code); a
//            MISS plays it on the spot. No fade, no ramp, no anti-click
//            compromise -- the v8.4.10 "play the moment the input frame is
//            detected" contract, byte for byte. (2) THE WARDEN BITE: the
//            old version's drift correction (the shipped ini:
//            drift_correct_ms = 5, drift_interval_ms = 2000) returns
//            INSIDE the sync servo -- past 5 ms of accumulated drift a leg
//            drops (or held-sample pads) up to 240 frames in one bite, at
//            most once per 2 s, on top of the 16 fr / 100 ms wide nudge.
//            THE 36 MS ABNORMALITY IS THE OLD RE-LATCH: kSyncRelatchFr
//            could not tell slow creep from a reopen-class jump, so every
//            ~40 ms of accumulated drift got silently accepted as the new
//            baseline ("increasing over time without me knowing it") -- a
//            jump now re-latches only when the offset moves ~20 ms inside
//            ONE servo window (an eviction batch, a stall, a reopen);
//            CREEP is corrected, never accepted, and the bites log.
//            (3) THE ONE REAR LEG: leg3 + leg4 merge -- ONE rear device,
//            out L = gain_rl*(ch7 + ch5), out R = gain_rr*(ch8 + ch6),
//            all four lanes gated BY THEMSELVES ('rear L / side L / rear R
//            / side R gate'), the mix skipping only when ALL FOUR are
//            zero; output_device4 and offset4_ms are read-and-ignored
//            (stale inis load clean), the gain quad and the delay quad's
//            first three knobs keep their keys, and the servo + bite ride
//            leg3 like every non-master leg. (4) THE 384x3 BITE: 384
//            frames x 3 periods -- 8.0 ms of service, ~125 writes/s, a
//            1152-fr / 24.0 ms WaveRT loop and a 768-fr / 16.0 ms write
//            lead (deeper than every prior default; the field's own
//            diagnosis for the drift stress). NO new ini key, NO UI row
//            beyond the retired leg4 controls; the est-path banner prints
//            the deeper lead live.
//    v8.4.0 FOUR LEGS + THE FOLD IS BUILT IN (field-directed):
//            leg3 (rear L) and leg4 (rear R) carry the cable's rear pair
//            (ch7 RL / ch8 RR) on their OWN devices: out3 = gain_rl * ch7
//            on both outputs, out4 = gain_rr * ch8, offset3_ms/offset4_ms
//            the per-leg bit-exact delays. An EMPTY rear device = that leg
//            simply never opens (silent, no error); out1's 5.1 rear slots
//            stay DRIVEN SILENCE either way. lfe_fold is RETIRED with its
//            pill -- the fold is the confirmed routing, hardcoded on
//            (gain_lfe still scales it); the key is read-and-ignored. The
//            GAIN column compacts to a four-element quad (gain_l/gain_r/
//            gain_rl/gain_rr, gain_lfe below); TIMING gets the same quad
//            for delay1/delay2/offset3/offset4.
//    v8.4.10 THE INSTANT CENTER GATE + THE REOPEN BACKLOG DISCARD
//            (field-directed: "I found that the chattering comes from the
//            center channel still playing the l+r mono mix, which makes me
//            think the absolute center gate is being delayed by exactly one
//            buffer frame, so I want that fixed and that's it ... I want
//            the center gate to just play the moment the input frame is
//            detected to have it, which means before you play the output
//            data to the selected device" + "I still get this eventual bug
//            sometimes that there's this loopback sounding sound that plays
//            within the current twinspeak stream that goes away on reset,
//            and that's what I want you to fix as well"). THE INSTANT GATE:
//            the upmix guard's v7.8.4 hysteresis (engage after 2 hits,
//            release after 8 misses) retired -- it left the verdict whole
//            buffers behind the evidence, so a genuine center onset stayed
//            muted 12-48 ms and an upmix leaked a block the other way (the
//            chattering at every content transition): a fingerprint HIT now
//            mutes the chunk it was measured on, a MISS plays it, and ch3
//            alive against fronts too quiet to fit (a*0 + b*0 = 0) is a
//            definitive real center, released on the spot; the 2.5 ms fade
//            stays as the anti-click at a flip, not a delay; cgHits/cgMiss
//            retire. THE BACKLOG DISCARD: while a leg is down (the 30-min
//            deep resync, the watchdog, a re-enumeration) the capture fills
//            its raw ring to cap and eviction pins the read position ~170 ms
//            behind the freshest capture -- the reopened leg played a
//            permanent delayed copy of the stream (the loopback-sounding
//            echo) and the sync servo re-latched the >2000-fr offset,
//            holding it until reset; every reopen now discards the backlog
//            in its dead-consumer window (the old device thread is joined;
//            tail advances are monotonic CAS) and resumes at the freshest
//            capture, the discard LANDING ON THE OFFSET THE SERVO WAS
//            HOLDING (syncBase: the user's delay calibration survives the
//            reopen; the fallback keeps the delay prefill + one loop of
//            margin). NO new ini key, NO UI row.
//    v8.4.9 THE WIDE NUDGE + THE POWER BITE (field-directed: "I would
//            also do a slow sample-level nudge every 100ms and have the
//            buffer be 288 samples and 2 buffers (since it's slower but
//            more power saving that way). Also, I still get L/R
//            stuttering, which means the 1-frame nudge is clearly causing
//            decoherence in the sample level stuff, and that's why I want
//            a 16 sample nudge for every 100ms"). THE WIDE NUDGE: the
//            servo's step is 16 frames every 100 ms (was 1 fr / 200 ms)
//            -- the drop discards 16 oldest frames at once, the pad holds
//            the last mixed frame across 16 switch frames (the DAC still
//            gets its full frameCount; a held sample, never a hole),
//            capacity 160 fr/s ~ 3333 ppm; the 12-fr / 250 us dead-band,
//            the 2 s settle and the 2000-fr re-latch unchanged; the
//            clamp keeps the pad under the block so it always repeats a
//            REAL mixed frame. THE POWER BITE: 288 frames x 2 periods --
//            6.0 ms of service, ~167 writes/s, a 576-fr / 12.0 ms loop
//            and a 288-fr / 6.0 ms lead: fewer, larger writes than
//            v8.4.8's 256 x 4 (power saving, field-directed); the double
//            cushion RETIRES with the field's own diagnosis -- the L/R
//            stutter rode the 1-frame nudge's decoherence, not the lead.
//            NO new ini key, NO UI row; the est-path banner prints the
//            shallower lead live.
//    v8.4.8 THE DOUBLE CUSHION + THE TIMING NOTE TRIMMED (field-directed:
//            "I want to have a 256 sample buffer and 4 samples instead,
//            and also prevent the left and right from stuttering. And that
//            should be it. Also, remove the two whole paragraphs after the
//            first one from the timing tab, because it's overflowing").
//            THE BITE: 256 frames x 4 periods (was 192 x 3) -- 5.33 ms of
//            service per write, ~188 writes/s, a 1024-fr / 21.3 ms WaveRT
//            loop and a 768-fr / 16.0 ms write lead. THE L/R STUTTER: the
//            mains' left/right stuttered when a loaded video decoder
//            descheduled the pacer straight through v8.4.5's 8.0 ms lead
//            into a starved DAC -- the DOUBLED lead keeps the DAC fed
//            through the same spike (same kernel loop, same register
//            pacing, no resampler anywhere; leadFrames is still
//            (periods-1)*period and the est-path banner prints the deeper
//            lead live). NO new ini key, NO UI row: the two constants
//            carry it all, stale ks_period_frames / ks_periods lines stay
//            read-and-ignored. THE TIMING NOTE: only its FIRST paragraph
//            remains (the KS-bite and slow-sync paragraphs are gone from
//            the tab, which overflowed) -- both stories stay told by the
//            boot banner and the ini.
//    v8.4.7 SLOW SYNC TO THE FIRST DEVICE + THE TIMING PAGE MOVES LEFT
//            (field-directed: "each audio device delays eachother over
//            time and I want you to just fix that ... I want a slow drift
//            between each audio device and the others which should all
//            sync together to exactly that first audio device ... just
//            minimally implemented and that's it. And no adding new ini
//            keys nor have them on the user interface either way").
//            Every crystal walks its own ppm, so over an hour the legs'
//            relative offset creeps by tens of ms until the raw cap evicts
//            or the stream starves and the offset JUMPS -- that is the
//            "delays eachother over time". THE FIX: out2/out3/out4 servo
//            to OUT1's play boundary (seqTail -- pure frame arithmetic, no
//            clock, no resampler, nothing bends pitch): each leg latches
//            its SETTLED offset to leg1 two seconds after its last
//            (re)open, then holds it -- a 1-frame nudge at most every
//            200 ms, only past a 12-frame (250 us) dead-band. A LATE leg
//            (its crystal runs slow, the ring grows) DROPS one oldest
//            frame; an EARLY leg PADs one frame (the switch pops one frame
//            less and REPEATS its last mixed frame -- a held sample: the
//            DAC always receives its full frameCount, the wobble rides
//            the repeat like any frame). A leg that jumps past 2000 fr (an
//            eviction batch, a stall, a reopen) RE-LATCHES its baseline
//            instead of grinding the distance back. Leg1 itself is NEVER
//            touched (the master); a yielded or heart-silent leg1 freezes
//            the sync whole (a parked leg's ring still evicts, and eviction
//            jitter is not a clock to follow). MINIMAL BY DECREE: no ini
//            key, no UI row, constants in the config block, nudges logged
//            rate-limited. THE TIMING PAGE: its rows move from the right
//            column to the LEFT (COLA_X), field-directed, unchanged
//            otherwise; the note gains the sync story.
//    v8.4.6 THE SIDE FOLD + EVERY LANE GATED BY ITSELF (field-directed:
//            "the rear channels get the gate alone. I would not do ch8
//            -> ch4. Just have ch7 and ch8 make the output ch7 and ch8
//            get gated by itself, along with the input's ch5 and ch6
//            being gated to the output's ch5 and ch6 the same way. I
//            would also like to have the output's ch5 and ch6 to be
//            folded onto ch7 and ch8 and then zeroing out the samples of
//            ch5 and ch6 altogether to prevent it from playing to begin
//            with"). NO ch8 -> ch4 anywhere -- nothing folds onto the
//            LFE slot or the fronts from the rears; the rears keep their
//            own legs. (1) THE SIDE FOLD: out3 = gain_rl*(ch7 + ch5) and
//            out4 = gain_rr*(ch8 + ch6), both outputs of each leg -- the
//            cable's SIDES (ch5 SL / ch6 SR, the slots a 5.1 movie's
//            surround lands on under the Windows mask order) fold onto
//            their SAME-SIDE rear leg, riding the LEG's gain: one
//            calibrated knob per speaker (the LFE/center folds ride
//            their own gain_* because those channels have knobs; the
//            sides have none, and the speaker's calibration is the
//            truth). A 5.1 movie (surround on ch5/ch6, ch7/ch8 zero)
//            now plays its surround on the rear speakers natively -- the
//            v8.4.0 "flip the kRear*Ch constants" advice RETIRES. A 7.1
//            movie SUMS sides and backs on each rear leg (a fold, not a
//            switch). FP: the side term APPENDS after the rear term
//            (gRear*ch7 + gRear*ch5) and g*0 = 0 / x + 0 = x, so a
//            silent side lane is a bit-exact no-op -- with ch5/ch6
//            digital zero the legs play the v8.4.5 bytes. out1's 5.1
//            side slots (the stream's out ch5/ch6) stay DRIVEN SILENCE,
//            hardcoded: the sides never play out1, they ride the rears
//            ONLY -- zeroed "to prevent it from playing to begin with".
//            (2) EVERY LANE GATED BY ITSELF: ch7 all-zero mutes ch7's
//            term on out3 ('rear L gate'), ch8 all-zero mutes ch8's term
//            on out4 ('rear R gate'), ch5 all-zero mutes the fold's term
//            on out3 ('side L gate'), ch6 all-zero mutes the fold's term
//            on out4 ('side R gate') -- the center's contract, verbatim
//            (fully-served blocks only, no fade, no hysteresis, no ini
//            switch; the universal keep-alive rides on). A rear leg's
//            mix now SKIPS only when BOTH its lanes are digital zero:
//            a live side plays through a silent rear, a live rear
//            through a silent side. The center's ch3 gate is untouched
//            -- same lane, same EQ flush, same log lines, byte for byte.
//    v8.4.5 THE UNIVERSAL KEEP-ALIVE + THE REAR GATES + THE CALM BITE
//            (field-directed, three findings in one release):
//            1) THE KEEP-ALIVE IS BACK, EVERYWHERE: 20 Hz @ 0.1% (0.001,
//               ~-60 dBFS -- the field retuned v7.1.24's 40 Hz @ 0.5%),
//               summed at the device layer onto EVERY output leg, every
//               block -- through the lane gates, through the stop gap,
//               starved or not, phase-continuous PER LEG (each device
//               thread owns its own table index; the table is shared
//               read-only). leg1 carries it on FL/FR only -- the 5.1
//               stream's FC/LFE/rear slots stay DRIVEN SILENCE, the
//               upmixer-exclusion contract. v8.4.4's "literal digital
//               silence" is walked back, field-directed: a gated block is
//               PROGRAM silence, never device silence -- that is what
//               keeps the amp fed. The chime stays out2's alone.
//            2) THE REAR GATES: the v8.4.4 absolute gate is no longer
//               center-only -- an all-zero ch7 block mutes the out3 mix,
//               an all-zero ch8 block mutes the out4 mix (same contract:
//               fully-served blocks only, bit-identical skip, no fade, no
//               hysteresis; the universal keep-alive rides on). State
//               changes log 'rear L gate' / 'rear R gate' like 'center
//               gate'.
//            3) THE CALM BITE (the VLC crackle, field-directed): v8.4.3's
//               sub-ms bite (32 fr = a 0.67 ms cadence, ~1500 wakes/s)
//               crackled erratically under a video decoder's load -- the
//               missed services lapped the DAC into stale audio. The bite
//               is BUILT IN now: 192 fr (4.0 ms of service, 250 wakes/s --
//               six times the deschedule cushion) x 3 periods (a 576-fr /
//               12.0 ms loop, an 8.0 ms write lead -- SMALLER than the
//               v8.4.3 floor's 10.7 ms, so the transport latency drops).
//               The 0.33 ms clamp floor, the sub-128 loop floor (768/512)
//               and the sub-ms banner retire with it; ks_period_frames /
//               ks_periods are read-and-ignored (stale lines load clean),
//               the GUI rows are gone (TIMING keeps the delay quad +
//               out2_first) -- one timing truth for every first-run user.
//    v8.4.4 THE ABSOLUTE CENTER GATE + THE GUARD'S SMALL-BITE REPAIR
//            (field-directed: "channel 3 is still mixing left and right
//            even when there's zeroes in the whole buffer block of
//            channel 3's input -- muting the center device whenever the
//            capture input's channel 3 samples are detected to have all
//            zeroes in the current buffer"). (1) THE ABSOLUTE CENTER GATE:
//            an all-zero ch3 block now mutes the CENTER DEVICE itself, not
//            just the channel. Every prior gate (v6.1's center_gate, the
//            v7.8.4 guard) silenced the MIX -- but the device layer went
//            on summing the 40 Hz keep-alive wobble through every one of
//            them ("out2 = keep-alive only" was the honest log line): a
//            zero-ch3 block still put a live signal on the center device,
//            and anything downstream that keys on input activity (an amp
//            DSP, an auto-on circuit) stayed engaged. The absolute gate is
//            total and unconditional: a FULLY served block whose every
//            ch3 sample is 0.0f (+0.0f and -0.0f both) skips the mix,
//            resets the center EQ and kills the keep-alive wobble --
//            literal digital silence out, no fade, no hysteresis, no ini
//            switch. A starved block (a capture hole) keeps the wobble:
//            gap-silence is the keep-alive's own job, not center content.
//            An armed chime still plays (it is the user's own test, not
//            ambient content). State changes are logged ("center gate:
//            ... MUTED / live again") -- if the center speaker still mixes
//            L/R while the log says MUTED, the leak is provably below the
//            engine (driver DSP or hardware summing), and the log is the
//            evidence. (2) THE GUARD'S SMALL-BITE REPAIR: the upmix
//            fingerprint test required n >= 64 frames -- v8.4.3's 32-frame
//            default bite silently DISABLED it (and a sub-64 WASAPI period
//            had never run it either), so a stereo source's Windows upmix
//            phantom (ch3 = a*ch1 + b*ch2) played through untouched: the
//            literal "channel 3 mixing left and right". The fit now runs
//            from 16 frames (the clamp floor) up; the 2-hit/8-miss
//            hysteresis and the 2.5 ms fade absorb the noisier short-window
//            fit. gate 1's old log/latch block is gone with its "out2 =
//            keep-alive only" line -- the absolute gate owns zero blocks
//            now, and centerGate/centerUpmixGuard stay hardcoded-on
//            constants as they have been since v6.6.8.
//    v8.4.3 THE SUB-MILLISECOND BITE + THE HONEST WATERMARK (field-
//            directed: "roll back to v8.4.2 and start over from it; update
//            the very old v7.8.4 visual text to the current version; the
//            one optimization I want is a polling rate faster than 1 ms --
//            polish it like an iron fist and keep it as a center channel
//            router"). The v8.5-v8.8 line (the merges, the surround legs,
//            the zero watches) is RETIRED whole -- the baseline is the
//            v8.4.2 tree verbatim, and the app stays what the field
//            validated: out1 = L/R + LFE fold, out2 = center, optional
//            rears. (1) THE HONEST WATERMARK: the top-right corner still
//            read "v7.8.4 | <ini path>" -- a hard literal the v7.9.0
//            banner fix missed; it prints the real TWS_VERSION now, so it
//            can never go stale again. (2) THE SUB-MILLISECOND BITE: the
//            KS service cadence (the buffer-switch bite) goes under 1 ms
//            and STAYS steady. ks_period_frames defaults to 32 now (0.67
//            ms of service per bite at 48 kHz) and the clamp floor drops
//            32 -> 16 (0.33 ms); the deadline-zone poll was already the
//            finest expressible wait (one-shot 100 ns high-resolution
//            timer). What buzzed in the v6.5.14 field at sub-128 bites
//            was never the cadence -- it was the WaveRT LOOP shrinking
//            with the bite (bite x ks_periods): the lap window and the
//            write lead collapsed to a couple of ms and every ordinary
//            deschedule lapped the DAC into stale audio plus a re-pin
//            seam. A sub-128 bite now FLOORS the loop at the shipped
//            default's own numbers -- 768 frames (16 ms lap window) and a
//            512-frame (~10.7 ms) write lead, the cushion the field
//            proved steady -- while the bite writes as fine as 333 us.
//            The lapse guard's disagreement tolerance scales with the
//            loop (the fixed 2*bite+96 was degenerate at both ends: 96
//            alone exceeded the whole loop at a 32-frame bite, and 8288
//            exceeded the 8192-frame loop at bite 4096 x 2 periods).
//            Bites of 128+ are byte-identical to v8.4.2 (request, lead,
//            pacing, tolerance); the WASAPI fallback keeps its 1 ms period
//            request (a fallback's job is to open, not to race).
//    v8.4.2 THE STARTUP ROW, CORRECTED (field-directed): "bottom right"
//            meant the ROW'S ORDER, not a new control style -- "launch at
//            Windows startup" is a PLAIN tglRow again (label left, the
//            ON/OFF pill at the right, exactly every other row's shape),
//            only REORDERED to be the LAST row of page 0's right column.
//            v8.4.1's separately styled bottom-bar pill (its own "STARTUP
//            ON/OFF" face, off the settings page) is GONE; the bar keeps
//            its five controls and the row lives under the tabs with the
//            rest. No engine change.
//    v8.4.1 THE CENTER FOLD + THE STARTUP PILL'S NEW HOME (field-directed):
//            an EMPTY output_device2 is legal -- leg2 never opens and ch3
//            (center) folds onto leg1's FL/FR at gain_center, the LFE
//            fold's pattern with the SAME upmix guard riding it (a stereo
//            source's phantom FC fades out of the fronts; genuine 5.1
//            center always plays; the center EQ stays out2-only). The
//            launch-at-startup pill moved ALL THE WAY DOWN to the bottom
//            bar's right end -- its own always-visible control, off page 0.
//    v8.3.0 THREE TABS (field-directed). The warden's last tunables and the
//            volume path are RETIRED, hardcoded from the fielded ini:
//            drift_correct_ms 5, drift_interval_ms 5000, deep_resync_min 30,
//            volume_follow on. No GUI row, no splice key, no clamp; stale
//            ini lines load clean and are ignored. The SETTINGS page is GONE
//            with them -- its three survivors (launch at Windows startup,
//            enable_chime, chime_gain) live on page 0, and with nothing left
//            under the old label, DEVICES is renamed: the window reads
//            CONFIGURATION | TIMING | CENTER EQ.
//    v8.2.0 THE UNIFIED TIMING PAGE (field-directed). Both legs live on the
//            kernel loop now; the only knobs that still move anything are
//            the alignment delays and the KS bite -- so the UI says so:
//            1) FOUR TABS (DEVICES | TIMING | SETTINGS | CENTER EQ): the
//               TRANSPORT page is GONE -- its rows (period_frames/periods)
//               moved to the TIMING page's left column, and its description
//               was shortened and folded into the TIMING note (one blank
//               line between). The merge also fixes the field bug: the old
//               TRANSPORT note declared 13 lines for a 17-line text -- the
//               last four lines were clipped off the panel.
//            2) THE DEVICE PERIODS COLUMN IS GONE: out1ms/out2ms (and the
//               legacy buffer_size alias) are read-and-ignored -- the WASAPI
//               device period is an ENGINE CONSTANT (kOutPeriodMs = 1 ms, a
//               fallback leg's request; a KS leg ignores it whole -- equal
//               by construction). The GUI rows, the splice keys, the legacy
//               haveOut fallback and the banner's set-outXms hint are gone
//               with them. The KS path (the default) is byte-identical to
//               v8.1.0; only a WASAPI-fallback leg's request changes.
//    v8.1.0 THE STRIPPED-PATH EXPERIMENT (field-directed). The field closed
//            the loop on the crackle: the capture side (the VAC cable, ~4 ms
//            timing event, packet-mode RT Audio) delivers in bursts, and
//            every layer built to ABSORB those bursts -- the out rings and
//            their depth targets, the 16-switch miss history, the
//            drop-correct restart, the replay tiles, the warden pads and
//            skips, the pump danger-zone spin, the whole capture-burst
//            accounting system -- could turn the absorption itself into
//            audible seams. v8.1.0 removes the machinery, not the symptoms:
//            1) NO BUSY WAIT: the KS pacer's final-stretch spin (_mm_pause)
//               is GONE. Deadline polling waits on the high-resolution
//               waitable timer with the finest expressible due time -- 100 ns,
//               one tick (the syscall pair costs ~1-3 us, so the poll still
//               runs thousands of times per KS bite, but the thread BLOCKS
//               between polls: no core burn, preemptible, timer-driven).
//            2) THE RING SYSTEM IS REMOVED ENTIRELY: no out rings, no
//               targetFrames anchor, no floors, no prefill-to-target, no
//               drop-correct hold-off, no miss history, no replayFill, no
//               warden pads/skips, no stall-resync backlog discards, no
//               per-callback excess drops. The PUMPS are gone too -- the
//               buffer switch pops the leg's raw fan-out ring directly and
//               mixes INLINE (one code path for the KS pacer and the WASAPI
//               callback). A shortfall plays silence and is counted
//               ('short'); nothing ever repeats a frame.
//            3) THE CAPTURE BURST SYSTEM IS REMOVED ENTIRELY: cap_ms and
//               ring1_ms/ring2_ms are read-and-ignored (old inis load
//               cleanly); the capture opens with a fixed 4 ms request and
//               nothing consumes burst math anymore. GUI rows and ini keys
//               are gone from the value visual.
//            4) delay1_ms/delay2_ms survive as a silence PREFILL on the raw
//               ring (bit-exact, sequence-less -- the alignment calibration
//               holds across the upgrade). The warden stays as pure
//               MEASUREMENT (drift/err columns + baseline re-arm); its
//               corrections are gone.
//    v8.0.0 THE KERNEL LOOP + REALTIME. The v7.9.0 field log closed the
//            case: with MMCSS "Pro Audio" on every thread, BOTH legs still
//            served every other device switch ~2 ms late -- gap 4.15 ms on
//            a 2 ms period, margin -0.15 ms, ~250 late switches/s per leg.
//            That is a PHASE LOCK, not scheduler jitter: miniaudio's
//            event-driven device thread misses one event, its service
//            window eats the next boundary, and from then on it wakes at a
//            2-period stride arriving just past the DAC's stale boundary
//            every time. No priority can fix it -- MMCSS decides who wins
//            the CPU once RUNNABLE; it cannot wake a thread before its
//            event fires. So the scheduler is OUT of the render path:
//            1) KS PACING BY DEFAULT: both legs open WDM-KS pins (the v6.3
//               kernel-level loop, now the default transport) -- twinspeak's
//               own thread writes each bite the instant the DAC's own
//               position register says the lead was consumed. There is no
//               deadline to miss, so scheduling lateness cannot reach the
//               DAC. A refused pin falls back to wasapi automatically.
//               One-time ini migration carries old templates over (their
//               backendN = wasapi was boilerplate, not a choice).
//            2) REALTIME PROCESS CLASS: the engine takes
//               REALTIME_PRIORITY_CLASS (falls back to HIGH without the
//               admin privilege, logged); the KS pacer registers MMCSS
//               "Pro Audio" at AvrtPriorityCritical -- above both pumps.
//            3) The pump spin-pacer's danger zone follows the transport
//               (KS: one bite + burst; WASAPI: two periods + burst) -- the
//               old 2-period zone sat above a KS ring floor and spun the
//               pump against its 1.5 ms bound every tick, for nothing.
//    v7.9.0 THE SPIN PACER. The v7.8.4 escalation cured the replay-tile
//            static, but a ring can only clean up AFTER a late refill: the
//            static that survives is the device buffer itself running dry
//            when a deadline thread does not get scheduled. Three fixes, no
//            new ini keys:
//            1) PRIORITY INVERSION FIX: the v6.1 line demoted the MAINS pump
//               (idx 0) from TIME_CRITICAL (31) to HIGHEST (10) so the center
//               pump would "outrank" it -- at 100% CPU the mains pump starved
//               (leg1's underruns in the field log). Both pumps stay time-
//               critical now; the ranking happens INSIDE MMCSS: center =
//               AvrtPriorityCritical, mains = AvrtPriorityNormal (both far
//               above every normal thread; without avrt.dll they are equal).
//            2) PUMP SPIN PACER: when a leg's out ring falls under 2 device
//               periods + 1 capture burst of headroom (the danger zone), the
//               pump stops sleeping and busy-waits with _mm_pause for a
//               bounded 1.5 ms, draining the instant capture lands -- a late
//               tick can no longer compound into a second late tick. KS
//               pacers spin through the last period + 0.5 ms of slack against
//               the DAC's own position register (at the default switch size
//               that is the whole inter-switch window).
//            3) DEVICE-SWITCH LATENESS METER: the playback callback now
//               measures its own inter-switch interval; beyond period + 1 ms
//               it logs "the DAC grazed the buffer edge" -- the ground truth
//               no ring logic can see, so a residual device-side crackle
//               finally has evidence. The banner also stops claiming v7.1.19:
//               it prints the real TWS_VERSION now.
//    v7.8.4 THE SHALLOW-STAIRCASE FIX + THE CENTER FADE. Field evidence: a
//            phone recording of the speaker at 100% CPU showed the remaining
//            "static-ey" crackle is NOT the deep-collapse replay (that died
//            in v7.8.3): it is SUSTAINED SHALLOW shortfalls -- the out ring
//            hovers just above empty, EVERY switch misses a few frames, and
//            the legacy path still tile-REPLAYED the last buffer for those
//            (a seam every switch, 187.5 Hz at 256-frame switches, bursty at
//            the ~20 ms scheduler quantum -- 50 Hz chop in the recording).
//            Fix: each switch shifts a bit into a 16-switch miss history;
//            7+ short switches out of 16 escalates to the SAME clean
//            restart a deep shortfall gets (silence hold-off, rebuild to
//            the anchor, resume at the freshest capture). An isolated
//            shallow miss still replays in place -- sample-continuous with
//            the buffer just played, inaudible; only SUSTAINED starvation
//            restarts. Also: the center upmix guard stops crackling --
//            engage after 2 consecutive fingerprint hits, release after 8
//            consecutive misses, and every engage/release fades ch3 over
//            2.5 ms instead of hard-zeroing at a block boundary (the old
//            hit/miss flicker chopped dialogue into 10-20 ms slices). And
//            drop_correct is INTEGRATED: always on, the ini key is read
//            and ignored, the GUI pill is gone.
//    v7.8.3 DROP CORRECTION -- the ring restarts instead of crackling.
//            Field: "I feel like the ring system isn't stable enough, I
//            still sometimes get crackling even on buffer size 256 with 4
//            buffers -- it's related to how high CPU usage is. I want a
//            drop correction system integrated into it that makes the ring
//            system just start over instead of doing this crackling
//            thing." Diagnosis: under CPU pressure the pump/capture side
//            loses scheduling windows, the out ring drains, and the legacy
//            shortfall path tile-replayed the last played buffer EVERY
//            switch -- the ASIO underrun convention read as a fragment-loop
//            crackle. New ini key drop_correct (default ON, GUI pill on the
//            SETTINGS page): a DEEP shortfall (>= half the switch is hole)
//            (1) silence-fills the hole -- no duplicated audio, ever; (2)
//            holds the leg on silence while the pump rebuilds the ring to
//            its full target anchor (delay_ms depth included, so a delayed
//            leg returns with its calibration intact); (3) discards the
//            silent gap oldest-first (a bit-exact skip -- discardOldest
//            advances the sequence ledger) and resumes at the FRESHEST
//            capture with the ORIGINAL latency: the drift ledger returns to
//            its pre-drop value by itself, no warden correction, no latency
//            creep. A shallow miss (< half a switch) stays a sub-ms silence
//            sliver with no restart. Restarts are logged ('drop corr') and
//            counted in the devbuf line; a hold-off lasting 3 s feeds the
//            stall resync and reopens the leg, exactly like the old storm
//            path -- the safety net keeps working while the buzz is gone.
//            drop_correct = off restores the legacy replay bit-for-bit.
//    v7.8.2 THE BOOT YIELD. Field: "when twinspeak starts while roblox is
//            playing, it literally corrupts roblox's output driver list and
//            it results in a NoSoundDriver glitch"; also "fl studio's own
//            asio driver stops working until you click on the configurations
//            which is what makes it work again". Root cause: the boot
//            sequence opened BOTH legs WASAPI-EXCLUSIVE first and let the
//            yield_default tick release the default-matching leg a second
//            later -- but the damage is done inside that window. An
//            exclusive IAudioClient::Initialize attempt on an endpoint the
//            Windows engine is actively mixing to comes back
//            AUDCLNT_E_DEVICE_IN_USE, and on Realtek the REFUSED ATTEMPT
//            itself cycles the endpoint/pin state: every live shared-mode
//            client on that endpoint (FMOD inside Roblox, FL Studio ASIO's
//            WASAPI wrapper) eats AUDCLNT_E_DEVICE_INVALIDATED. FMOD parks
//            in its NoSoundDriver state and neither it nor FL-ASIO
//            re-initializes on its own -- the field workaround (switch the
//            default playback device away and back) worked only because the
//            default change forces those stacks to re-open. Fix: a leg whose
//            device IS the current default render endpoint, or that has
//            ACTIVE foreign audio sessions on it, now boots STRAIGHT INTO
//            THE YIELDED STATE -- its DAC is never touched at boot. The
//            existing per-tick yield block re-grabs it under the v6.5.16
//            quiet rule (default moved away AND foreignActiveSessions ==
//            0), so no live stream is ever invalidated again, by boot or
//            re-grab. A boot-yielded leg re-grabs on the WASAPI path (the
//            quiet rule runs before any pin opens; the next restart takes
//            the leg's configured backend -- KS by default since v8.0.0).
//    v7.8.1 THE CAPTION PING. Field: "when I press the theme button, the
//            window's dark mode property doesn't update visually until
//            you change the window state." The attribute WAS landing (a
//            state change proved it) -- what never landed was the paint:
//            Windows 10's DWM re-renders its caption only when the
//            caption's RENDER STATE changes (activation flip, text,
//            geometry); a new DWMWA_USE_IMMERSIVE_DARK_MODE value alone
//            dirties nothing, and the SWP_FRAMECHANGED nudge (no
//            geometry change behind it) is not enough on 10 (it is on
//            11). The state change that always worked -- minimize /
//            restore -- is really the WM_NCACTIVATE(FALSE) /
//            WM_NCACTIVATE(TRUE) pair crossing the caption, so
//            guiApplyDwmMode now pings that pair directly after the
//            attribute set: the opposite-state pass re-renders the
//            caption against the NEW mode, the live-state pass lands
//            back on the true activation; both synchronous inside
//            DefWindowProcW, no focus/z-order touched, the two paints
//            compose as one frame (no flash). Version steps to 7.8.1.
//    v7.8.0 THE ONE-FILE WINDOW HEADER RETIRES, WHOLE. Field: "Remove any
//            references of the one-file window header (leaving me with
//            just the flat-style default windows 10 window) and make sure
//            any dark themes update the dark mode value of the window."
//            The include is gone and the stub file with it; the window is
//            a stock WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN (WS_SYSMENU is
//            BACK -- the native min/max/close, the icon, the title, the
//            Alt+Space menu and Alt+F4 return), sized by AdjustWindowRectEx
//            around the 880x620 client. Retired whole with it: the DWM
//            extend carrier, the WM_NCCALCSIZE insets, the WM_NCHITTEST
//            bands, the WM_NCACTIVATE dance, the band's NC mouse routing,
//            the in-client caption band and its painted glyphs/title/icon
//            and glow state machine (timer 4), the +kCapHDesign layout
//            lead (children sit in plain client space now), the uDWM
//            caption font, and the NC rendering policy pin -- the ONLY DWM
//            touches left are the square-corner preference and the
//            immersive dark-mode dial. THE DIAL (the second field item):
//            guiApplyDwmMode reads the live theme's background HSL
//            lightness (the v7.7.5 law) and programs
//            DWMWA_USE_IMMERSIVE_DARK_MODE (20, fallback 19) on every
//            applyTheme and at creation -- a dark theme flips the native
//            titlebar to dark (white ink), a light theme back to light,
//            and the SWP_FRAMECHANGED nudge lands the flip in the same
//            breath. The DPI child ledger -- the one piece of plumbing
//            that outlived the header -- lives in this file now
//            (tsTrackChild / tsRelayoutChildren). Version steps to 7.8.0.
//    v7.5.3 THE UNIFORM SHEET ROW + THE BAR MOVES INTO THE HEADER. Field,
//            on the active sheet row: "Actually, I think this color on
//            active Gdiplus::Color(128, 43, 43, 43) would do it" -- after
//            "What about RGB(43,43,43)? ... especially since there's a dwm
//            border color gotten from registry that's overriding that
//            color." Adopted verbatim: the ACTIVE row drops the alpha-0
//            glass key it had carried since v7.1.27 and joins the
//            INACTIVE byte -- half-alpha RGB(43,43,43), the recipe's own
//            source gray, the field's byte since v7.4.3. The structural
//            win: with NO alpha-0 row anywhere, the transparent-glass
//            flash the minimize animation rode (the v7.5.1/v7.5.2 saga)
//            is impossible BY CONSTRUCTION -- the press frame, the
//            shrink and the restore all carry the same composited gray,
//            and the v7.5.2 ordered present stays, its row commit now
//            byte-idempotent (the FACE is what it still orders). The
//            v7.4.0 receipt stands behind the shape of the fix: an
//            alpha-0 row cannot carry a color at all (the RGB under
//            alpha 0 is invisible, the DWM's own glass shows
//            regardless), so the recolor had to be alpha > 0 -- and
//            this one is the field's own byte. Second field item:
//            "you didn't put the fake top bar logic inside
//            the one-file window header." Moved whole: the two row constants (now
//            one value), the byte-direct patch (cwPatchSheetRow), the
//            row-first commit (cwCommitSheetRowFast -- self-contained on
//            its own private 1 px DIB, the host's buffer untouched), the
//            NC latch (cwSheetRowLatch), the presenter gate
//            (cwSheetRowGate), the kick (cwSheetRowKick) and the fade
//            presenter thread (cwSheetPresenterStart/Stop) all live in
//            the header now, documented with the engine; twinspeak
//            calls the API. The face's own row-0 GDI+ fill remains as
//            the straight-to-screen fallback only. Version steps to
//            7.5.3.
//    v7.5.2 THE MINIMIZE PRESENT + THE ONE-WRITE BUTTONS. Field, after
//            v7.5.1: "I actually see that fake top border bar turns
//            transparent glass the moment the minimize button is
//            pressed", with the earlier spec: "the frame the minimize
//            button is pressed that the fabricated top title bar is
//            changed to be something like 60,60,60. Right now, there's
//            no dwmflush on the frame the minimize button is pressed."
//            THE WHY: DefWindowProc(SC_MINIMIZE) flips the placement
//            iconic immediately and WM_NCACTIVATE(FALSE)'s present is
//            guarded !IsIconic -- when the flip wins the race, nothing
//            ever presents the inactive style, and the bar rides the
//            whole shrink with its ACTIVE bytes, whose sheet row IS the
//            alpha-0 glass key (the transparent glass over a light
//            backdrop). The press frame now gets the full ordered
//            present INSIDE WM_SYSCOMMAND, before the flip: DwmFlush,
//            the row-first INACTIVE commit, the INACTIVE face, GdiFlush
//            -- the same bytes and order an ordinary unfocus lands. The
//            row is the half-alpha RGB(43,43,43) (the field's gray, the
//            closest real byte to "60,60,60": the proposed alpha-0
//            recolor cannot deliver a color at all -- the RGB under an
//            alpha-0 row is invisible, the DWM's own glass shows
//            regardless; proved in v7.4.0, retired in v7.4.3). The
//            animation rides the inactive bar; the v7.5.1 iconic guards
//            hold every other painter off until restore. Second field
//            item: "the 'start engine', 'apply+restart', 'save ini',
//            '120 bpm tick test', or the theme button flicker on either
//            tab menu select or deactivate." Both events swept every
//            button through a full repaint of TWO screen writes -- the
//            control's erase fill, then the buffered face blit -- and
//            the DWM composed the erase-only frame (bare background: no
//            border, no label, no fill) on each button. WM_CTLCOLORBTN
//            now answers NULL_BRUSH: the erase paints nothing, the
//            buffered face (its own background included) lands as the
//            ONLY write, and the intermediate frame ceases to exist.
//            Version steps to 7.5.2.
//    v7.5.1 THE MINIMIZE FREEZE + THE HONEST BORDER. Field, after v7.5.0:
//            "a split second after pressing the minimize titlebar button,
//            the top bar turns transparent while the rest of the bars stay
//            accurate", then: "pressing the minimize button is when the
//            window border gets brighter, only showing for a split second
//            as the window is getting moved back into its taskbar, so have
//            the top bar color draw its inactive style just once in the
//            case of after pressing the minimize button." The taped
//            artifact is a RACE, not a style: ShowWindow(SW_MINIMIZE)
//            flips the placement iconic while the shrink animation is
//            still sampling the surface, and painters with no iconic
//            guard kept re-landing EITHER face into it -- WM_ACTIVATE's
//            unconditional guiPaintBar (the queue view says whatever the
//            transaction left) and a stale invalidation's WM_PAINT (whose
//            frame blit's row 0 is not sheet bytes) -- each one a compose
//            of the bright inactive row or the transparent active glass
//            key, racing the DWM's own. THE FREEZE: while IsIconic,
//            guiPaintBar draws NOTHING and WM_PAINT's body is skipped
//            (BeginPaint/EndPaint still validate -- no paint storm); the
//            minimize's deactivation lands its ONE draw through the
//            existing WM_NCACTIVATE(FALSE) pre-flip present when it beats
//            the placement flip, and otherwise the bar rides the
//            animation untouched -- exactly one style change, or none.
//            Restore un-freezes byte for byte: the first not-iconic paint
//            path lands the correct face exactly as v7.5.0 did. Second
//            field item: "Fix the mouse registering an unresizable window
//            as it wanting to resize." The one-file window header's WM_NCHITTEST:
//            with the resize gate closed every edge answer
//            (HTLEFT/HTRIGHT/HTTOP/HTBOTTOM and the four corners -- the
//            WS_THICKFRAME style's own advertisement) downgrades to
//            HTBORDER and the manual HTTOP band answers HTBORDER too: the
//            cursor stays an arrow over a fixed window, there is nothing
//            to grab, and the drag that used to end where it started now
//            never starts. The thick frame itself stays -- the DWM shadow
//            lives on it. Third field item: "fix the notification from
//            twinspeak.cpp not working. And also minimize the description
//            of said notification to just 'TwinSpeak is now in system
//            tray.'" The close-to-tray balloon had never once shown: the
//            v7.2.12 dispatch fired the NIF_INFO modify and THEN hid the
//            window inside the same message -- a notification racing its
//            owner window's vanish, which the shell drops -- and the
//            first-three-closes cap ate every later close besides. The
//            confirmation now lands AFTER guiHideToTray returns (icon up,
//            window settled hidden, one NIM_MODIFY against the icon), the
//            cap and the g_closeHints counter are gone, and the text is
//            the field's one-liner: "TwinSpeak is now in system tray."
//            the tray-hide API's own hide stays silent -- the answer belongs to
//            a USER's close, never an API-driven hide. Version steps to
//            7.5.1.
//    v7.5.0 THE ONE-FILE WINDOW. The one-file window header: every piece of Windows
//            window chrome that is not the audio engine moves out of this
//            file into a one-file API -- WM_NCCALCSIZE's frame insets,
//            WM_NCHITTEST, the caption buttons (now a configurable stack:
//            minimize + maximize + close, close always kept), the hover
//            state (GWLP_USERDATA retired -- the header owns it), the
//            caption right-click system menu, WM_SETCURSOR, the button
//            glyph/hover painting, the title text (now the WINDOW TITLE
//            through GetWindowText -- kCapTitle retired), the bar face
//            fill, the window-class icon (new, optional, off by default:
//            the same icon the taskbar shows), the built-in fallback tray
//            icon, and the tray-hide API (true/false) which delegates to
//            twinspeak's own hide-to-tray / guiRestoreWindow paths. The
//            API was an eleven-function chrome surface (enable / recolor /
//            retitle / refont / icon / button layout / resize gate /
//            tray-hide -- all retired v7.8.0). twinspeak stayed consumer
//            #1: applyTheme
//            re-seeds every chrome color from the live theme (byte-identical
//            bytes -- the active/inactive face lift, the dark-theme title
//            gradient, the light-theme solid, the panel-gray hover),
//            guiRenderBar becomes background(row0/edge sandwich), the
//            NC cases leave guiWndProc for the header's proc, WM_CLOSE's body
//            becomes guiHideToTray (shared with the tray-hide API). No new
//            behavior on the field machine -- every pixel and every
//            gesture v7.4.11 produced, now through the API. Version
//            steps to 7.5.0.
//    v7.4.11 THE FORCED REPLAY. Field, after v7.4.10: "Now it shows.
//            Now have this same fix logic be applied to whenever you
//            click on the tray icon and that's it." Plain start births
//            the button -- the tray click does not. The second
//            activation was already armed on every show-from-hidden
//            (v7.4.10: tray click, tray menu, second-instance come-up),
//            but the replay carried one guard the tray path cannot
//            pass: tsReplayActivation ran only while the panel OWNS
//            the foreground. At a plain start the process holds the
//            launch grant, the panel owns the foreground, the guard
//            passes, the replay runs. At a tray click the foreground
//            belongs to the tray (Explorer) -- this process, running
//            hidden since sign-in, holds no grant of its own, and
//            every foreground call behind the restore (the activating
//            show, SetForegroundWindow, even the v7.4.8 dance) can
//            lose that race. 500 ms later the guard finds a
//            non-foreground panel and exits: the replay never runs,
//            the button stays unborn until the user's manual unfocus +
//            refocus -- the exact symptom. THE FIX: tsReplayActivation
//            takes a force flag, set by the show-from-hidden arm in
//            guiRestoreWindow. Forced, a replay that finds the panel
//            without the foreground does not stand down -- it TAKES
//            the foreground with the v7.4.8 attach dance (the user
//            clicked the icon to open this window: taking focus is
//            the request, not a theft), then runs the blip unchanged;
//            a twice-denied foreground stands down quietly. The
//            plain-start arm stays unforced -- v7.4.10 byte for byte.
//            Version steps to 7.4.11.
//    v7.4.10 THE PLAIN PROCESS + THE SECOND ACTIVATION. Field, after
//            v7.4.9: "Even then, it still does not show up on taskbar
//            the moment the app starts without --tray." The window is
//            vanilla since v7.4.9 -- but the PROCESS was not: the
//            v7.1.23 process AppUserModelID stayed, so every panel is
//            still born into the AUMID group's lifecycle instead of the
//            plain window path, and the group's claimant is the
//            windowless sign-in --tray twin joined late by the come-up
//            panel -- the exact setup the labeled taskbar mishandles.
//            (1) THE PLAIN PROCESS: SetCurrentProcessExplicitAppUser
//            ModelID is RETIRED whole -- grouping (one window, nothing
//            to group), the jumplist (exe default), balloon identity
//            and the label (the window title, as v7.4.9 already rides)
//            all run on the default path; the one-letter stub the claim
//            once fought died with v7.1.26's Unicode conversion. Window
//            AND process are vanilla; hiding happens only on --tray (no
//            window is built there at all, v7.1.6). (2) THE SECOND
//            ACTIVATION: the one birth trigger the field machine has
//            never missed is the user's own unfocus + refocus -- a
//            SECOND activation of the VISIBLE panel; no version ever
//            replayed it (the fresh start shows-and-activates in one
//            transaction and the v7.4.8 dance skips itself when the
//            window IS foreground). tsReplayActivation now replays the
//            pair ~500 ms after every first show (plain start AND every
//            show-from-hidden come-up): a 1x1 off-screen toolwindow
//            proxy takes the foreground for 40 ms and hands it straight
//            back -- the exact pair the shell already answers there,
//            minus the mouse. Runs only while the panel still owns the
//            foreground: a user who already clicked away either gave
//            the shell its re-evaluation or is elsewhere -- focus is
//            never stolen. Version steps to 7.4.10.
//    v7.4.9 THE VANILLA WINDOW + THE NAME-CHANGE CHANNEL. Field, after
//            v7.4.8's audit: "I still don't see it. See what hides it from
//            taskbar (initially from --tray) and fix it so it only hides
//            on --tray." The audit's three channels (show, foreground,
//            style) were all exercised and the button still stayed unborn
//            -- so the audit moves to the window itself. The panel was the
//            only window in the app carrying a per-window
//            System.AppUserModel.ID property (SHGetPropertyStoreForWindow,
//            v7.1.25) -- the one thing that made it not-a-normal-window.
//            On Win11's labeled taskbar an AUMID-carrying window's button
//            belongs to the AUMID group's lifecycle, not the plain window
//            path -- and this app runs the exact setup the labeled taskbar
//            mishandles: two processes (the sign-in --tray twin and the
//            plain launch) sharing one AUMID. The property also never
//            fixed what it was added for: its own birth note says the
//            one-letter stub survived v7.1.23's process AUMID AND
//            v7.1.25's property -- the stub died with v7.1.26's Unicode
//            conversion. RETIRED: the panel is fully vanilla again --
//            visible top-level window -> native button on show/activation,
//            the default path every normal app rides; the process AUMID
//            stays for grouping/label/jumplist/balloons. And the birth
//            channel that cannot be filtered: EVENT_OBJECT_NAMECHANGE --
//            tsEnsureTaskbarButton re-announces the window title twice
//            (flip to title+space, back; invisible -- the bar paints its
//            own title) immediately after every first show, plus a nag
//            budget (12 x 250 ms) that keeps re-announcing while visible,
//            covering the sign-in race (a panel shown while the taskbar
//            is still starting misses every birth event; the re-announce
//            is the first channel it processes once it listens). Also in
//            v7.4.9: the double-clicked duplicate transfers its foreground
//            grant to the running instance before forwarding "come up"
//            (AllowSetForegroundWindow -- the documented single-instance
//            pattern), so the background twin's SetForegroundWindow is no
//            longer denied on the come-up path. --tray starts untouched:
//            no window, no button, by design. Version steps to 7.4.9.
//    v7.4.8 THE BUTTON AUDIT. Field, after v7.4.7's activating show: "I
//            still don't see it on the taskbar." The button's birth rides
//            the shell's event channels, and the field machine missed it
//            on both: the show event (v7.1.7's no-activate lag -- v7.4.7
//            fixed the show and the button still stayed unborn) and the
//            foreground event (the launch activation can be suppressed by
//            the foreground lock, so no foreground event ever fires for
//            the window -- the user's own unfocus + refocus cycle is the
//            first real foreground event the shell sees, which is exactly
//            when the button appeared). tsEnsureTaskbarButton now runs
//            after EVERY first show (plain start AND guiRestoreWindow):
//            the thread-input attach dance takes the foreground when the
//            launch activation was suppressed, and WS_EX_APPWINDOW is
//            asserted once -- a button-worthiness STYLE change, a third
//            channel that depends on neither of the others; the taskbar
//            re-evaluates the window and births the NATIVE button (this
//            is a style bit, not ITaskbarList::AddTab -- AddTab is the
//            v7.1.26 one-letter-stub trap).
//    v7.4.7 THE BUTTON RIDE. Field: "The 'TidyVision TwinSpeak' will not
//            show up anywhere on the taskbar until I unfocus and refocus
//            the window" -- a plain launch opened the panel but the
//            taskbar button stayed unborn until an activation change.
//            The first show was SW_SHOWNA (v6.6.5's no-activate,
//            no-flash show) with SetForegroundWindow bolted on behind
//            it (v7.1.20) -- two separate shell transactions. The
//            taskbar button is born in the SHOW transaction, and a
//            no-activate show is the exact case v7.1.7 had to patch
//            with ITaskbarList::AddTab ("a button that lagged behind a
//            no-activate show"; retired v7.1.26 -- Win11 files AddTab
//            items as TABS and renders them as one-letter stubs). The
//            fix is the natural order: ShowWindow(SW_SHOW) -- show AND
//            activate in ONE transaction, the show the button birth
//            actually rides; the pre-render keeps the finished first
//            frame and the foreground calls stay as a belt. Both show
//            paths now activate (guiRestoreWindow always did).
//    v7.4.6 THE LEGACY SHADOW, RETIRED. Field: "When I click on the tray
//            icon to open the app's window again, I see this ghost shadow
//            that extends to the bottom right." The two DWM-side rebuilds
//            (v7.4.4's frame nudge, v7.4.5's sheet re-commit) shrank the
//            ghost but could not kill it -- because it was never DWM's
//            projection. The class carried CS_DROPSHADOW next to the DWM
//            shadow: win32k's legacy shadow is a separate "SysShadow"
//            sprite drawn OFFSET DOWN-RIGHT of the owner window (that is
//            its whole geometry -- exactly the ghost's shape), and its
//            show/hide lifecycle around a hide-to-tray + reopen cycle is
//            where it goes stale. The v7.4.4 nudge recomputes the win32
//            side and re-anchored the sprite (the ghost shrank to
//            right/bottom); the v7.4.5 sheet re-commit lives entirely on
//            the DWM side and cannot touch it. CS_DROPSHADOW is gone from
//            the class style: no SysShadow window can exist for this
//            window, so no ghost can. The Windows-default drop shadow the
//            field asked for in v7.1.23 is untouched -- it comes from
//            WS_THICKFRAME + the default border color + the glass sheet
//            (v7.1.23/v7.1.27) under DWM composition, none of which move;
//            only a composition-off machine loses the legacy soft edge
//            (the field machine runs composition -- the sheet, the border
//            color and the DWM shadow all read live there). Also in
//            v7.4.6: a plain (no --tray) launch adds the tray icon at
//            startup -- until now the icon rode the first close-to-tray
//            (trayAdd lived in WM_CLOSE), so a fresh launch had no tray
//            presence at all; every start path owns the icon from the
//            first moment now (hint=false: no balloon -- the window IS
//            open). Version steps to 7.4.6.
//    v7.4.5 THE SHEET RE-COMMIT. Field, after v7.4.4: "At least only the
//            right and bottom ghost shadow appears now, but I want to get
//            rid of it. I would do option 2." The v7.4.4 frame-change
//            nudge recomputes the win32 side; DWM's own shadow projection
//            can still resurrect stale (the right/bottom ghost). The
//            sheet is the DWM-side half of the frame commitment, so
//            guiRestoreWindow re-commits it after the nudge, RAD-style
//            (the v7.3.1 WM_DWMCOMPOSITIONCHANGED move) -- twice, because
//            a re-extend of unchanged margins can be filtered: first
//            {0,0,0,0} to drop the stale frame visualization, then the
//            real {0,0,1,0} so frame + shadow rebuild against the live
//            rect. Settled state = the exact v7.1.27 sheet; the bar's
//            bytes and both recipe rows are untouched. Version steps to
//            7.4.5.
//    v7.4.4 THE SHADOW REBUILD. Field, on the tray-reopen screenshot: "I
//            forgot to mention this again, but this is what happens when I
//            close the window and then click on the tray icon to reopen said
//            window." SW_HIDE retires the window's DWM visual (shadow goes
//            with it); SW_SHOW resurrects the window from the frame metadata
//            cached at the last frame change WITHOUT recomputing the NC
//            geometry -- the drop shadow is rebuilt at the stale bounds,
//            detached from the real rect. guiRestoreWindow now fires the
//            WM_CREATE nudge (v7.1.24, RAD main.c) once per restore after
//            the work-area clamp: SWP_FRAMECHANGED|NOMOVE|NOSIZE|NOZORDER|
//            NOACTIVATE -- win32k re-runs WM_NCCALCSIZE, DWM rebuilds frame
//            + shadow against the live rect. Geometry only: the glass sheet,
//            the recipe rows and every painted byte are untouched. Version
//            steps to 7.4.4.
//    v7.4.3 THE INACTIVE ROW, THE FIELD'S GRAY. Field: "Now, I just need
//            the top bar's inactive glass key color to be 43, 43, 43 and
//            that's just it." One color moves: kSheetRowInactive
//            0x80000000 -> 0x802B2B2B -- BGRA(43,43,43,0x80), half-alpha
//            RGB(43,43,43), the recipe's own source gray (the vanilla
//            inactive-border byte v7.3.2 already carried, now one pinned
//            constant with nothing measured behind it); the guiRenderBar
//            brush moves with it (Gdiplus::Color(128, 43, 43, 43)).
//            Nothing else: the alpha stays the half, active stays the
//            glass key BGRA(0,0,0,0), the pin stays a pin. Version steps
//            to 7.4.3.
//    v7.4.2 THE INACTIVE ROW, HALF-ALPHA BLACK. Field, after living with
//            v7.4.1: "Now I see something clever. This means the #696969
//            needs to be #000000 for the inactive window top bar." The
//            observation closes the loop: the DWM's own inactive border
//            is not a gray painted ON TOP of the glass -- it is the
//            glass itself DIMMED 50%, which is half-alpha BLACK and
//            nothing else. A gray source byte double-dims (the gray
//            rides 50% on top of an already-dimmed glass). One byte
//            moves: kSheetRowInactive 0x80696969 -> 0x80000000
//            (BGRA(0,0,0,0x80)); the guiRenderBar brush moves with it
//            (Gdiplus::Color(128, 0, 0, 0)). Active stays the glass key
//            BGRA(0,0,0,0) -- the focused window is never touched.
//            Version steps to 7.4.2.
//    v7.4.1 THE INACTIVE ROW, PINNED. Field: "Now the opposite happens on
//            unfocus. Why is this? Btw, the focused window remains
//            accurate. I just want you to revert those changes." Then the
//            spec: "Just have the glass-effect top border do a gray color
//            for inactive and that's it" -- and the recipe: "have the
//            inactive top border be a half-transparent #696969 upon the
//            window being unfocused, since that's what's apparently being
//            done." It is: the DWM's own inactive border IS half-alpha
//            DimGray, and Discord's custom-frame build shows the same
//            unfocus hole -- the inactive sheet material is the DWM's
//            business, never ours to measure. v7.4.0 (the glass key in
//            BOTH states) went BLACK over a (252,252,252) backdrop on
//            unfocus; the v7.3.0/v7.3.2 tracked imitations drifted from
//            the strips. Both are REVERTED/RETIRED and the row is pinned:
//            BGRA(0,0,0,0) active (untouched -- the focused window stays
//            accurate), BGRA(0x69,0x69,0x69,0x80) inactive -- one constant
//            per state in all three writers, zero measurement, zero latch
//            (guiHoldPxForBackdrop and g_holdLive/g_holdPx are deleted).
//            The DWM's own compose blends it exactly like the strips.
//            Version steps to 7.4.1.
//    v7.3.2 THE HOLD THAT DOES NOT EXPIRE. Field: "I just see a
//            transparency issue on the top border itself ... I think I
//            might have experienced that 240ms timer that redrew the
//            window afterward. Find references of it and also fix the
//            issue how I like it. Basically remove the 240ms timer."
//            Found, every reference: the wall-clock stamp (kHoldMs =
//            240, g_holdUntil) written at WM_NCACTIVATE(FALSE), the
//            clock checks in guiBarPatchSheetRow, guiCommitSheetRowFast
//            and guiFadePresenter, and the presenter's HANDOVER present
//            -- the first tick past the stamp re-landed the recipe's
//            half-alpha row and retired the stamp. That handover was
//            the transparency the field caught: 240 ms after every
//            deactivation the solid, backdrop-tracked border row
//            snapped back to the see-through 50/50 glass blend. The
//            timer is gone. The deactivation hold is a LATCH now
//            (g_holdLive): stamped with the measured backdrop color at
//            WM_NCACTIVATE(FALSE), honored by every writer for the
//            WHOLE inactive period -- the top border stays the solid
//            tracked color until the window activates again, and the
//            glass key (the DWM's own border) returns with the
//            activation exactly as before. The half-alpha recipe row
//            remains only as the ride for a failed measurement (window
//            docked at a monitor edge), unchanged. Nothing else moves:
//            the row-first commit, the lParam -1 answer, the presenter
//            stand-down, DwmFlush -- all v7.3.1. Version steps to 7.3.2.
//    v7.3.1 THE ROW-FIRST COMMIT, THE RAD CONTRACT. Field: "I still
//            sometimes get the one-frame delay of the window border ... I
//            want the accurate window borders from window activation to
//            render every time here. I'm not joking." The residual frame
//            was the one window v7.3.0's DwmFlush() cannot close: the
//            flush retires the compose IN FLIGHT, but the NEXT compose --
//            the one that carries the flip -- starts on the DWM's own
//            cadence, and v7.3.0's commit was the FULL bar paint, a multi-
//            millisecond GDI+ pass (gradients, glyphs, one blit) that
//            lands its row bytes LAST. A flip compose starting inside
//            that window sampled the PRE-flip row -- the active glass key
//            on deactivation, the held opaque row on activation -- and
//            the border read one frame late, "sometimes", wherever the
//            click landed in the compose cadence. Two adoptions from the
//            RAD debugger's win32_window_manager.c (the same main.c
//            geometry, field-proven) close it. (1) THE ROW-FIRST COMMIT:
//            after the latch, the flush and the hold stamp, row 0 reaches
//            the redirection surface ALONE -- one uniform-constant row
//            write into the bar DIB, one 1 px blit, GdiFlush(),
//            microseconds (guiCommitSheetRowFast) -- and the face follows
//            in the same handler with the full paint; the race window
//            collapses from milliseconds to the blit itself. (2) THE
//            lParam -1 ANSWER: WM_NCACTIVATE now returns
//            DefWindowProcW(w, msg, wp, -1) -- the documented convention
//            ("does not repaint the nonclient area to reflect the state
//            change"; RAD: "without this result, stuff flickers") -- so
//            the legacy NC repaint machinery (the themed-frame blit, the
//            mid-transaction WM_NCPAINT it schedules) never runs for the
//            flip; the DWM's own left/right/bottom strips are composited
//            by the DWM regardless, the flip still completes, and the
//            v7.2.8/v7.2.9 WM_NCPAINT dance stays for the message's OTHER
//            sources. Plus two guards the race analysis exposed: the fade
//            presenter thread now STANDS DOWN while the GUI commit is in
//            flight (g_guiRowCommit) -- a tick could read the NEW latch
//            with the OLD hold state between the two writes and re-land
//            the recipe row over the flip -- and WM_DWMCOMPOSITIONCHANGED
//            re-commits the sheet + dark mode + a bar repaint, so a
//            composition restart (driver reset, RDP) can no longer leave
//            row 0 riding a dead extend (RAD re-extends for the same
//            reason). Version steps to 7.3.1.
//    v7.3.0 THE CHROME CONTRACT, TRACKED. Field: "sometimes for a split
//            second the window borders stop being accurate until the next
//            frame. Really, the {0,0,1,0} should be drawn constantly.
//            Google chrome doesn't have this issue." Two truths became
//            code. (1) The sheet row is never "drawn constantly": the
//            {0,0,1,0} extend is a ONE-TIME GEOMETRY COMMITMENT, and the
//            row's final look is a DWM-side blend of OUR last-written
//            bytes with the sheet's ANIMATING activation visuals, re-baked
//            only when the window presents or the fade ticks -- between
//            re-bakes the row is the LAST BAKE. Two windows of
//            inaccuracy remained in v7.2.15: a compose already in flight
//            at the click can carry the flip off a surface snapshot taken
//            before our bytes existed (the "sometimes, until the next
//            frame" frame), and the ~200 ms fade itself blends the
//            half-alpha row against animating visuals (the "split
//            second"). The first is closed by REINSTATING v7.2.2's
//            DwmFlush() inside WM_NCACTIVATE -- it retired with the mouse
//            hook in v7.2.14 -- before the pre-flip present, both
//            directions. The second is closed by adopting the CHROME
//            CONTRACT for the deactivation: Chromium repaints its frame
//            synchronously inside WM_NCACTIVATE, returns TRUE without
//            DefWindowProc, and delivers its inactive border as a SOLID
//            theme color in its own atomically-presented surface -- no
//            alpha-carrying row, no glass blend to re-bake, nothing to
//            fade or sample stale. So on WM_NCACTIVATE(FALSE) row 0 is
//            now OPAQUE at the settled recipe composite over the CURRENT
//            backdrop, computed live (guiHoldPxForBackdrop: one BitBlt of
//            the desktop strip above the window's top edge into a
//            persistent DIB, sparse scan of the rows farthest from our
//            own drop shadow, median by luma -- v7.2.13's estimator
//            verbatim, whose look the field approved; the MACHINE around
//            it is what v7.2.14 retired, and none of it returns: no
//            measured cache, no seeder, no mouse hook, no tail timer).
//            The hold is a wall-clock stamp (240 ms, ~the DWM's 200 ms
//            border fade + one compose): guiBarPatchSheetRow honors it on
//            EVERY painter, the fade presenter's own train hands it back
//            (the first tick past the stamp presents the recipe's
//            half-alpha row and retires the stamp -- no tail timer, the
//            train IS the handover), and the clock check makes it
//            self-expiring, so a hold can never outlive the fade window.
//            Over an unchanged backdrop the handover is invisible (the
//            held color IS the recipe's settled composite there); over a
//            changed one it is a one-snap re-convergence. Measurement
//            failure (window top at a monitor edge) rides the vanilla
//            recipe row exactly as v7.2.14 did. Version steps to 7.3.0.
//    v7.2.15 THE QUEUE-PROOF FADE, THE QUIET BUTTONS. Field: "now I
//            sometimes get a deactivate redraw delay" + "some buttons
//            still flicker". The delay WAS the fade-tracking burst's
//            ride on WM_TIMER: the lowest-priority message in the
//            queue, synthesized only when the queue runs empty -- and
//            while the engine runs the queue is regularly fed (the
//            250 ms log drains, the status band, the pane repaints),
//            so burst ticks landed late or in clumps, and each missed
//            tick left the DWM's presentation-time sheet blend frozen
//            at the previous compose (v7.1.30). The burst is now a
//            dedicated PRESENTER THREAD kicked by an event at every
//            activation change: it owns a private 1 px row DIB (the
//            row is one uniform constant in both states), re-presents
//            it twenty times ~20 ms apart with GetDC/BitBlt/GdiFlush
//            from OUTSIDE the message queue, and a kick landing
//            mid-run restarts the train (the last state wins). Timer 4
//            and g_bakeTicks are retired; g_ncActive is atomic (the
//            thread reads it). The flicker WAS the erase mismatch: the
//            BUTTON control erases its rect with the WM_CTLCOLORBTN
//            brush BEFORE sending WM_DRAWITEM, and the answer was
//            always g_brBg while the drawitem erase paints g_brPanel
//            under every on-page face -- so toggles, pills and slot
//            selectors flashed the app background between their own
//            pixels on every press/toggle/preset repaint. WM_CTLCOLORBTN
//            now answers the same per-button brush WM_DRAWITEM erases
//            with (g_brPanel on the panels, g_brBg on the bottom bar):
//            the erase pass is pixel-identical to the face's own
//            background and the intermediate frame ceases to exist.
//    v7.2.14 THE VANILLA DEACTIVATION -- the opaque instant-row machine is
//            RETIRED. Field: "I still see the top border as opaque. And I
//            still see a 300ms delay for after deactivation when the
//            window's borders would be redrawn." Both symptoms ARE the
//            machine: the row is opaque BY DESIGN (an opaque pixel on the
//            glass sheet shows as-is, covering the DWM's border fade) and
//            the ~300 ms IS the hold window (the 400 ms tail tick that
//            handed the row back to the recipe bytes). A constant laid
//            OVER the fade can never be the vanilla look -- wrong over an
//            unmeasured backdrop, or frozen past the fade. So the machine
//            goes: the early-present WH_MOUSE_LL hook, the tracked hold +
//            its backdrop strip read, the measured cache + its screen
//            readbacks, the seeder (timer 5) and the 400 ms tail. What
//            remains is the vanilla path: the v7.2.3 NC-flip present (the
//            whole bar -- inactive face + the recipe's half-alpha row --
//            painted and GdiFlush()ed INSIDE WM_NCACTIVATE, before
//            DefWindowProc flips the frame), the v7.2.9 symmetric
//            activation present, the v7.2.8 forced synchronous frame
//            paint at WM_ACTIVATE(WA_INACTIVE), and the v7.1.31
//            fade-tracking burst -- now a cheap 1 px strip re-present
//            (twenty 20 ms ticks, no GDI+ pass) so the presentation-time
//            sheet blend cannot freeze mid-fade. The deactivated top
//            border is the recipe's half-alpha gray composited by the
//            DWM's glass, fading natively: the exact transition every
//            vanilla Windows 10 window shows.
//    v7.2.13 THE HOLD TRACKS THE BACKDROP. Field: "Thanks, but I still
//            get a white top border bar." The screenshot settles it: the
//            window INACTIVE over a dark video (and half over a white
//            explorer) shows the top border row as ONE uniform opaque
//            RGB(170,170,170) line across BOTH backdrops -- while the
//            DWM's own left strip blends dark over the same video. 170
//            is exactly the settled composite over PURE white
//            (half of gray85 + half of 255): the row was replaying the
//            MEASURED CACHE -- the instant row's constant, captured at
//            the tail of an earlier fade over a white backdrop. The
//            instant row is opaque BY DESIGN (opaque never fades), but a
//            constant is only right over the backdrop it was measured
//            on: on the white test surface the stale replay blended in
//            invisibly, over the dark video the same replay IS the white
//            bar -- on the hook's first frame (the early present) and
//            for the whole 400 ms hold after every unfocus. THE FIX: the
//            hold color is no longer a memory, it is COMPUTED at the
//            moment of deactivation from the backdrop actually behind
//            the row (guiInstantRowForBackdrop): the settled recipe
//            composite is (43 + 127*backdrop/255) per channel, and the
//            backdrop is the visible desktop strip directly above the
//            window's top edge -- one BitBlt into a persistent DIB, a
//            sparse scan of the rows farthest from our own drop shadow,
//            median by luma (the measure's own statistic). The held row
//            then equals what the settled blend WOULD show over the
//            current backdrop, so it never reads white over dark
//            content and the handover to the recipe bytes at the tail
//            is invisible. The measured cache (g_instantInactive)
//            demotes to the fallback for a failed strip read; the hook's
//            early present computes the color live too (its stale-cache
//            front row was the first white frame of every click-away),
//            so the instant row works from the FIRST deactivation of a
//            session (no cache needed), and the 20 x 20 ms no-cache
//            fade-tracking train retires -- the hold engages on every
//            deactivation now, the train survives only when no color is
//            readable at all. Belt: the hold carries a wall-clock stamp
//            and any paint 600 ms past the latch releases it (a hold can
//            never outlive the fade window again, whatever a timer
//            path does), and the measure tick clears a lingering hold
//            before reading the screen (the cache must measure the
//            settled recipe row, not our own replay). Version steps to
//            7.2.13.
//    v7.2.12 THE HOOK THREAD GOES QUIET + THE TRAY AUDIT. Field: "while the
//            window runs it makes my mouse lag -- look for any symptoms".
//            The GUI thread answers the system-wide WH_MOUSE_LL hook (the
//            zero-frame row delivery), so every mouse event on the desktop
//            queues behind whatever that thread is doing, and four things
//            kept it busy: (1) the settle burst re-rendered the whole bar
//            twenty times at 50 Hz after EVERY activation change even when
//            the measured cache made all twenty renders identical pixels --
//            with a cache the hold now spans the fade with ZERO re-renders
//            and one tail tick at 400 ms (the 20 x 20 ms train survives only
//            for the no-cache first-run fade tracking); (2) the measure-retry
//            tail re-rendered the bar on every 250 ms retry tick forever --
//            the retry is a bare re-measure now; (3) guiMeasureInstantRow
//            did up to 36 synchronous GetPixel screen readbacks per scan --
//            ONE BitBlt into a persistent 1-row DIB + an in-memory scan
//            replaces them, same pixels, same guards; (4) g_lastHealth was
//            a plain std::string written by the engine thread and read by
//            the GUI thread with no lock -- it rides g_logCS now. TRAY:
//            the close-hint balloon was dead code (trayAdd early-returns
//            while the icon is already in the tray -- it shows on WM_CLOSE
//            now, still capped at three per session); a delayed sign-in add
//            left the generic tooltip while the engine ran (the tip re-syncs
//            the moment the icon lands); the tray icon loaded the 32 px
//            shell icon and the tray down-scaled it (small icon size now);
//            explorer restarts deleted + re-added the icon TWICE (both
//            windows answered TaskbarCreated -- the owner window answers
//            once now, and re-adds keep the original owner); a failed add
//            could orphan the 2 s retry timer on the surrogate; a tray-menu
//            Start with unset devices died silently (balloon now). Version
//            steps to 7.2.12.
//    v7.2.11 THE LATCH ANSWERS FOR EVERY PATH. The field's second tape
//            (60 fps, the top border parked on the white titlebar of OBS):
//            on EVERY unfocus the deactivation plays one correct inactive
//            frame, then TWO frames where the caption flips back to BLACK
//            and the top border VANISHES against the white surface, then
//            the settled inactive face -- the exact "redrawn as the input
//            has never been gotten yet until the second frame" report, on
//            the version that already carries the ever-seeded cache. The
//            tape kills the no-cache theory for this artifact: the flash
//            is not the row riding the glass fade, it is a STALE FACE --
//            a painter running between WM_NCACTIVATE(FALSE) and
//            WM_ACTIVATE (the queue's view of activation has not caught
//            up; GetActiveWindow still returns us) that read the plain
//            queue view in guiPaintBar and re-landed the ACTIVE bar: the
//            black caption AND the ACTIVE row bytes, alpha 0 = bare glass
//            = the bright row over the light backdrop. v7.2.9 taught
//            WM_NCPAINT to follow the NC latch (g_ncActive, the frame's
//            own activation state, latched inside the transaction); this
//            version HOISTS that latch into guiPaintBar itself -- the one
//            function every painter passes through (WM_PAINT, the bar
//            hover paths WM_NCMOUSEMOVE/WM_MOUSEMOVE, the settle-burst
//            timer ticks, applyTheme's synchronous repaint): when the
//            latch and the queue view disagree the transaction is still
//            open and the LATCHED state paints, so no path can re-land a
//            stale face in the transaction window anymore; after
//            WM_ACTIVATE the views agree and every path reads the plain
//            truth exactly as before. The force flags (v7.2.3 deactivation
//            pre-flip present, v7.2.9 symmetric activation present and
//            WM_NCPAINT mid-transaction branch) keep winning unchanged.
//            Version steps to 7.2.11.
//    v7.2.10 THE EVER-SEEDED CACHE. The field: "My only issue is that
//            the window titlebar's top border is flashing whenever I
//            deactivate the window... the window is redrawn as the
//            input has never been gotten yet until the second frame."
//            That is the NO-CACHE deactivation, still, on a machine
//            where v7.2.9's median scan never even gets to run: every
//            instant machine on the row (the v7.2.1 hook early
//            present, the v7.2.0 opaque hold at WM_NCACTIVATE and
//            WM_ACTIVATE) gates on g_instantInactive, and the cache's
//            ONLY writer was the burst-tail measure -- twenty 20 ms
//            ticks that must run UNINTERRUPTED while the window STAYS
//            inactive, plus one more tick. The field's own test loop
//            defeats it: click away, click back inside half a second
//            -- WM_ACTIVATE resets g_measurePending, the burst
//            re-arms, the measure tick lands while ACTIVE
//            (guiMeasureInstantRow bails), the retry wants the window
//            to STILL be inactive, the timer dies -- and the cache
//            stays empty for the whole session. Every deactivation
//            then rides the DWM's transition: row 0 is the recipe's
//            HALF-ALPHA bytes, alpha-carrying pixels on the extended
//            sheet are owned by the glass blend while the activation
//            transition runs, and the composes that carry the flip
//            show the PRE-INPUT (active) blend until the settled gray
//            lands -- the flash, every time. The fix is a SEEDER of
//            its own: timer 5 at 250 ms, armed the moment the sheet
//            extends, ALIVE while g_instantInactive is empty and
//            owned by NO other path -- WM_ACTIVATE cannot reset it,
//            the burst cannot kill it. Each tick: hidden/iconic =
//            nothing; within 450 ms of the last activation change =
//            nothing (the fade owns the row there; a mid-fade sample
//            would cache the bright glass); otherwise
//            guiMeasureInstantRow runs -- any quiet inactive stretch
//            (the watched deactivation itself, the gap of a quick
//            toggle, the first idle seconds after launch) seeds the
//            cache, and the first success kills the timer FOREVER
//            (the burst tail owns the refresh from there; the cache
//            is never cleared, so the seeder's job is once per
//            session). From the first seeded moment every
//            deactivation is the v7.2.3 ordering with the v7.2.0
//            opaque row: the flip compose reads OUR bytes -- no
//            glass, no fade, no second frame. The one deactivation
//            the seeder cannot help is the first-ever one (nothing
//            settled has ever existed to measure). Version steps to
//            7.2.10.
//    v7.2.9 THE ONE-FRAME ROW, TRACED AND KILLED. The field: "I still
//            see the top bar thing being delayed by one frame. Trace
//            the exact sequence for deactivation and fix it once you
//            identify the root cause." Traced, on the field's own 60 fps
//            tape and in this code: the deactivation sequence is (1)
//            the click, (2) the WH_MOUSE_LL early present -- SKIPPED,
//            it requires a measured cache; (3) WM_NCACTIVATE(FALSE)
//            paints the whole bar inactive inside the transaction: the
//            FACE is opaque client pixels and displays AS-IS at the
//            flip compose (the proven titlebar fix), but row 0 without
//            a cache is the recipe's HALF-ALPHA BGRA(43,43,43,128) --
//            and alpha-carrying pixels on the extended glass sheet are
//            owned by the DWM's glass blend while the activation
//            transition runs, so the row cannot show its settled
//            composite at the flip compose; (4) the flip compose flips
//            the DWM's own strips and our face; (5) WM_ACTIVATE -- one
//            queue hop later -- re-presents the row, which lands the
//            NEXT compose: ONE FRAME LATE, every time. The root cause
//            is upstream of all of it: guiMeasureInstantRow could never
//            seed the cache on this desktop -- it required ALL THREE
//            fixed points (left-40 / center / right-40) uncovered AND
//            agreeing within +/-2, and the field's tape shows twinspeak
//            sitting PARTIALLY BEHIND covering windows (only a sliver
//            of the top row escapes), so the guards fail, the cache
//            stays empty, and the hook and the opaque hold -- the two
//            machines that make the row instant -- never engage. Three
//            fixes: (a) THE MEASURE SCANS the row every 24 px, keeps
//            every guarded point, takes the MEDIAN -- any single
//            visible point seeds the cache, partial cover no longer
//            starves it (the +/-2 gate is retired with it: the blend
//            legitimately varies along the row with the backdrop);
//            (b) WM_NCPAINT now paints the NC-LATCHED state (latched
//            at WM_NCACTIVATE) whenever the queue has not caught up --
//            a WM_NCPAINT that arrives INSIDE the transaction can no
//            longer repaint the STALE face and revert the pre-flip
//            present; (c) THE SYMMETRIC ACTIVATION PRESENT:
//            WM_NCACTIVATE(TRUE) paints the ACTIVE bar (row 0 black =
//            the glass key) before DefWindowProc flips, so activation
//            gets the same zero-frame ordering deactivation has had
//            since v7.2.3. With the cache seeded the deactivation row
//            is the OPAQUE measured composite from the flip compose
//            on -- no glass, no fade, no frame late; the burst tail
//            still hands it back to the recipe's real translucent
//            border once the fade has settled. Version steps to 7.2.9.
//    v7.2.8 BACK TO THE 7.2.3 BASE + THE POST-FLIP NCPAINT. The field:
//            "Go back to here, because that was when I had almost
//            had it. Make v7.2.8 with it. And lastly, make it so the
//            ncpaint happens immediately after you deactivate the
//            window." The v7.2.5..v7.2.7 strip experiments are
//            RETIRED whole (the side-strip samplers, the staged
//            sheet, the computed covers): GetPixel reads the GDI
//            surface, the DWM's border lives only in the compositor,
//            and no owned opaque color imitates a blend -- every one
//            of those covers was a guess wearing the border's
//            clothes. The base is v7.2.3 VERBATIM: the NC-flip
//            present at WM_NCACTIVATE(FALSE) (the proven pre-flip
//            present, two tapes clean), the opaque hold ONLY with a
//            measured cache, and the settled row = the recipe's
//            half-alpha BGRA(43,43,43,128) -- the REAL translucent
//            border the DWM composites over the sheet, the same
//            material the left/right/bottom strips carry: "almost
//            had it." What the 7.2.3 tape still caught was the row
//            BETWEEN states in the first post-flip composes, and the
//            fix is the field's own last ask, verbatim: WM_NCPAINT is
//            now HANDLED -- the message win32k sends when it redraws
//            the frame right after the activation change -- and the
//            bar (face + row 0) is repainted INSIDE that pass, with
//            the frame's own redraw, not a queue hop behind it. The
//            plain truth paints itself there: post-deactivation the
//            transaction has closed, GetActiveWindow() has moved on,
//            and guiPaintBar's plain read picks the inactive face;
//            post-activation it picks the active one (row 0 black =
//            the glass = the DWM's own frame). Belt: WA_INACTIVE (the
//            first message AFTER the transaction) also FORCES the
//            frame paint synchronously -- RedrawWindow RDW_FRAME |
//            RDW_INVALIDATE | RDW_UPDATENOW | RDW_NOERASE dispatches
//            WM_NCPAINT inside the WM_ACTIVATE call stack, because
//            the DWM can draw the flip without ever asking us to
//            repaint -- so the NC paint happens IMMEDIATELY after
//            the deactivation, by construction, on every path a
//            window can see. Idempotent with the burst and every
//            other presenting path (same buffered bytes, GdiFlush()
//            at the end of guiPaintBar); DefWindowProc still draws
//            the real frame from the common tail. Version steps to
//            7.2.8.
//    v7.2.3 THE NC-FLIP PRESENT. The field: "the top bar still doesn't
//            want to cooperate. On google chrome, the top bar going to
//            the inactive state is instant. Look at the frames from the
//            video and you'll see what I mean." The frames, decoded at
//            60 fps: deactivating, the border row sits on its active
//            composite for one frame, then goes BARE GLASS -- brighter
//            than either endpoint -- for two to three frames, and only
//            then lands on the settled inactive gray; the bar face (the
//            title text) flips on that same last frame. Activating is
//            already instant. The reason: the DWM re-bakes the extended
//            sheet row at the compose that carries the activation flip,
//            and that compose happens INSIDE the deactivation
//            transaction -- WM_NCACTIVATE is sent within it, WM_ACTIVATE
//            is only POSTED after it -- so the flip compose always reads
//            the row the ACTIVE state last wrote: alpha 0, bare glass
//            (the bright flash), and the inactive bytes every later path
//            writes (the v7.2.2 flushed hook present, WM_ACTIVATE's blit,
//            the burst) land one to three composes late. The fix rides
//            the one message that arrives in time: WM_NCACTIVATE(FALSE).
//            BEFORE DefWindowProc flips the frame state, the handler
//            paints the WHOLE bar inactive -- face and row 0 -- into the
//            buffer and GdiFlush()es it into the redirection surface;
//            win32k cannot resume the transaction until the WndProc
//            returns, so the flip compose reads inactive bytes BY
//            ORDERING: no glass frame, no stale face, one composed frame
//            -- Chrome-instant -- with or without the measured cache
//            (with it, row 0 is the opaque settled color; without it, the
//            recipe bytes ride the fade exactly like a native frame's
//            own strips do). The v7.2.1 mouse hook stays as the belt for
//            the click paths; WM_ACTIVATE still arms the burst (its
//            blit now repaints an already-inactive face -- a visual
//            no-op that keeps the fade tracking). And the cache seed
//            learns to RETRY: the burst-tail measurement bails on
//            transient guards (a covered row, a compose in flight), and
//            one bail used to leave the cache empty until the next full
//            burst; while the window sits inactive with no cache the
//            measure now re-arms at 250 ms until it succeeds, so the
//            opaque instant row engages from the first steady
//            deactivation. Version steps to 7.2.3.
//    v7.2.2 THE FLUSHED EARLY PRESENT. The field: "I still see that when
//            the window goes unfocused that it still shows the stale
//            version which immediately goes to the official unfocused
//            window frame exactly one refresh frame later." The v7.2.1
//            hook fired and patched the row, but its bytes were not
//            first to the surface: gdi32 BATCHES drawing calls per
//            thread, so the hook's unflushed BitBlt sat in user memory
//            while win32k resumed the activation transaction, the DWM
//            composed the flip against the OLD row, and the batch landed
//            one composed frame later -- deterministically. And a
//            composition already in flight when the click landed sampled
//            the old row before the click existed, yet can still carry
//            the flip. The hook now orders three steps before it
//            returns: DwmFlush() waits out the in-flight compose (after
//            it, every compose that can carry the flip starts after our
//            write and must sample it), the present shrinks to its actual
//            work -- patch row 0 of the existing bar buffer and blit the
//            1 px strip (the face stays active until WM_ACTIVATE anyway;
//            v7.2.1's full GDI+ re-render bought ~2 ms of unguarded
//            time) -- and GdiFlush() puts the bytes in the win32k
//            redirection surface BEFORE the hook returns; win32k cannot
//            resume the transaction until then, so the flip compose
//            reads the row by ordering, not by luck. guiPaintBar ends
//            with GdiFlush() too, so the WM_ACTIVATE blit and the burst
//            ticks stop waiting for an arbitrary batch flush. Version
//            steps to 7.2.2.
//    v7.2.1 THE ZERO-FRAME ROW + THE NAME SPLIT + A CLEAN KILL. The
//            field: "I still see the inactive window painted one frame
//            late." It does: WM_ACTIVATE hops the message queue AFTER
//            win32k has already flipped the DWM's own border strips, so
//            the first presentation that could carry the row always
//            misses the activation frame by one hop. v7.2.1 buys the
//            hop back with a low-level mouse hook on the (idle,
//            pumping) GUI thread: a button-down OUTSIDE our window
//            arrives BEFORE the activation transaction starts, and the
//            hook presents the measured inactive row right there -- the
//            border is on screen in the same composed frame as the
//            DWM's own flip (zero-frame). A click that never deactivates
//            us (menus and other non-activating surfaces) self-heals
//            within one 20 ms burst tick; Alt-Tab and programmatic
//            switches keep the queue path (one frame -- there is no
//            earlier signal a window can see). Naming: taskbar,
//            Alt-Tab, the duplicate-instance box, the tray icon and the
//            bar's brand text become "TidyVision TwinSpeak"; the hidden
//            tray surrogate window and the PE FileDescription keep
//            "TwinSpeak Control Panel" (Task Manager's window/process
//            entries). Tray ghosts: a force-killed twin (taskkill /F)
//            never runs WM_DESTROY, so its icon sits in the tray until
//            hovered -- every extra launch then reads as "another
//            icon". New `twinspeak.exe --exit` asks the running
//            instance (WM_APP+6, UIPI-allowed) to stop cleanly and
//            remove its icon; the duplicate box now recommends it
//            instead of taskkill. Version steps to 7.2.1.
//    v7.2.0 THE INSTANT INACTIVE BORDER + THE NEW NAME. The field: "for
//            the real challenge, make it so the inactive-window borders
//            show instantly", the app title becomes "Twinspeak Control
//            Panel", version steps to 7.2.0. The burst (v7.1.31) still
//            converges through the DWM's ~200 ms glass fade -- the border
//            arrives WITH the fade, not before it. The way out: an OPAQUE
//            non-black pixel on the sheet displays AS-IS (no glass in the
//            composite, nothing to fade), and the right color is knowable
//            -- it is what the settled recipe composite ACTUALLY
//            produced. So v7.2.0 measures it and replays it: at the end
//            of every burst (settled, inactive, visible, uncovered --
//            WindowFromPoint guards every sample) three GetPixel points
//            along the window's top row are read off the screen DC;
//            agreeing within +/-2 per channel they become
//            g_instantInactive. The NEXT deactivation holds row 0 opaque
//            at that color through the whole fade window -- the border
//            simply is there on the first frame -- then hands it back to
//            the recipe's half-alpha form once the fade has settled (an
//            invisible swap over an unchanged backdrop; a one-snap
//            re-convergence over a changed one) and re-measures one tick
//            later. The first deactivation ever has no cache: v7.1.31's
//            tracked fade runs once and seeds it. Titles: window, bar,
//            tray tooltip/balloons and the PE FileDescription/ProductName
//            now say "Twinspeak Control Panel" (AppUserModelID, company,
//            copyright and exe name untouched).
//    v7.1.31 THE SETTLE BURST. The field: "make it so that when the
//            window goes unfocused that it immediately updates the
//            window." v7.1.30's single 400 ms bake worked but read as a
//            visible delay: the row sat on its mid-fade composite for
//            two fifths of a second, then snapped. Fix: WM_ACTIVATE now
//            arms a BURST -- timer 4 at 20 ms, twenty re-presents
//            (~400 ms) -- so the sheet row is presented continuously
//            across the DWM's ~200 ms activation fade and tracks it
//            frame by frame, reading inactive the moment the fade lands
//            (the same schedule the DWM's own NC strips follow; nothing
//            snaps). The counter re-arms with the timer on rapid focus
//            toggles, last state wins.
//    v7.1.30 THE SETTLE BAKE. The field (v7.1.29, bytes verified right):
//            "Maybe try RGB(0, 0, 0) regardless of active? Btw, when I
//            hover the close button, the inactive border color's top
//            piece actually cooperates. Why is this?" Answer: the row
//            bytes are IDENTICAL with or without the hover -- same bytes,
//            wrong color at deactivation, right color seconds later, so
//            the TIMING is the bug. The DWM evaluates the extended-sheet
//            blend WHEN THE WINDOW PRESENTS NEW PIXELS for the row, not
//            continuously while its activation state settles. WM_ACTIVATE
//            arrives BEFORE the DWM's ~200 ms activation fade has run, so
//            the deactivation blit baked the 50/50 blend against the
//            STILL-ACTIVE sheet and the wrong composite stuck (nothing
//            re-presented the row). The close hover re-presents the bar
//            seconds later -- DWM fully inactive by then -- and the same
//            bytes bake correctly. Fix: WM_ACTIVATE schedules a one-shot
//            400 ms re-blit (timer 4) that presents the row against the
//            SETTLED state (both directions; focus gain has the same race
//            in reverse). Opaque black regardless of active is NOT
//            adopted: black serves the ACTIVE sheet only (black = show
//            the glass = the accent frame); inactive, the bare sheet has
//            no border color at all (v7.1.29's screenshot measured
//            #FFFFFF on it), so the semi-transparent premultiplied gray
//            IS the delivery.
//    v7.1.29 THE ALPHA NEVER LEFT THE BUILDING. Field screenshot, window
//            unfocused: the top row read #FFFFFF (the bare light-mode
//            sheet) while the DWM's own left/right edges read #AAAAAA.
//            Root cause: the bar buffer was a CreateCompatibleBitmap DDB
//            -- DDBs cannot hold an alpha channel, so v7.1.28's half-
//            alpha row reached the redirection surface as alpha 0 =
//            fully transparent = the bare sheet. Fix: the buffer is a
//            32bpp top-down DIB section now, and after the GDI+ pass the
//            sheet row is written BYTE-DIRECT in the recipe's premulti-
//            plied form -- active BGRA(0,0,0,0), inactive BGRA(43,43,43,
//            128) (= gray85 at 50%: "multiply it by the alpha", 85*0.5 =
//            43). Over the field's white desktop the row now composites
//            to ~#AAAAAA, the same as the DWM's own edges.
//    v7.1.28 THE INACTIVE TOP BORDER. The field: "when the window turns
//            unfocused, I still see the top border not proper like the
//            left, right and bottom." v7.1.27 composited the inactive row
//            as an OPAQUE lerp toward RGB(85,85,85) -- a fixed color that
//            can never track what is behind the window, unlike the DWM's
//            own semi-transparent borders on the three NC strips. The
//            recipe is explicit: inactive, you draw a gray SEMITRANSPAR-
//            ENT border -- gray = roundf(85*0.5) = 43, alpha = 0.5, i.e.
//            RGBA(43,43,43,128). The pixel's ALPHA is the delivery: the
//            DWM blends the extended sheet row with the client pixel by
//            that alpha, so the row composites 50/50 with the sheet --
//            the same semi-transparent inactive border the strips carry.
//            To let GDI+ actually write that alpha (src-over onto opaque
//            pixels would flatten it back to 255) the bar DIB is now
//            cleared transparent every frame before the face repaints it
//            opaque. Also: the in-app version string still said v7.1.25
//            (missed two bumps) -- fixed.
//    v7.1.27 THE REAL TOP BORDER, VANILLA AT LAST. From the field: with
//            Windows' "show accent color on the following surfaces: title
//            bars and window borders" the LEFT/RIGHT/BOTTOM border pieces
//            follow the Windows colors -- they are real NC strips from the
//            WM_NCCALCSIZE insets, so the DWM draws its real border there
//            -- while the TOP row stayed our paint (the fake shadow's
//            opaque gray: never half-transparent, never accent). The top
//            cannot be inset like the sides (any top gap makes the DWM
//            paint a ghost caption OUTSIDE the window rect), so the recipe
//            the native surfaces use is adopted: DwmExtendFrameIntoClient-
//            Area {0,0,1,0} extends the DWM glass sheet 1px into the
//            client's top row, and while ACTIVE the bar paints that row
//            PURE BLACK -- black on the sheet IS the DWM frame, so row 0
//            shows the window's REAL top border: the accent color when the
//            Windows override is on, the default SEMI-TRANSPARENT gray
//            when it is not -- vanilla on all four sides. DWMWA_USE_
//            IMMERSIVE_DARK_MODE rides along, always on (attribute 20,
//            fallback 19): without it the DWM paints that sheet WHITE in
//            light mode. While INACTIVE the DWM draws no border on the
//            sheet, so the row is composited by hand: the face top blended
//            50% toward a neutral RGB(85,85,85). The fake-shadow recipe is
//            retired, kept only as the fallback if the extend call fails.
//    v7.1.26 THE GRADIENT LEAVES ROW 0 + THE WINDOW IS UNICODE, END TO END.
//            (a) THE TOP EDGE, from the field: the top thin border still
//            shows "color" instead of the half-transparent gray. The bar
//            face's LinearGradientBrush STARTED at row 0, so its tinted
//            top stop colored the shadow line's row on every dark theme.
//            The gradient fill is offset 1px DOWN and runs 1px SHORTER
//            (the brush rides along) -- row 0 belongs to the fake top
//            shadow alone -- and the shadow line goes back to the
//            example's own recipe VERBATIM: a NEUTRAL RGB(100,100,100)
//            (a soft shadow on light faces, a quiet gray edge on dark
//            ones, never a theme tint), blended 50/50 toward the face top
//            while inactive. (b) THE "T" LABEL: the field still saw the
//            one-letter taskbar stub AND Task Manager listing the window
//            as "T". Two roots, both ours. FIRST, the window was an A/W
//            hybrid: the class registered RegisterClassExW, the window
//            created CreateWindowExA, and guiWndProc's fall-through ran
//            DefWindowProcA -- so the shell's title reads crossed the A/W
//            boundary, and an ANSI read of a UTF-16 title returns exactly
//            the FIRST CHARACTER ("T") and stops at the NUL -- the
//            byte-level signature both shell surfaces showed. The window
//            is Unicode end to end now: CreateWindowExW + DefWindowProcW,
//            and the title is the full brand "TidyVision TwinSpeak" (the
//            bar keeps drawing its own text). SECOND, the redundant
//            ITaskbarList::AddTab/ActivateTab registration is RETIRED: a
//            visible top-level window gets its native taskbar button
//            anyway, and Win11's labeled taskbar renders AddTab items as
//            minimal-width TABS (icon + first letter) -- the stub's other
//            half. Hiding still removes the button natively. out1/out2
//            sample paths untouched.
//    v7.1.25 TWO FIELD BUGS, ONE DARK-THEME, ONE SHELL. (a) THE TOP EDGE:
//            "the top edge of the window being black", dark themes ONLY.
//            The v7.1.24 fake top shadow (main.c's 1 px row) went out as
//            cPanel2 pushed 45% toward black -- a plausible shadow on the
//            light themes, near-BLACK on every dark one (the field's DARK
//            BLUE measured RGB(12,15,22) against a RGB(25,27,33) face
//            top -- exactly the formula's output). The example itself
//            licenses the recolor ("you might need to tweak the colors
//            here based on the color scheme of your app"): the row now
//            paints PLAIN cPanel2 -- the theme edge color the bar's 1 px
//            bottom edge already uses -- so top and bottom chrome match,
//            nothing blends toward a color the theme does not own, and
//            the inactive blend (toward the face top) only softens it.
//            (b) THE TASKBAR LABEL: "the taskbar name being a single
//            letter" AGAIN, with the v7.1.23 process AUMID verbatim in
//            the binary. The process-wide claim is kept (hardened with a
//            LoadLibrary fallback, both outcomes logged), but the shell
//            reads a WINDOW's identity off the window itself now: the
//            panel claims System.AppUserModel.ID = "TidyVision.TwinSpeak"
//            through SHGetPropertyStoreForWindow + IPropertyStore::
//            SetValue -- the same property a Start-menu shortcut carries,
//            resolved dynamically (the house ITaskbarList trick), no new
//            headers, set before the first paint and before tbShowTab.
//            out1/out2 sample paths untouched.
//    v7.1.24 KEEP-ALIVE 40 Hz @ 0.005 + THE WINDOW IS main.c: two field
//            asks. (a) THE KEEP-ALIVE: the built-in out2 tone moves from
//            1 Hz @ 0.0001 (~-80 dBFS) to 40 Hz @ 0.005 (0.5%, ~-46 dBFS)
//            -- a wobble the cheap USB amp's front end can actually grip,
//            still far below hearing; the cycle table is generic in the
//            rate (48000/40 = a 1200-sample cycle), phase-continuous as
//            always, post-mix as always. Banner prints 40 Hz @ 0.50%.
//            (b) THE WINDOW: the hand-rolled v7.0.9 caption (client ==
//            window, HTCAPTION strip, the 0x00AE/0x00AF + WM_NCPAINT +
//            WM_NCACTIVATE self-heal circus, the v7.1.23 pressed face) is
//            REPLACED with the proven Win32 custom title bar example the
//            field supplied (main.c): WS_THICKFRAME|WS_SYSMENU|
//            WS_MAXIMIZEBOX|WS_MINIMIZEBOX; WM_NCCALCSIZE insets the frame
//            left/right/bottom so the DWM border + shadow own a real NC
//            strip and no frame painter can strike into client pixels;
//            WM_NCHITTEST defers to DefWindowProc for the resize edges,
//            re-answers HTTOP for the top band, HTCAPTION across the bar;
//            caption buttons MINIMIZE + CLOSE (no maximize -- the size
//            lock refuses SC_MAXIMIZE/SC_SIZE and a dead button is a lie)
//            with the hovered slot in GWLP_USERDATA fed by WM_NCMOUSEMOVE
//            and dispatched in WM_NCLBUTTONUP; WM_NCRBUTTONUP opens the
//            system menu with the item states the size lock honors (one
//            deviation: return 0 -- DefWindowProc would stack its own
//            SC_MOUSEMENU menu on top); WM_SETCURSOR answers the arrow;
//            WM_CREATE nudges the frame; the example's fake top shadow
//            survives in the theme's edge color; the bar's buffered theme
//            renderer keeps its gradient, title and dimming; the close
//            hover is the example's red with a white X (the pressed face
//            retires with the client-side click machinery -- the example
//            acts on NCLBUTTONUP while hovered); the creation size, the
//            WM_WINDOWPOSCHANGING pin and WM_GETMINMAXINFO grow by the
//            insets so the designed 880x620 CLIENT is untouched; SC_RESTORE
//            passes again (the taskbar's restore click serves the new
//            minimize). The theme-measured caption height, the theme's
//            DrawThemeTextEx title and the HTMAXBUTTON/SnapLayout hook are
//            deliberately NOT adopted: kCapH is the layout contract, the
//            bar keeps its own brand text, and there is no maximize button
//            to serve. out1/out2 sample paths unchanged except the tone.
//    v7.1.23 SQUARE + SHADOW + LABEL + FLICKER, ALL FOUR CLOSED: the field
//            asked for square corners and the Windows default drop shadow
//            back, and reported two regressions -- the taskbar label
//            collapsed to one letter ("T") and FLICKERS of the classic
//            edges. Four roots, four fixes. (a) THE LABEL: the window
//            carried no AppUserModelID, so Win11's labeled taskbar ran the
//            generic-window path and shrank the button to a one-letter stub
//            while AUMID apps (Chrome, GitHub Desktop) kept full labels --
//            SetCurrentProcessExplicitAppUserModelID("TidyVision.TwinSpeak")
//            claims the identity before any window exists, and the window
//            title compacts to "TwinSpeak" (the bar draws its own brand
//            text; the shell's label reads this one). (b) THE FLICKER: the
//            last classic painter was DefWindowProc(WM_NCACTIVATE) itself
//            -- on the customized-visual-style machine the themed frame
//            painter runs inside it even with lParam -1, and the v7.1.22
//            heal overwrote the strike a frame later: flicker. The default
//            proc is not called at all now (return TRUE; no NC area, so no
//            painter -- themed or classic -- is ever invoked). (c) SQUARE:
//            corner preference back to DWMWCP_DONOTROUND. (d) THE SHADOW:
//            v7.1.22's DWMWA_COLOR_NONE removed the border line and took
//            the DWM drop shadow with it on the field machine -- the call
//            is retired (default border + default shadow return, the pair
//            every normal window carries) and CS_DROPSHADOW rejoins the
//            class style (dormant under DWM composition, the legacy soft
//            shadow when the composition effects are off, and with square
//            corners there is no rounded notch left for it to fill -- the
//            reason v7.1.20 retired it is gone). PLUS the close X gets a
//            PRESSED face -- vertical gradient, top brighter, bottom
//            darker -- and the close fires on RELEASE inside the slot,
//            like every caption button. DSP byte-identical to v7.1.4.
//    v7.1.22 THE LAST EDGE PAINTER: the field still saw a Windows-2000-
//            style hard ring on the window edges. With no NC area, no
//            caption and no region, one persistent painter remained: the
//            DWM's own 1px window border (DWMWA_BORDER_COLOR) -- on a
//            machine with a customized visual style it renders in the
//            theme's hard classic gray. DWMWA_COLOR_NONE retires it (the
//            shadow and the rounded shape are separate attributes and
//            survive; pre-Win11 the call fails harmlessly) and
//            DWMWA_NCRENDERING_POLICY=DWMNCRP_ENABLED pins NC rendering
//            to the DWM for good. The v7.1.18 self-heal also widens:
//            WM_NCACTIVATE/WM_NCPAINT re-blit the WHOLE buffered face
//            (then the bar), so a themed strike into any client edge is
//            overwritten before the message returns. DSP byte-identical
//            to v7.1.4.
//    v7.1.21 THE MANIFEST KILLED THE EXE: v7.1.20's manifest carried "--"
//            inside two XML comments ("comctl32 v6 -- the activation
//            context", "real pixels -- no more bitmap stretch"). "--" is
//            illegal inside XML comments, Windows' SxS loader parses the
//            embedded manifest STRICTLY, refused to build the activation
//            context, and the exe died at startup ("side-by-side
//            configuration is incorrect") before WinMain ever ran. Both
//            comments reworded; build.sh strict-parses the manifest before
//            compiling resources so this class of failure cannot ship
//            again. No code change; DSP byte-identical to v7.1.4.
//    v7.1.20 THE WINDOW ITSELF: a full pass over the top-level window
//            (the interior was already polished). ROUNDING FIXED FOR
//            REAL: CS_DROPSHADOW is retired -- the legacy shadow is drawn
//            from the SQUARE window rect along the bottom edge, and its
//            silhouette filled the DWM-rounded bottom-corner notches,
//            which is exactly why the window read as rounded only on the
//            top half; with the class style gone the DWMWCP_ROUND clip
//            shows on all four corners and DWM's own (shape-following)
//            shadow remains. MANIFEST: the exe embeds one now (RT_MANIFEST)
//            -- System-DPI awareness (the >100%-scaling blur is gone;
//            layout constants, fonts and the strip scale once in
//            guiInitDpi()), comctl32 v6 (guiDarkCtl's DarkMode_Explorer
//            finally binds; v5 classes ignored it), asInvoker,
//            longPathAware. SUBSYSTEM: GUI, not console -- no more black
//            console flash on every double-click / sign-in launch; console
//            modes re-attach to the parent console themselves and a
//            WinMain shim forwards to main(). FOCUS: the first launch
//            activates the window (SW_SHOWNA kept, SetForegroundWindow
//            added). NO FREEZE: STOP/APPLY no longer block the UI thread
//            up to 10 s -- the stop is async (WM_APP+2 reaps the thread
//            and chains the APPLY+RESTART); the blocking join exists only
//            on the shutdown path. SIZE LOCK: WM_WINDOWPOSCHANGING pins
//            the window to the designed size (Aero snap / Win+arrow can
//            no longer stretch the fixed layout) and SC_MAXIMIZE/SC_SIZE
//            are refused. TRAY: failed NIM_ADD retries on a 2 s timer,
//            no more HICON leak (LR_SHARED), the balloon says CLICK (a
//            single left-click opens -- as it always has), the tip
//            reflects the engine state, and the close explainer re-arms
//            for the first three closes per session. EXIT IS FINDABLE:
//            the system menu (Alt+Space / caption right-click) carries
//            "Exit twinspeak"; Esc hides like the X; Enter activates the
//            focused button. POSITION: the window remembers where it was
//            (gui_window_x/y in the ini, spliced by the normal save),
//            every open is clamped into the nearest monitor's work area,
//            and WM_DISPLAYCHANGE re-clamps. PLUS: TaskbarCreated and the
//            second-instance messages are opened through UIPI
//            (ChangeWindowMessageFilterEx), the small icon is a true 16px
//            (WNDCLASSEXW + hIconSm), the bar dims when the window is
//            inactive, the stale X hover is cleared on hide, the 250 ms
//            timer sleeps while hidden, WM_ENDSESSION stops the engine
//            cleanly, the version line ellipsizes long ini paths, and the
//            ITaskbarList is Released at exit. DSP byte-identical to
//            v7.1.4.
//    v7.1.19 ROUND AGAIN, ALL FOUR: the corner preference flips back from
//            DWMWCP_DONOTROUND to DWMWCP_ROUND -- the user asked for the
//            window rounded top AND bottom. With the v7.1.17/18 frame
//            architecture (no region, no WS_CAPTION, client == window) the
//            rounding is pure DWM geometry: it clips the composited alpha
//            shape on Win11 and the DWM shadow wraps the rounded outline;
//            pre-Win11 ignores the call and stays square. Nothing else
//            moves. DSP byte-identical to v7.1.4.
//    v7.1.18 THE UNFOCUS FRAME, RETIRED: field report -- losing focus still
//            grew a full Luna caption (blue gradient, icon + title, glossy
//            red X) over the bar, persistent. The themed frame painter runs
//            on deactivation even with no NC area and WM_NCACTIVATE's -1,
//            so the caption that existed to be painted is removed at the
//            source: WS_CAPTION is gone from the style (WS_SYSMENU |
//            WS_THICKFRAME now) -- no caption, nothing any theme can draw.
//            The DWM drop shadow survives on WS_THICKFRAME (the canonical
//            borderless recipe); WM_NCHITTEST answers flat HTCLIENT below
//            the bar (THICKFRAME would otherwise offer resize edges to a
//            fixed-size window); WM_NCACTIVATE re-blits the bar AFTER
//            DefWindowProc as self-heal insurance. Drag stays HTCAPTION,
//            Alt+Space and the caption right-click stay WS_SYSMENU. DSP
//            byte-identical to v7.1.4.
//    v7.1.17 THE FRAME THAT CANNOT FLASH: the XP-caption artifact is
//            structural, so the fix is structural -- WM_NCCALCSIZE now
//            returns the whole window as client (the v7.0.9 top-inset kept
//            a real NC strip, and GDI could still classic-paint it on
//            drag/activate). There is no non-client area left: no message
//            path can ever paint a caption that is not ours. The bar is
//            the client's top 31 px (every child coordinate keeps its
//            meaning -- the helpers add kCapH at creation, the frame paint
//            shifts by kCapH); drag answers HTCAPTION explicitly; the DWM
//            owns the frame again -- its own Win10 drop shadow, nothing
//            fighting it, corners pinned SQUARE (DWMWCP_DONOTROUND); the
//            v7.1.0 rounding region is gone (a region-shaped window
//            cannot carry the DWM shadow). Plus the reconstructed
//            v7.1.14-16 work: the first-second FAST TIER (warden at 10x
//            cadence against the delay model), the CENTER EQ page stack
//            (SAVE TO SLOT below the sliders + note, description never
//            cuts off), and the ON/OFF pill contrast. DSP byte-identical
//            to v7.1.4.
//    v7.1.10 ONE ACCENT, +6 px TABS: the slot selection collapses to ONE
//            variable -- v7.1.9's armed target and exact-match highlight
//            were separate and could light TWO slot faces at once; now a
//            click selects the slot (accent) and that selection doubles
//            as the SAVE TO SLOT target, surviving slider tweaks. The
//            tab faces land on the field's sweet spot: +6 px (166).
//            DSP byte-identical to v7.1.4.
//    v7.1.9  SAVE BUTTON + TAB WIDTH TRIM: the EQ slots keep left-click =
//            apply, but the save path leaves the hidden right-click -- a
//            SAVE TO SLOT button sits on the CENTER EQ page: click a slot
//            to arm it (the face stays accented while you tweak), adjust
//            the sliders, press the button and the curve + the EQ pill
//            land in the armed slot, ini spliced at once; right-click
//            still saves for the fast path. The tab faces come back to
//            +4 px (160 -> 164) -- 168 overflowed the strip's right pad.
//            DSP byte-identical to v7.1.4.
//    v7.1.8  TITLEBAR FLICKER GONE + THE X IS BACK + MORE THEMES + EQ SLOTS:
//            the bar renders into a memory buffer and lands as ONE blit --
//            no intermediate state for DWM to sample, so the title text and
//            the close X stop flickering on hover/activate/theme clicks;
//            the Marlett 'r' glyph is retired for the modern thin caption X
//            (two AA strokes, the DWM close shape); DARK RED, DARK ORANGE
//            and LIGHT RED join the theme cycler (eleven total, appended so
//            saved gui_theme indices survive); the four built-in EQ presets
//            become FIVE USER SAVE SLOTS -- left-click applies, right-click
//            saves the sliders + pill into the slot and splices the ini
//            (eq_slotN_on/freq/gain/q), slot 1 ships reserved with 387 Hz /
//            +3.5 dB / Q 0.30; the tab faces widen (160 -> 168) to fill
//            more of the strip. DSP byte-identical to v7.1.4.
//    v7.1.7  UI RESTRUCTURE, the field's wordlist: FIVE tabs (DEVICES |
//            TIMING | TRANSPORT | SETTINGS | CENTER EQ) -- OTHER merged
//            away, its startup pill and its SYNC column (drift trio) now
//            live on SETTINGS; VOLUME renamed SETTINGS; headers renamed
//            (DEVICES / GAIN / DEVICE PERIODS (ms) / TIMING); the
//            backend1/backend2 combos are GONE (both legs are wasapi
//            exclusive by default; backend1/backend2 = ks in the ini opts
//            a leg into Kernel Streaming), the transport rows lost their
//            ks_ prefix (period_frames / periods) and every mention says
//            "wasapi exclusive"; chimes moved just below chime_gain, the
//            "CENTER CUES" header is gone, "VOLUME + LEVELS" is now
//            "CHIME/KEEPALIVE"; keepalive_hz/keepalive_gain are BUILT IN
//            (1 Hz @ 0.0001, keys and rows retired, old ini values load
//            clean and are ignored); the keep-alive tone and the chime
//            are POST-MIX by construction (summed in the out2 output
//            callbacks, never in the capture stream OBS records); the
//            taskbar slot is created the instant the panel opens
//            (ITaskbarList AddTab/ActivateTab on show, DeleteTab on
//            hide). DSP byte-identical to v7.1.4.
//    v7.1.6  TRAY-FIRST START: a --tray (startup) launch builds NO control
//            window at all -- an invisible tray-owner window (same class,
//            never shown) carries the tray icon and the second-instance
//            messages; the panel is built ON DEMAND at the first icon
//            click / menu Open / second-instance ask -- a normal window
//            with a taskbar button while open, nothing while hidden. A
//            boot pop is structurally impossible -- there is no window
//            to show -- and at rest the app lives only in the tray. The
//            engine auto-start runs straight from the ini (no controls
//            exist yet); the buffered boot log flushes into the pane
//            when the panel first opens. DSP byte-identical to v7.1.4
//            (and to every 7.1.5 build).
//    v7.1.5  field fixes: THE BOOT POP (a duplicate --tray launch signaled
//            WM_APP+4 and forced the hidden startup window on screen --
//            --tray duplicates now exit silently, manual ones still come
//            up); THE START LATENCY, in two halves: (1) the Sleep(30) gap
//            piled pre-playback backlog on the prefill -- it is trimmed to
//            the anchor BEFORE the legs start; (2) the two devices begin
//            EATING their prefills a few ms apart and a start stagger
//            shifts that leg's whole stream while the ledger reads a FLAT
//            drift -- the first buffer switch of each leg is QPC-stamped
//            and the early leg is replay-padded by exactly the gap, so
//            both streams open on the same instant and the ledger starts
//            ON the calibrated baseline (no settle correction, no warden
//            wait); STATUS + LOG FLICKER (the status line paints in the
//            frame buffer, the log EDIT renders through WM_PRINTCLIENT
//            into a buffer and appends are WM_SETREDRAW-batched);
//            THE BOOT POP, round two: Windows' app-restart and Startup-
//            folder shortcuts replay the exe WITHOUT --tray -- a plain
//            boot twin either signaled "come up" or won the mutex race
//            and showed its own window. A shell-age check (the logon
//            window) now identifies boot twins: they exit silently, a
//            plain winner inside the logon window runs as the startup
//            instance, and a --tray twin yields boot ownership (WM_APP+5)
//            instead of letting the window pop; MOUSE INPUT
//            SPACING (the
//            UI thread stops queueing behind the engine's helpers at
//            HIGHEST priority, the watermark measure is cached, and the
//            status paint pauses mid-drag); CTRL+TAB / CTRL+SHIFT+TAB
//            cycle pages; the keyboard map lives tiny in the bottom-left
//            strip (+shift = backwards). DSP byte-identical to v7.1.4.
//    v7.1.4  fixes + keyboard: the GDI+ bar's gray hairline edges are gone
//            (integer fills + 1px overscan, no shape AA on the bar -- the
//            AA boundary blend against the stale pixels was the gray);
//            the title text is THEME-AWARE: plain caption color on light
//            themes, a cyan-gray vertical gradient on dark ones; keyboard
//            + Tab work (IsDialogMessage, WS_TABSTOP sliders, arrows
//            adjust the focused slider, dashed focus rings on buttons and
//            sliders); CS_DROPSHADOW on the window. DSP byte-identical
//            to v7.1.3.
//    v7.1.3  the titlebar is GDI+: ONE Gdiplus::Graphics paints the whole
//            bar -- the face is a subtle top-lit vertical gradient of the
//            theme bg, the bottom edge + close hover face + close X are
//            GDI+ fills with grayscale AA, the glyph brightens to the
//            accent on hover, and "TwinSpeak" keeps its blue->teal
//            gradient but LIFTED (the very-dark-blue top stop vanished
//            against the dark themes). DSP byte-identical to v7.1.2.
//    v7.1.2  tab labels SMOOTH: the label layer + both strip passes render
//            grayscale-antialiased (AntiAliasGridFit; the DirectWrite
//            fallback went GRAYSCALE) -- soft like the buttons, still
//            cText-bright on the dark themes. STARTUP ENGINE: the startup
//            launch (--tray) now starts the engine by itself
//            (startup_engine, default on; off = wait for START). DSP
//            byte-identical to v7.1.1.
//    v7.1.1  tab labels are the BUTTONS' pixels: GDI+ single-bit grid-fit
//            (the exact WM_DRAWITEM renderer) into a transparent ARGB layer
//            uploaded as a D2D bitmap over the GPU geometry -- DirectWrite
//            has no grid-fit aliasing and never matched. Inactive labels
//            read cText (the resting button color) -- cDim washed out on
//            the dark themes; active ramps cText -> cAccent. DSP
//            byte-identical to v7.1.0.
//    v7.1.0  window chrome polish: the XP-era caption flash on the first
//            drag is suppressed (undocumented WM_NCUAHDRAWCAPTION/FRAME),
//            the window corners are rounded (DWM round preference -- true
//            antialiased; GDI region fallback on Win10), the tab labels
//            render aliased/crisp on both the GPU and GDI+ passes, the
//            active EQ preset's 2 px accent ring draws on an inset-2 path
//            (its outer half no longer shaves on the item edge), and the
//            custom bar carries "TwinSpeak" in a dark-blue -> teal
//            vertical gradient. DSP byte-identical to v7.0.9.
//    v7.0.9  custom self-painted titlebar (DWM caption retired: theme colors
//            land at click time, no caption text), buffered single-blit frame
//            paint (watermark flicker gone), pending renders flushed before
//            the atomic page switch, strip recolors inside the theme click.
//            DSP byte-identical to v7.0.8.
//    v7.0.8  glow-fade flicker root cause: fade anchor stamped AFTER the
//            atomic repaint; now stamped before it.
//    v7.0.7  GPU strip on the BITBLT swap chain (FLIP on a child HWND fought
//            the GDI surface); cached brush/labels/status text; theme recolor
//            + strip repaint made synchronous.
//    v7.0.6  true GPU strip (D3D11 + DXGI + D2D 1.1, GDI+ fallback); atomic
//            page switch (WM_SETREDRAW freeze + one RDW_UPDATENOW).
//    v7.0.5  strip renders through Direct2D on a persistent buffer;
//            timeBeginPeriod(1) for the life of the fade.
//    v7.0.4  the strip is ONE custom control owning tabs + halo; fade
//            repaints only the strip; gui_theme persists via ini.
//    v7.0.3  rounded tab window regions; 170 ms ease-out fade-in; tab face =
//            one memory-DC blit.
//    v7.0.2  halo outward-only via the frame clip; tick button untoggles at
//            natural end; tab renamed VOLUME.
//    v7.0.1  restart re-arms the frame-interval ledger (no stale ring fill
//            in the capture-sequence math); glow fully inside the tab.
//    v7.0.0  stop gap (silence before device close on restart); keepalive
//            gain 0.001; pin_outputs integrated; ring defaults 10/10/5;
//            EIGHT live themes; the 120 BPM tick test.
//    v6.6.9  ini splice leaks plugged (empty values too); START label tells
//            the truth; silence compression in the pumps.
//    v6.6.8  ten switches integrated (always on, keys ignored); dark sliders;
//            audio-object flags.
//    v6.6.7  ghost corners round 2: buttons erase in plain GDI from the live
//            surface; owner-draw buffed.
//    v6.6.6  log pane CLIENTEDGE replaced by a WM_PAINT frame; startup pill;
//            engine-stopped status; watermark v3.
//    v6.6.5  GDI+ antialiased UI end to end; condensed 880x620 layout;
//            watermark linear gradient.
//    v6.6.4  scroll-ghost fix via WM_CTLCOLORSTATIC; close-only title bar.
//    v6.6.3  TidyVision branding; OPAQUE background mode for scrolled log
//            rows.
//    v6.6.2  layout repairs (button regPage + per-tab visibility).
//    v6.6.1  tray life (close hides, engine stays up); WS_CLIPCHILDREN
//            stale-paint fix; TaskbarCreated re-add.
//    v6.6.0  the control window (no args = GUI); engine in-process on a
//            worker thread, restart-safe.
//    v6.5.18 EQUALIZER APO crackle closed (system APO on the shared
//            endpoint); center dialogue EQ (RBJ peaking biquad on ch3).
//    v6.5.17 leg1 crackle: diagnostic-first, thread-time instrumentation.
//    v6.5.16 default-render switch doubling/deadlock fixed; session census.
//    v6.5.15 DAC yield keeps leg endpoint volumes untouched.
//    v6.5.14 DAC yields the default device when a leg IS the default.
//    v6.5.13 KS WaveRT lap-loss mode fixed (lapse guard).
//    v6.5.12 scheduled deep resync (deep_resync_min) for long watches.
//    v6.5.11 interrupt-storm buzz recovery (stall resync).
//    v6.5.10 the whole warden chain on a five-second clock.
//    v6.5.9  measured per-leg device buffering on the health line (devbuf).
//    v6.5.8  two warden gaps closed (10 ms rhythm-game skew).
//    v6.5.7  watchdog_key withdrawn; audio-thread inspection shipped.
//    v6.5.4  CPU-affinity pin proven to be the glitch source -- withdrawn.
//    v6.5.3  CPU placement experiment (last-2-core pinning).
//    v6.5.2  sleep / Modern-Standby power guard.
//    v6.5.1  "~65 ms delay" was the user's own delay1_ms -- reading, not bug.
//    v6.5    pure optimization pass: no key/log/rule/sample changes.
//    v6.4    drift warden: frame-interval ledger + corrections.
//    v6.3.1  leftover Adesso delay closed.
//    v6.3    WDM-KS backend inside twinspeak (lowest latency, 256 samples).
//    v6.2    background start, chimes, more field directives.
//    v6.1    bit-exact per-leg ring delay (delay1/2_ms). (The center gates retired v8.4.23.)
//    v6.0    no pitch shift: 8ch shared capture + two bit-exact pipelines,
//            implemented as structure, not options.
//    v5.0    the ASIO model (buffer-switch semantics) -- the real crackle fix.
//    v4.0    clock servo rewrite (no drop/dup corrections).
//    v3.9    health-line crash fix; volume autodetect; tunable keep-alive.
//    v3.8    volume follow, output pinning, out2-first, self-healing legs.
//    v3.7    banks can no longer pin (162 ms pending fix).
//    v3.6    scaled drift-guard windows (10 ms crackle + wobble fixed).
//    v3.3    routing audit, made visible -- no behavior change.
//    v3.2    ring depth decoupled from the device period.
//    v3.1    lfe_fold defaults ON; the discrete 5.1 sub is the option.
//    v3.0    native 5.1 leg1 (no fake center from upmix) + refill-to-target
//            level controller (the v2 skip/dup crackle is structurally gone).
//
//  Config (twinspeak.ini next to the exe -- or pass a path):
//      delay1_ms / delay2_ms    ; bit-exact ring delay per leg (the EARLY
//                               ; leg takes the delay; see the template)
//      lfe_fold = on            ; (retired -- the fold is built in, ignored)
//      input_device / output_device1 / output_device2
//      output_device3          ; v8.4.0 rear legs -- EMPTY = silent (v8.4.11:
//                               ; ONE device carries both rears;
//                               ; output_device4/offset4_ms retired, ignored)
//      offset3_ms              ; v8.4.0: the rear leg's delay twin
//      optional: gain_l, gain_r, gain_rl, gain_rr, gain_lfe, gain_center,
//                out2_first, volume_endpoint, chimes, chime_gain,
//                pin_outputs (retired key, ignored)
//                (v7.1.7: keepalive_hz/keepalive_gain retired -- BUILT IN,
//                1 Hz @ 0.0001; old keys load clean and are ignored)
//                (v8.2.0: out1ms/out2ms retired -- the WASAPI period is a
//                constant 128-fr engine request; buffer_size went with them)
//                (v8.3.0: volume_follow, drift_correct_ms, drift_interval_ms,
//                deep_resync_min retired -- hardcoded from the fielded ini:
//                on / 5 / 5000 / 30)
//      Integrated (always on, old keys load clean and are ignored):
//      capture_exclusive, exclusive, align_modes, clock_sync, drift_guard,
//      power_guard, yield_default, center_gate, center_upmix_guard, background.
//
//  Input channel order is the VAC 8ch standard: 1L 2R 3C 4LFE 5SL 6SR 7RL 8RR.
//  leg1 output order is Windows 5.1: FL FR FC LFE BL/SL BR/SR (6ch).
//  Fixed 48 kHz (the cable's rate). Build: bash build.sh  (zig c++, WASAPI).
// ============================================================================

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "propsys.lib")

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include <windows.h>
#include <commctrl.h>       // v6.6.0: trackbars for the GUI
#include <shellapi.h>       // v6.6.1: Shell_NotifyIcon -- the tray icon
#include <objbase.h>        // v7.1.7: CoCreateInstance -- ITaskbarList (the tab slot)
#include <gdiplus.h>        // v6.6.5: antialiased owner-drawn UI (buttons, text, watermark)
#include <d2d1_1.h>         // v7.0.6: TRUE GPU strip (D3D11 + DXGI swap chain + D2D 1.1;
                            // v7.0.7: bitblt-model presentation, no flip on child windows)
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>         // v7.0.6: GPU glyphs for the strip labels
#include <mmsystem.h>
#include <commdlg.h>         // v9.1.5: GetSaveFileNameA -- the diagnosis log's save dialog
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <atomic>
#include <algorithm>
#include <cwctype>
#include <cstdarg>
#include <objbase.h>
#include <avrt.h>

// v7.9.0: ONE version constant. The startup banner used to carry a stale
// hard-coded "v7.1.19" string no matter the real build -- every version-
// bearing string now quotes this (banner, ini template header).
#define TWS_VERSION "9.6.6"
#include <propsys.h>
#include <propidl.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>    // v6.5.16: IAudioSessionManager2/Enumerator (yield re-grab guard)
#include <endpointvolume.h>
#include <xmmintrin.h>     // v6.5: FTZ (SSE flush-to-zero)
#include <pmmintrin.h>     // v6.5: DAZ (denormals-are-zero)

// v9.0.1: the WDM-KS includes (initguid + ks.h + ksmedia.h + setupapi.h and
// the TS_ WaveRT re-definitions below them) are REMOVED with the backend --
// WASAPI exclusive is the one transport; setupapi.lib stays linked for the
// SysFx kill switch's property-store walk. The window header note below
// survives on its own.
// v7.8.0: the one-file window header is RETIRED whole -- no include, no
// external chrome API, no stub file. The window is a plain native
// WS_OVERLAPPEDWINDOW (the flat default Windows 10 frame) and the one
// piece of plumbing that survived, the DPI child ledger, lives in this
// file now (tsTrackChild / tsRelayoutChildren, with the control factories
// below).

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// ------------------------------------------------------------------ config --
static constexpr int      kInCh          = 8;      // VAC order: L R C LFE SL SR RL RR
// v8.4.23 THE SECOND MASK: every leg's device stream is STEREO L+R -- the
// mask-copy-mask fan-out ends with the output masked to channels 1 and 2,
// so no channel conversion can exist anywhere downstream (no upmix risk).
// leg1's old 6ch request (with its driven-silence FC/LFE/side slots) is
// gone with it.
static constexpr int      kOutCh1        = 2;      // leg1: stereo L+R (the second mask)
static constexpr int      kOutCh2        = 2;      // leg2: stereo L+R
static constexpr int      kRearLCh       = 6;      // 0-based: cable ch7 (RL) -- out3's LEFT source (v8.4.5: hoisted for the lane gates)
static constexpr int      kRearRCh       = 7;      // 0-based: cable ch8 (RR) -- out3's RIGHT source (v8.4.11: one device)
static constexpr int      kSideLCh       = 4;      // 0-based: cable ch5 (SL) -- out3's left side-fold source (v8.4.6)
static constexpr int      kSideRCh       = 5;      // 0-based: cable ch6 (SR) -- out3's right side-fold source (v8.4.6/8.4.11)
static constexpr int      kScratchFrames = 8192;
static constexpr unsigned kSampleRate    = 48000;

// v8.4.7 SLOW SYNC TO THE FIRST DEVICE (field-directed: "each audio
// device delays eachother over time ... all sync together to exactly that
// first audio device ... minimally ... no new ini keys nor ... the user
// interface"). Every output leg EXCEPT leg1 servos its play boundary to
// LEG1's (the first device is the master, never adjusted), with each
// leg's own delay subtracted (v8.4.15). The DAC always receives its full
// frameCount; nothing resamples, nothing bends pitch, no key, no UI row.
// v8.4.9 THE WIDE NUDGE (16 fr per 100 ms) is RETIRED (v8.4.16,
// field-directed: "I would legitimately remove the 16-sample drift
// corrector ... it's probably causing the crackling") -- CONFIRMED: the
// nudges chased the two rings' capture-burst PHASE jitter (several ms of
// zero-drift wander) past a 0.25 ms dead-band, ten skips a second.
// kSyncNudgeMs survives as the servo's LOOK window only.
// v8.4.11/8.4.16 THE WARDEN BITE, BITE-ONLY (the old version's drift
// correction, from the shipped ini: drift_correct_ms = 5,
// drift_interval_ms = 2000): past 5 ms of ACCUMULATED drift a leg takes
// a 240-frame bite (drop or held-sample pad) at most once per 2 s -- no
// nudge beneath it, so a correction is a rare 5 ms event, not ten skips
// a second; between bites the offset rides at most ~5 ms of true drift.
static constexpr unsigned kSyncNudgeMs    = 100;    // the depth guard's look window (one look per 100 ms)
static constexpr unsigned kSyncSettleMs   = 2000;   // v8.4.20: the servo's startup hush past the last (re)open
static constexpr int      kSyncRefDeadMs  = 1000;   // leg1's heartbeat must be this fresh to be the reference
static constexpr int      kDriftCorrectFr  = 240;  // 5 ms @ 48 kHz (the shipped ini's drift_correct_ms) -- the ONLY bite
static constexpr unsigned kDriftIntervalMs = 2000; // (the shipped ini's drift_interval_ms)
// v8.4.12/8.4.17/8.4.18 THE DEPTH GUARD: ring depth must have an owner. A
// shared-mode capture burst (audiodg under load: OBS, a game) permanently
// added its size to EVERY ring, ratchet by ratchet (the field's raw creep
// to 62 ms over an hour, and the jump to the ring's power-of-two cap --
// 8192 fr = 170.7 ms at delay 0 -- when OBS opens). Nothing in the
// stripped path ever drained depth back down. Each leg's real backlog is
// now PINNED to its anchor (v8.4.17: EVERY leg, against the CABLE clock;
// the master-only guard and the cross-leg servo are merged). v8.4.18: THE
// ANCHOR IS THE LEG'S REAL DEVICE BUFFER (L.anchorFrames = 2 x the
// negotiated period -- 192 fr = 4.0 ms on the field's WASAPI legs, 768 fr
// on a KS leg), not a flat 10 ms: that buffer is the SOUND CARD'S OWN
// PRE-LOAD and the floor physics allows -- a margin-0 pipeline is the DAC
// reading silence (the "crossed into stale audio" static). The 6 ms of
// former slack is erased (field-directed: "I want to erase that 10ms
// delay"): past the 5 ms bite threshold the oldest frames are dropped,
// and a ring AT the floor takes a held-sample pad, at the warden's
// pacing. Re-latches are GONE (v8.4.12): a jump is ground back like any
// other error.

// v8.4.5 THE UNIVERSAL KEEP-ALIVE tone: 20 Hz at 0.1% gain (0.001,
// ~-60 dBFS -- 14 dB under v7.1.24's 40 Hz @ 0.5%) summed onto EVERY
// output leg at the DEVICE layer -- every frame, silence or not, gated or
// not, stop gap or not, underrun or not, phase-continuous PER LEG. A
// gated block is PROGRAM silence, never device silence: the wobble is
// what keeps every amp's front end gripped across it (v8.4.4's
// kill-the-wobble walked back, field-directed). leg1 carries it on FL/FR
// only -- the 5.1 stream's FC/LFE/rear slots stay DRIVEN SILENCE (the
// upmixer-exclusion contract). Rendered from a precomputed cycle table
// (48000/20 = a 2400-sample cycle) instead of calling sin() per frame.
// v7.1.7: BUILT IN -- the ini keys and UI rows are gone. POST-MIX by
// construction: the tone is summed in the OUTPUT callbacks, after the
// mix, so it can never enter the capture stream an OBS display-capture
// records.
static constexpr double   kTwoPi             = 6.283185307179586;
static constexpr unsigned kKeepAliveTableMax = 48000;  // capacity: the 1 Hz worst case
static constexpr float    kKeepAliveHz       = 20.0f;   // v8.4.5: 20 Hz @ 0.001, every leg
static constexpr float    kKeepAliveGain     = 0.001f;  // (0.1%, ~-60 dBFS)
static float              g_kaHz   = kKeepAliveHz;
static float              g_kaGain = kKeepAliveGain;
static unsigned           g_kaLen  = 48000;   // samples per cycle: round(48000 / g_kaHz)
static float              g_kaTable[kKeepAliveTableMax];
// v8.4.5: per-leg phase -- each leg's device thread owns its own index
// into the shared read-only table (the v8.4.4 single-index rule
// generalized to four writers; no atomics needed, the cgGain pattern).
static unsigned           g_kaIdxLeg[4] = {0, 0, 0, 0};

// v8.1.0 THE STRIPPED PATH: clock discipline is OBSERVATION ONLY -- a
// shortfall plays silence and is counted, capture excess evicts oldest at
// the raw cap (ledger-true), nothing ever repeats or drops on a schedule.
static size_t             g_capPeriodFrames   = 192;    // real negotiated capture period (informational)
static size_t             g_periodFrames[4]   = {96, 96, 96, 96}; // real device period per leg (v8.4.0: four)
// v9.0.1 THE CONSTANT BUFFER SIZE AGAIN: the engine asks for FRAMES, not a
// millisecond hint -- one request on EVERY WASAPI leg (a 1 ms HINT let each
// driver round its own way (the field's Realteks negotiated 96, the S5 48
// -- two different bites on one engine); the frame request lands both legs
// on the SAME constant switch. The driver's own alignment pass
// (AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED re-init) still has the final word on
// the exact frame count; the REQUEST is constant, the anchor/ring math
// (2 x the negotiated period) follows the real number as before.
// v9.5.2 THE 12 ms BITE (field-directed: "I would do a 12ms packet mode
// instead... clearly consumer usb speakers aren't designed for 4ms
// buffers"). The v8.4.24 192-fr geometry was superseded by the 2026-11-20
// log: BOTH DACs served every switch at a fixed multiple of the period
// (leg1 a 2-period 8.15 ms stride, leg2 a 3-period 12.91 ms stride) with
// the cushion eaten -- "-0.15 ms / -4.96 ms of device-buffer margin
// left -- the DAC crossed into stale audio", 169-176k late switches since
// boot. That is the v8.0.0 PHASE LOCK at 4 ms: no priority fixes a stride,
// and consumer USB silicon does not service a 4 ms exclusive buffer on
// time. 576 fr makes the bite 12 ms: a 2-period cushion is then 24 ms, so
// even the observed 3-period stride (12.9 ms) lands with +11 ms of margin
// and the lock has nothing to bite. The engine's alignment, anchor, ring
// floor and servo all key off the NEGOTIATED period -- nothing else moves.
// v9.5.3 THE 16 ms BITE (field-directed: "There are less late switches
// than before now. But not all of it. So I would do a 16ms packet
// mode"). The 12 ms bite cut the counter hard but not to zero -- the
// center DAC's stride still lapped the 24 ms cushion's edge. 768 fr
// makes the bite 16 ms: a 2-period cushion is then 32 ms, and 16 ms
// sits where consumer USB silicon lives natively (16 whole 1-ms USB
// frames, past the 10 ms shared-mode default). The EMA alpha scales
// with it; the anchor/health/servo key off the negotiated period.
static constexpr unsigned kOutPeriodFrames   = 384;  // v9.6.1: 384x2 -- the same 16 ms of exclusive buffer the
                                                     // field proved at 768x1, now with a period boundary every
                                                     // 8 ms (half the wait before any correction is visible)
static constexpr unsigned kOutPeriods        = 2;    // v9.6.1: 384 fr x2 periods = 768 fr total, 16.0 ms
// ---- v9.5.0 PACKET MODE constants (per-leg trim servo + async sampler) ----
// Pure-P, zero-centered: trim = clamp(kPktPpmPerFrame * err, +-kPktMaxPpm).
// 50 ppm/frame: a 1 ms (48 fr) depth error bends the rate 0.24%; the cap
// (4000 ppm = 0.4%) drains a 4096-fr cable burst in ~21 s with NO click
// (a rate bend has no discontinuity; the warden's 240-fr skip clicked).
static constexpr long kPktPpmPerFrame = 50;
static constexpr long kPktFloorFr    = 96;   // v9.6.6: 2.0 ms -- the LOOKAHEAD only: the engaged span
                                              // reads want+3 knots past its outputs and the burst-trough
                                              // margin the v9.5.6 sim proved spare stays above it. The
                                              // old 384 (8 ms, "one VAC burst minus the margin") was a
                                              // BURST BRIDGE -- that job moved INTO the anchor (now the
                                              // latency_ms knob), so the target is no longer bridge +
                                              // bridge (the field's 24 ms no-delay ring vs the ~10.5 ms
                                              // quanta it bridges). v9.5.1 lineage: the servo target
                                              // rides delay+anchor+this, never below (v9.5.0c's 8 fr left
                                              // the 4-knot window stranded on
                                              // every burst arrival gap)
static constexpr long kPktMaxPpm      = 4000;
// v9.5.1 SERVO v2: steer the AVERAGED depth, engage with hysteresis.
// v9.6.0: the alpha CONSTANTS are retired -- the per-leg period differs
// (the align_modes shared fallback, a driver clamp), so the time constants
// are computed per leg from THIS leg's real period (L.pktEmaAlpha /
// L.pktEmaSlowAlpha, set at every (re)open by legUpdateServoTuning): a
// 1 s / 8 s tau of REAL TIME on every device, not just on a 768-fr one.
static constexpr double kPktEmaTauFast = 1.0;    // ~1 s of REAL time (was 768/48000)
static constexpr double kPktEmaTauSlow = 8.0;    // tau ~8 s: load waves cannot move it (was 96/48000)
static constexpr long    kPktEngageFr = 8;    // |EMA err| above this: bend the rate
static constexpr long    kPktRelaxFr  = 2;    // |EMA err| below this AND |bias| < 1 ppm: back to bit-exact
static constexpr double  kPktBiasKI   = 0.05; // v9.5.4 servo v3: ppm of bias learned per packet per frame of
                                                 // EMA error, ONLY while the error is outside the dead-band (the
                                                 // sustained-offset signature; a real crystal offset loads the
                                                 // bias in ~15 s and holds the trim constant -- no pitch wobble)
static constexpr double  kPktBiasLeak = 0.05; // v9.5.4d: ppm of bias HEALED per packet while the error is inside
                                                 // the RELAX band (the deep-heal -- 0.2 fought the equilibrium: a
                                                 // 60 ppm offset needs the bias to HOLD, and a coarse leak made
                                                 // the latch cycle 139x; 0.05 heals a transient in seconds yet
                                                 // never outpaces the 0.2 ppm/packet equilibrium learn rate)
// v9.5.5 SERVO v5 HOLD-AND-SMOOTH (the loop-model-proven form; every
// gated heuristic tried first -- hold-and-step, freeze bands, integral
// clamps -- either wobbled under load or limit-cycled: hunt_jitter.py)
// (v9.6.0: the slow-alpha constant is retired with the fast one above)
static constexpr double  kPktPiKp  = 2.0;    // P on the slow EMA (stability)
static constexpr double  kPktPiKi  = 5e-4;   // I on the slow EMA (exact convergence)
static constexpr double  kPktAwKb  = 0.1;    // back-calculation anti-windup
static constexpr double  kPktSlewSlow = 0.2; // ppm/period steady-state (0.0036 cents/s -- inaudible motion)
static constexpr double  kPktSlewFast = 5.0; // ppm/period while |tgt-appl| > 150 ppm (a brief glide)
static constexpr double  kPktSlewThr  = 150.0; // ppm: the fast/slow slew threshold
// ---- v9.6.0 THE CROSS-LEG STEER (packet mode's missing sync half) ----
// A slave leg's servo target rides leg1's boundary (the delay-neutral
// metric, syncToFirst's own arithmetic). The steer is a DEPTH OFFSET on
// the PI's setpoint, clamped to +-kSteerMaxFr: a leg that is LATE vs
// leg1 sees its target lowered (the PI drains the excess through the
// same slew-limited rate bend -- no skip, no click), an EARLY leg sees
// it raised (the PI refills). The clamp bounds the interplay with the
// anti-starvation floor: the steer can never push a target below the
// leg's own delay + lookahead.
static constexpr long    kSteerMaxFr   = 240; // +-5 ms of setpoint travel, the warden bite's own size
static constexpr long    kSteerDeadFr  = 16;  // inside 1/3 ms: hold (crystal-level -- do not chase)
static constexpr unsigned kSteerSettleMs = 2000; // the steer's startup hush, kSyncSettleMs's discipline
// ---- v9.6.0 THE SOFT KNEE (the hard-clamp crackle fix) ----
// Leg1's mix sums up to six terms per output slot; hot content crosses
// full scale routinely and the old hard +-1.0 clamp flat-topped every
// peak (crackle no servo could fix). The knee is C1-continuous at the
// entry (slope exactly 1.0, like a true soft limiter's) and approaches
// 1.0 asymptotically: a 6 dB-over sine maps to ~0.997, a 20 dB-over
// square's 2.0-sum maps to ~0.928 -- audibly a gentle loudness
// compression on the peaks instead of a shaved square wave.
static constexpr double kKneeThresh   = 0.95;
// (v9.6.0b: kKneeK is retired -- the knee is the scaled tangent
// y = th + (1-th)*tanh(over/(1-th)); its slope at the seam is exactly 1.0
// and its asymptote is exactly 1.0 with no hardness knob and no guard)
// ---- v9.6.0 THE RT LOG (the device-thread tlog fix) ----
// The late-switch warning and the guard lines logged from the callback
// through the locked logger -- a CS + vfprintf + fflush exactly when the
// thread was already late. rtlog() is a single-producer lock-free line
// ring; the health thread drains it once a second.
static constexpr int kRtLogLines = 32;        // slots (audio threads emit rate-limited, never bursty)
static constexpr int kRtLogLen   = 200;       // bytes per line (the ASCII engine lines fit)
// ---- v9.6.0 THE PARK/UNPARK + REOPEN FADES ----
// The soft park's program fade-out and the unpark/reopen fade-in. 5 ms
// each: long enough that the ramp itself is inaudible, short enough to
// stay inside one 16 ms period at the engine's bite.
static constexpr unsigned kParkFadeFr   = (unsigned)kSampleRate / 200;   // 5 ms out
static constexpr unsigned kReopenFadeFr = (unsigned)kSampleRate / 200;   // 5 ms in
// (v9.0.1: kReplayMaxPeriods retired -- lastBlock's only consumer was the
// KS lapse guard's re-prime, gone with the backend.)

// v6.4 drift warden pacing: the observe log never fires more than once per
// drift_interval_ms (v6.5.8; was the hardcoded 30 s), only after the drift
// error held for 3 consecutive health windows.
static constexpr unsigned kWardenStreakNeeded  = 3;

struct Config {
    // v8.2.0: out1Ms/out2Ms are RETIRED, with the legacy buffer_size alias
    // and its haveOut fallback -- the WASAPI device period is an engine
    // constant now (v9.0.1: kOutPeriodFrames 128 x kOutPeriods 3, the
    // constant frame request). The keys are read-and-ignored in loadIni,
    // like cap_ms before them.
    bool        captureExclusive = true;  // v6.6.8: INTEGRATED -- always on
    bool        exclusive      = true;    // v6.6.8: INTEGRATED -- always on (v3 default was off)
    bool        alignModes     = true;    // v6.6.8: INTEGRATED -- always on
    bool        lfeFold        = true;    // v3.1 routing; v8.4.0: INTEGRATED -- always on
    std::string inputDevice;
    std::string outputDevice1;
    std::string outputDevice2;
    // v8.4.0 THE REAR LEGS; v8.4.11 THE ONE REAR LEG: output_device3 opens
    // ONE stereo device carrying BOTH rears (out L = ch7+ch5, out R =
    // ch8+ch6). output_device4 is RETIRED -- read-and-ignored (stale ini
    // lines load clean). An EMPTY output_device3 keeps the rears SILENT --
    // no device is opened, no ring is built, the needle never matches:
    // empty in = empty out, the truth.
    std::string outputDevice3;
    std::string outputDevice4;   // v9.1.4: leg4 -- the LFE fold to an EXISTING leg's device (never opens its own)
    // v9.5.1: volumeEndpoint is RETIRED -- the volume endpoint IS the
    // input_device's own render endpoint (the cable input), resolved by
    // the two-needle cascade at start; no key, no GUI row, no storage.
                                     //       (volume follow); empty = use input_device
    float       gainL          = 1.0f;
    float       gainR          = 1.0f;
    float       gainLfe        = 0.4f;
    float       gainCenter     = 1.0f;
    // v8.4.0: the rear gains; v8.4.11: leg3's ONE stereo device --
    // out L = gain_rl * (ch7 + ch5), out R = gain_rr * (ch8 + ch6).
    // v8.5.0: the surround gains -- gain_sl/gain_sr scale SL (ch5) / SR
    // (ch6) wherever they play (leg3's own mix AND the mains fold).
    float       gainRl         = 1.0f;
    float       gainRr         = 1.0f;
    float       gainSl         = 1.0f;
    float       gainSr         = 1.0f;
    // v6.5.18 CENTER DIALOGUE EQ: RBJ peaking biquad on ch3, out2 mix only,
    // default OFF (off = bit-exact single multiply). The exclusive path
    // bypasses the shared-mode APO chain, so the dialogue boost must live
    // in the engine.
    bool        centerEq       = false;
    float       centerEqFreq   = 287.0f;  // peak frequency (Hz, clamped 20..20000; v8.4.27: the field's pick)
    float       centerEqGain   = 4.0f;    // peak gain (dB, clamped +-12)
    float       centerEqQ      = 0.8f;    // peak Q (clamped 0.1..10)
    // v8.5.1 SURROUND BASS RESTORE: RBJ peaking biquad on ch5/ch6 (SL/SR),
    // the leg1 wide fold ONLY -- taken from the ORIGINAL pre-trick samples
    // so the matrix-encoding phase trick's inverted half-gain cross stops
    // hollowing the surround's bass (a ~6 dB dip at the seat; +2 dB hands
    // 2 of those back). Default ON: the fold is built in and ships hollow;
    // off = the bit-exact fold.
    bool        surroundBass     = true;
    float       surroundBassFreq = 200.0f;  // peak center (Hz, clamped 20..20000; the field's pick)
    float       surroundBassGain = 2.0f;    // peak gain (dB, clamped +-12)
    float       surroundBassQ    = 0.8f;    // peak Q (clamped 0.1..10)
    // v9.3.0 PARALLEL MIX: the leg1 mix's FILTER LANES run on the mix crew
    // (the persistent pool from v9.2.0's topology work -- one worker per
    // logical processor, already running). on = the crew carries the
    // biquad lanes (ch5/ch6 bass, ch7/ch8 comb) and the center's virtual
    // chain, one worker per lane, the mix thread merges; off = the inline
    // loops, byte-identical output (proven by harness). Default ON per the
    // field's ask ("having the audio flow run on all threads"); the engine
    // self-completes any lane a stalled worker misses, so the worst case
    // degrades to the serial path with one extra scan.
    bool        parallelMix     = true;
    // v7.1.8 CENTER EQ SAVE SLOTS: the four built-in presets are retired --
    // five user slots persist in the ini (eq_slotN_on/freq/gain/q). Slot 1
    // ships reserved with the field's dialogue curve; freq <= 0 = empty slot.
    bool        eqSlotOn[5]    = { true, false, false, false, false };
    float       eqSlotF[5]     = { 387.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float       eqSlotG[5]     = { 3.5f,   0.0f, 0.0f, 0.0f, 0.0f };
    float       eqSlotQ[5]     = { 0.30f,  0.0f, 0.0f, 0.0f, 0.0f };
    bool        clockSync      = true;    // v6.0 device-master replay/drop discipline
                                          // (replaces v5.0's auto_resync / resampler)
                                          // v6.6.8: INTEGRATED -- always on
    float       delay1Ms       = 0.0f;    // v6.1: bit-exact ring delay per leg
    float       delay2Ms       = 0.0f;    //       (the EARLY leg takes the delay)
    // v8.4.0: delay1/2's exact twin for the rear leg -- a whole-ms silence
    // prefill on leg3's raw ring (the user's naming: offset3_ms;
    // offset4_ms retired with the one-rear-leg merge, read-and-ignored).
    float       offset3Ms      = 0.0f;
    bool        centerGate     = true;    // v6.1: ch3 digital-zero -> the out2 mix mutes (v8.4.5: the universal wobble rides on)
                                          //       v6.6.8: INTEGRATED -- always on
    bool        centerUpmixGuard = true;  // v6.1: ch3 == a*ch1+b*ch2 (Windows fills FC
                                          //       for stereo sources) -> block muted
                                          // v6.6.8: INTEGRATED -- always on
    bool        volumeFollow   = true;   // v3.8: Line 1 endpoint volume drives both legs
                                          // v8.3.0: HARDCODED (was volume_follow) -- born
                                          // on, no key, no pill; nothing can flip it
    bool        pinOutputs     = true;   // v3.8: out1/out2 endpoints pinned 100%/unmuted.
                                          // v7.0.0: INTEGRATED -- always on, no key, no pill
    // v9.5.1: out2First RETIRED (field-directed: "remove the out2_first\n    // key from both ini and gui, as I don't need that anymore") -- the\n    // open/start order is INTEGRATED: center leg first, then the mains,\n    // then the rears. The only order the field ever ran.
    bool        out2First      = true;
    // v9.4.0 OUTPUT-AS-SOURCE: input_is_output = on means input_device
    // names a RENDER endpoint (e.g. VB VAC's "CABLE Input") -- it becomes
    // the source, opened as a loopback read of that one endpoint (the only
    // door Windows gives a reader for an explicit output's data). off keeps
    // v9.3.2 behavior: capture endpoints only (a hand-typed capture name
    // still resolves; the picker simply does not offer them).
    // v9.5.1d: defaults ON -- the outputs-only picker IS the output-as-
    // source workflow; the key still loads, so old inis run either way.
    bool        inputIsOutput   = true;
    // v9.5.0 PACKET MODE: every leg trims its playout ratio each packet to
    // hold the ring at delay + anchor (continuous, inaudible, self-nulling
    // to the bit-exact path), and a non-48k device gets an ENGINE-side
    // 48k->deviceRate Hermite resampler. off = the v9.4.0 discipline exact.
    bool        packetMode      = true;
    // v9.6.6 THE LATENCY KNOB: the ring depth (in ms, ABOVE the delay
    // prefill) the packet servo holds. The old anchor was "2 x the
    // negotiated period" (the device buffer, 16 ms) + an 8 ms burst floor =
    // a 24 ms no-delay ring -- the field's ask: "reduce the latency to
    // 10ms max". The sim table (scripts/sim_target.cpp, ~10.5 ms VAC
    // quanta): 16 ms = zero held frames, 14 = ~19 fr/s, 12 = ~23,
    // 10 = ~50 (a 1-3 frame held tail at callback edges, ~1 ms of repeated
    // audio per second -- inaudible class); with the v9.6.6 partial pop
    // the tails halve. Default 10 (the field's ask); 14-16 is the
    // artifact-free zone; below ~10 the real lever is the SOURCE's own
    // quantum (the VAC's period -- the ring must bridge whatever the
    // source delivers). Clamped >= one negotiated period + the floor (the
    // engaged span must fit) -- the servo target can never starve the
    // span regardless of the knob.
    float       latencyMs       = 14.0f;
    // v9.6.1 THE AUDIO CLOCK: which leg every OTHER leg syncs its play
    // boundary to (the cross-leg reference). "leg1" (default -- the
    // Realtek, the field's proven master), "leg2", "leg3", or "off" (no
    // cross-leg sync: every leg holds its own depth independently, the
    // v9.4.0 behavior). The sync is delay-ms compensated inside the
    // metric (each leg's boundary is shifted by its own delay prefill,
    // so the user's alignment offsets are part of the truth, never
    // ground away) and works in BOTH packet mode (the steer) and warden
    // mode (syncToFirst).
    int         audioClock      = 0;    // 0=leg1, 1=leg2, 2=leg3, -1=off
    // v7.1.7: keepalive_hz / keepalive_gain are BUILT IN (kKeepAliveHz /
    // kKeepAliveGain; v7.1.24: 40 Hz @ 0.005; v8.4.5: 20 Hz @ 0.001, every
    // leg, through the gates) -- no struct fields, no ini
    // key, no UI.
    bool        background     = true;   // v6.2: detach the console after a
                                          //       successful start; log to file
                                          // v6.6.8: INTEGRATED -- always on
    bool        chimes         = true;   // v6.2: CenterFold signature, modernized
    float       chimeGain      = 0.4f;   // v6.2: chime blip peak (0..1)
    // v7.1.2 STARTUP ENGINE: a startup launch (--tray, the sign-in path) is
    // the boot path -- the user signs in and the splitter must simply be
    // running. Default ON: the engine starts by itself, exactly as if START
    // was pressed. off = the old behavior (START is yours to press).
    bool        startupEngine  = true;
    // v9.0.1: backend1/backend2 are REMOVED with WDM-KS whole -- WASAPI
    // exclusive (miniaudio event mode, "Pro Audio") is the ONE transport.
    // Stale backendN lines in an old ini are read-and-ignored in loadIni,
    // like every other retired key before them.
    // v6.4 drift warden: the frame-interval ledger is ALWAYS on (it only
    // observes); drift_guard switches the automatic re-pin on top of it.
    bool        driftGuard     = true;   // auto re-pin at >= drift_correct_ms
                                          // v6.6.8: INTEGRATED -- always on
    float       driftCorrectMs = 5.0f;   // v7.0.0: default 5 ms (was 10) -- trigger distance
                                          // v8.3.0: HARDCODED (was drift_correct_ms) --
                                          // 5 ms, the fielded ini's value; no key, no row
    // v6.5.8: minimum spacing between warden corrections -- was the hardcoded
    // kWardenMinIntervalMs = 30000. v8.3.0: HARDCODED (was drift_interval_ms)
    // -- 5000 ms, the fielded ini's value; no key, no row.
    unsigned    driftIntervalMs = 5000;
    // v6.5.12: scheduled fresh reopen of the CENTER leg (minutes; 0 = off).
    // The S5's below-packetizer FIFO can deepen silently over hours -- no
    // host meter sees that layer; a scheduled reopen is the one reset that
    // re-primes it (brief gap, warden re-arms ~9 s). v8.3.0: HARDCODED (was
    // deep_resync_min) -- 30 min, the field's long-movie setting.
    unsigned    deepResyncMin   = 30;
    // v6.5.14 DAC YIELD: if the Windows default render endpoint IS a leg
    // device, that leg's DAC is released so the default-playing app owns the
    // hardware; the leg reopens via the watchdog when the default moves.
    // v6.6.8: INTEGRATED -- always on.
    bool        yieldDefault    = true;   // v6.6.8: INTEGRATED -- always on (v6.5.17 default was off)
    // v6.5.2 power guard: suspend parks the pumps, resume rebuilds capture
    // + legs; a sentinel reopens any leg consuming beyond +-10% for 2 s (a
    // half-alive post-sleep stream ticks at a bogus rate with a FRESH
    // heartbeat the silence watchdog cannot see). v6.6.8: INTEGRATED.
    bool        powerGuard     = true;
    // v7.8.3 DROP CORRECTION: a buffer switch the out ring cannot fill used
    // to tile-replay the last played buffer (the ASIO convention) -- under
    // CPU pressure that repeats every switch and reads as crackle. With
    // drop_correct the shortfall is silence-filled instead and the ring
    // RESTARTS: the leg holds off on silence until the ring rebuilds to its
    // target anchor, then skips the silent gap oldest-first and resumes at
    // the freshest capture with the original latency. Default ON; off = the
    // legacy replay path, bit-for-bit.
    // v7.8.4: INTEGRATED -- always on. No ini key (a stray drop_correct
    // line in an old ini is read and ignored), no GUI pill, no writer
    // anywhere: the field is born true and nothing can flip it.
    bool        dropCorrect    = true;
};
static Config g_cfg;

// --------------------------------------------------- v6.2 chimes -----------
// The CenterFold signature, modernized: a rising fifth as two short triangle
// blips with fast decay (C7 42 ms -> G7 72 ms, 20 ms gap) instead of square
// horns. Rendered ONCE at startup. v9.1.7: the MAINS' device thread sums it
// onto leg1's L+R at the DEVICE layer (not volume-followed: a UI cue, not
// program audio) -- independent of the center routing, so it sounds with
// leg2 set OR empty. Re-armed on watchdog reopen (3 s).
static std::vector<float> g_chimeBuf;                 // rendered once, read-only after
static std::atomic<int>      g_chimeSel{-1};          // -1 idle, 0 = playing
static std::atomic<unsigned> g_chimeIdx{0};           // leg1's device thread owns it (v9.1.7)
// v9.1.8: THE BOOT CHIME WAITS FOR A WORKING DEVICE -- the boot arm fires
// from leg1's own thread after kChimeBootFr of SERVED callbacks (400 ms:
// the device open, the DAC clocked, the amp fed), never into the open
// black hole of the first callbacks. g_chimeBootServed is leg1-thread-only.
static constexpr unsigned kChimeBootFr = (unsigned)kSampleRate * 400u / 1000u;   // 19200 fr = 400 ms
static std::atomic<bool>  g_chimeBootWait{false};     // boot chime pending (set at engine start)
static unsigned           g_chimeBootServed = 0;      // frames leg1 has served since boot (leg1's thread)
static unsigned long long    g_chimeLastArmMs = 0;    // reopen cooldown (main thread)

static std::vector<float> renderChime(double f1, double ms1, double f2, double ms2,
                                      double gapMs, float amp) {
    std::vector<float> v;
    v.reserve(8192);
    auto blip = [&](double f, double ms) {
        const size_t len  = (size_t)((double)kSampleRate * ms / 1000.0);
        const size_t atk  = (size_t)((double)kSampleRate * 0.0015);   // 1.5 ms attack
        const size_t tail = (size_t)((double)kSampleRate * 0.002);    // 2 ms fade-out
        const double dph  = kTwoPi * f / (double)kSampleRate;
        double ph = 0.0;
        for (size_t i = 0; i < len; ++i) {
            ph += dph;
            const double t = (double)i / (double)len;
            double g = pow(10.0, -2.2 * t);                    // ~-44 dB at note end
            if (i < atk)        g *= (double)i / (double)atk;
            if (i + tail > len) g *= (double)(len - i) / (double)tail;
            // triangle = arcsin(sin(x)) scaled: phase-continuous, starts at 0
            const double tri = (2.0 / 3.14159265358979) * asin(sin(ph));
            v.push_back((float)(amp * g * tri));
        }
    };
    blip(f1, ms1);
    for (size_t i = 0, n = (size_t)((double)kSampleRate * gapMs / 1000.0); i < n; ++i)
        v.push_back(0.0f);
    blip(f2, ms2);
    // normalize so the blip peak is EXACTLY `amp` (the decay curve pulls the
    // raw peak ~1 dB under it; chime_gain is documented as the true peak)
    float peak = 0.0f;
    for (const float s : v) { const float a = s < 0.0f ? -s : s; if (a > peak) peak = a; }
    if (peak > 0.0f && (peak < amp * 0.999f || peak > amp * 1.001f)) {
        const float k = amp / peak;
        for (float& s : v) s *= k;
    }
    return v;
}

static void armChime(bool force) {
    if (!g_cfg.chimes || g_chimeBuf.empty()) return;
    const unsigned long long now = GetTickCount64();
    if (!force && now - g_chimeLastArmMs < 3000) return;   // flapping-device guard
    g_chimeLastArmMs = now;
    g_chimeIdx.store(0, std::memory_order_relaxed);
    g_chimeSel.store(0, std::memory_order_release);
}

// ------------------------------------------------------------- SPSC ring ----
struct Ring {
    std::vector<float>     buf;
    size_t                 cap = 0, mask = 0, stride = 0;
    std::atomic<unsigned long long> head{0}, tail{0};
    // v6.4 frame-interval ledger: seqTail is this ring's stream position in
    // CAPTURE-sequence space (which capture frame the boundary sits at).
    // Advanced by every consumer of real frames (pops, drops, skips) with
    // the same monotonic CAS discipline as tail; NEVER by replays or pads.
    std::atomic<unsigned long long> seqTail{0};

    void init(size_t frames, size_t channels) {
        stride = channels;
        size_t c = 256; while (c < frames) c <<= 1;
        buf.assign(c * stride, 0.0f);
        cap = c; mask = c - 1;
        head.store(0); tail.store(0);
        // v7.0.1: the ledger re-arms with the ring on EVERY engine start -- a
        // stale seqTail carried the previous run's leftover and moved the 120
        // bpm tick's flam differently on every APPLY + RESTART.
        seqTail.store(0, std::memory_order_release);
    }
    size_t count() const {
        return (size_t)(head.load(std::memory_order_acquire) - tail.load(std::memory_order_acquire));
    }
    // producer: append n frames; if full, drop the oldest (amount returned).
    // v6.5: ONE wrap-aware bulk memcpy (two at the seam) instead of per-frame
    // copies -- same bytes, same head/tail evolution (harness-proven).
    size_t pushOverwrite(const float* src, size_t n) {
        const unsigned long long h = head.load(std::memory_order_relaxed);
        const unsigned long long t = tail.load(std::memory_order_acquire);
        const size_t used = (size_t)(h - t);
        if (n > cap) { src += (n - cap) * stride; n = cap; }
        if (used + n > cap) tailAdvance(h + n - cap);
        const size_t off = ((size_t)h & mask) * stride;
        const size_t cnt = n * stride;
        if (off + cnt <= cap * stride) {
            memcpy(&buf[off], src, cnt * sizeof(float));
        } else {
            const size_t a = cap * stride - off;
            memcpy(&buf[off], src, a * sizeof(float));
            memcpy(&buf[0], src + a, (cnt - a) * sizeof(float));
        }
        head.store(h + n, std::memory_order_release);
        return (used + n > cap) ? (used + n - cap) : 0;
    }
    // v6.0: forward-only tail advance. The consumer (pop/discardOldest) and
    // the producer's overwrite path BOTH advance tail; a plain store can
    // regress it when the two race (a regressed tail = phantom frames =
    // garbage audio). The CAS loop makes every advance strictly monotonic.
    void tailAdvance(unsigned long long want) {
        unsigned long long cur = tail.load(std::memory_order_relaxed);
        while (cur < want) {
            if (tail.compare_exchange_weak(cur, want, std::memory_order_release,
                                           std::memory_order_relaxed)) break;
        }
    }
    // v6.4: same monotonic discipline for the stream-position counter -- the
    // pump's pops and producer-side overwrites can race on it exactly like
    // on tail.
    void seqTailAdvance(unsigned long long want) {
        unsigned long long cur = seqTail.load(std::memory_order_relaxed);
        while (cur < want) {
            if (seqTail.compare_exchange_weak(cur, want, std::memory_order_release,
                                              std::memory_order_relaxed)) break;
        }
    }
    // consumer: pop up to n frames, returns how many. v6.5: bulk copy,
    // two memcpys at the wrap seam (see pushOverwrite).
    size_t pop(float* dst, size_t n) {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        if (n) {
            const size_t off = ((size_t)t & mask) * stride;
            const size_t cnt = n * stride;
            if (off + cnt <= cap * stride) {
                memcpy(dst, &buf[off], cnt * sizeof(float));
            } else {
                const size_t a = cap * stride - off;
                memcpy(dst, &buf[off], a * sizeof(float));
                memcpy(dst + a, &buf[0], (cnt - a) * sizeof(float));
            }
            tailAdvance(t + n);
        }
        return n;
    }
    // v6.0 consumer-side discard of the OLDEST n frames (gated excess drop).
    // Same thread discipline as pop() -- call from the playback callback only.
    size_t discardOldest(size_t n) {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        const size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        if (n) {
            tailAdvance(t + n);
            seqTailAdvance(seqTail.load(std::memory_order_relaxed) + n);   // v6.4
        }
        return n;
    }
    // v9.6.0: are the next n frames (the OLDEST, exactly what a
    // discardOldest(n) would consume) bit-zero? The quiet-window bite's
    // VERDICT must test the frames being DROPPED, not the chunk that just
    // played -- a burst starting right after a silent chunk must not be
    // skipped. Wrap-aware, two scans at the seam, word-wise like bitZero8.
    bool peekZero(size_t n) const {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        size_t off = ((size_t)t & mask) * stride;
        while (n) {
            size_t frames = cap - (size_t)t % cap;   // to the seam
            if (frames > n) frames = n;
            // whole frames, whole 8-byte words (stride 8 = 8 floats = 4 words)
            const size_t words = frames * (stride / 2);
            const unsigned long long* w = (const unsigned long long*)&buf[off];
            for (size_t i = 0; i < words; ++i)
                if (w[i]) return false;
            off = 0;
            n -= frames;
        }
        return true;
    }
    // v9.6.4: how many of the OLDEST n frames are bit-zero -- the
    // START ALIGN's head bound (see there). Wrap-aware, word-wise like
    // peekZero; stops at the first non-zero frame. Read-only.
    size_t quietHead(size_t n) const {
        const unsigned long long t = tail.load(std::memory_order_relaxed);
        const unsigned long long h = head.load(std::memory_order_acquire);
        size_t avail = (size_t)(h - t);
        if (n > avail) n = avail;
        size_t done = 0;
        size_t off  = ((size_t)t & mask) * stride;
        while (n) {
            size_t frames = cap - (size_t)t % cap;   // to the seam
            if (frames > n) frames = n;
            const size_t words = frames * (stride / 2);
            const unsigned long long* w = (const unsigned long long*)&buf[off];
            size_t i = 0;
            for (; i < words; ++i)
                if (w[i]) break;
            done += i / (stride / 2);   // whole words; stride 8 = 4 words exact
            if (i < words) break;
            off = 0;
            n -= frames;
        }
        return done;
    }
    // v6.5: bulk prefill in chunks -- a chunk must NEVER exceed cap:
    // pushOverwrite clamps n > cap by dropping from src, which would
    // silently lose the overshoot (the harness caught exactly that).
    void pushSilence(size_t n) {
        static const float z[kInCh * 512] = { 0 };
        const size_t chunkMax = cap < 512 ? cap : 512;
        while (n) {
            const size_t chunk = n < chunkMax ? n : chunkMax;
            pushOverwrite(z, chunk);
            n -= chunk;
        }
    }
};

// ------------------------------------------------------------------ legs ----
struct Leg {
    int                 index = 0;               // 0-based; printed as +1
    int                 outCh = kOutCh1;         // 6 for mains, 2 for center/rears
    // v8.4.0: an OPTIONAL leg (rear, output_device3/4 empty) -- set once on
    // the main thread at boot BEFORE any device thread exists; every loop
    // that walks the legs skips a disabled one (no ring, no device, no
    // watchdog, no yield -- nothing to do).
    bool                disabled = false;
    bool                zeroFast = false;        // v6.6.9: bit-zero blocks skip the mix (start-frozen gate)
    Ring                raw;                     // 8ch: capture cb -> the buffer switch (v8.1.0)
    std::vector<float>  scratch;                 // switch-private 8ch work buffer (v8.1.0)
    // v6.0 replay state -- v8.1.0: the replay itself is GONE; v9.0.1: the
    // lastBlock copy is retired too (its only consumer was the KS lapse
    // guard's re-prime, gone with the backend). The fields stay inert --
    // lastCap keeps the ring-init sizing call honest, lastN/haveLast stay
    // false/0 forever.
    std::vector<float>  lastBlock;               // (inert, v9.0.1)
    size_t              lastCap = 0;             // (inert, v9.0.1)
    size_t              lastN = 0;               // (inert, v9.0.1)
    bool                haveLast = false;        // (inert, v9.0.1)
    ma_device           dev = {};
    ma_device_id        id = {};                 // WASAPI endpoint id (volume pin)
    bool                isExclusive = false;
    std::string         name;

    std::atomic<unsigned long long> rawDrop{0}, und{0};   // v8.1.0: passive evictions / short switches
    // v6.0 clock telemetry: captured = frames the cable delivered (cable
    // clock); popped = frames the playback callback consumed (device clock).
    // The 1 s health loop turns the pair into the measured offset ("off").
    std::atomic<unsigned long long> captured{0}, popped{0};
    // v6.1 alignment delay (a silence PREFILL on the raw ring, v8.1.0 -- kept
    // separately for the banner) and center-presence gate state (leg2's
    // device thread owns the guard state):
    size_t              delayFrames = 0;         // extra ring depth = delay_ms * 48
    float               delayMs     = 0.0f;      // as configured (banner)
    // v8.4.18 THE PER-LEG ANCHOR: this leg's REAL device buffer (2 x the
    // negotiated period -- 192 fr = 4.0 ms on the field's WASAPI legs, 768
    // fr on a KS leg) -- the sound card's own pre-load and the floor the
    // pipeline physically allows. Set once at ring init, on the main
    // thread, before any device thread exists. The guard holds the ring at
    // delayFrames + anchorFrames; margin 0 is the DAC reading silence.
    size_t              anchorFrames = 0;
    // ---- v9.5.0 PACKET MODE state (this leg's device thread only) ----
    unsigned            pktRate     = 48000;  // negotiated device rate (nominal ratio base)
    long                pktTrimPpm  = 0;      // live servo trim (the sustained-trim one-shot line)
    unsigned long long  pktEngaged  = 0;      // packets that took the resample path
    unsigned long long  pktBypass   = 0;      // packets that took the bit-exact bypass
    float               pktHist[4][8];        // 4 Hermite look-back knots (kInCh = 8; v9.5.0b: the
                                                // output-limited carry lands in (-3,-2], so the window
                                                // floor is -3 and the history must reach n-4)
    bool                pktHaveHist = false;
    double              pktPhase    = 0.0;    // fractional playout position, chunk-local
    double              pktRatio    = 1.0;    // SOURCE frames per DEVICE frame (48000/rate x trim)
    std::vector<float>  pktRs;                 // engaged path's 8ch resample buffer (kInCh x kScratchFrames)
    unsigned long long  pktLastTrimLogMs = 0;  // v9.5.0b: the sustained-trim one-shot's 1-min gate
    double              pktDepthEma  = -1.0;  // v9.5.1: EMA of ring depth (~1 s); -1 = not yet seeded
    double              pktBiasPpm   = 0.0;   // v9.5.4 servo v3: the PI integrator's learned trim (ppm)
    double              pktDepthEma2 = -1.0;  // v9.5.5 servo v5: slow EMA of depth (tau ~8 s, once per period)
    double              pktPiI       = 0.0;   // v9.5.5 servo v5: the PI integrator (on the slow EMA)
    double              pktAppliedPpm = 0.0;  // v9.5.5 servo v5: the SLEW-LIMITED applied trim (the pitch)
    bool                pktEngagedOn = false; // v9.5.1: the servo's hysteresis latch
    // v9.6.0 PERIOD-NORMALIZED EMAs: the alphas are computed from THIS
    // leg's real negotiated period (legUpdateServoTuning, at every
    // (re)open) -- tau is 1 s / 8 s of REAL TIME on every device. The
    // old constants assumed 768 fr; a leg on 96 fr ran the "8 s" slow
    // EMA at 1 s (the load-wave wobble v9.5.5 was built to kill).
    double              pktEmaAlpha     = 768.0 / 48000.0;
    double              pktEmaSlowAlpha = 96.0  / 48000.0;
    // v9.6.0 THE CROSS-LEG STEER (packet mode's missing sync half): this
    // leg's servo target tracks leg1's boundary (delay-neutral metric),
    // computed on the device thread, spent as a depth offset on the PI's
    // setpoint. lastSteerMs rate-limits the look (its own token -- the
    // v9.5.9 bug was one token shared with the depth guard).
    long                pktSteerFr   = 0;      // the live steer offset (target = delay+anchor+floor+steer)
    unsigned long long  lastSteerMs  = 0;      // the steer's look token
    // v9.6.2 THE PLAY-POSITION ESTIMATOR: the cross-leg metric's truth.
    // seqTail alone advances in DEVICE-TICK STAIRCASES (a bite every
    // period), so a difference of two legs' raw seqTails is a lattice of
    // +-period frames (at 384x2: 0/+-384 fr = 0/+-8 ms) whose sign is the
    // devices' arbitrary phase offset -- the v9.6.1 steer read that
    // lattice, railed its travel in ~3 s and parked the slave's servo
    // ~10000 ppm off (an ~18-cent pitch bend on the center: the field's
    // "sounds pitched up"). The estimator carries the staircase out of
    // the metric: after every switch the device thread publishes
    //   seq = the ring's seqTail just after this switch (program frames
    //         taken, staircase and all)
    //   inv = the device frames handed to the DAC but NOT yet consumed by
    //         the device's own ticks, expressed in SOURCE frames
    //   us  = the QPC timestamp of the publish
    // and the reader computes the DAC's content position NOW as
    //   pos = seq - inv + (now - us) * rate * ratio      [source frames]
    // elapsed time drains the queue at exactly the rate the device plays,
    // so pos(t) is a straight line between staircases: the metric
    //   err = pos_ref - pos_L
    // is the TRUE inter-leg content offset at the ears, staircase-free.
    // 64-bit seqlock: the writer is this leg's own device thread, readers
    // are the other legs' device threads (the steer/sync looks).
    // the play-position estimator (v9.6.2): the seqlock + its payload.
    // Single writer per leg (its own device thread); readers are the
    // other legs' steer/sync looks. See legBoundaryNow for the derivation.
    std::atomic<unsigned long long> ppSeqLockA{0};
    std::atomic<unsigned long long> ppSeqA{0};      // seqTail + delayFrames at publish
    std::atomic<unsigned long long> ppUsA{0};       // QPC microseconds at publish
    // v9.6.2: the slow EMA of the lattice-corrected cross-leg error (the
    // steer's smoothing; tau ~ 2 s of looks). Reset on reopen.
    double              steerErrEma = 0.0;
    // v9.6.2: the servo's LAST perr (the steer's settle gate reads it --
    // the outer loop steps only when the inner loop is quiet) and the
    // PI-reset flag (a steer step moved the target: the integrator starts
    // a fresh settle so the walk cannot wind it).
    long long           pktLastPerr = 0;
    bool                pktSteerReset = false;
    // v9.6.0 THE REOPEN FADE-IN: a reopen landing starts at level 0 and
    // ramps in over kReopenFadeFr frames -- the hard cut at the gap (DAC
    // wake, landing discard) never steps. Set by the landing, consumed by
    // the switch.
    size_t              reopenFadeFr = 0;
    // v9.6.0 THE PARK FADES + THE HOLD FILL: the soft park's fade-out
    // counter and its edge detector, and the whole-period hold's saved
    // tail. All device-thread only.
    size_t              parkFadeOut   = 0;
    bool                wasYieldedFade = false;
    unsigned long long  holdFills     = 0;
    bool                holdValid     = false;
    float               lastOut[kOutCh1] = { 0.0f, 0.0f };
    // ---- v8.4.7 -> v8.4.20 THE SYNC STATE (per leg, no key, no UI).
    // v8.4.20: the reference is LEG1 again (a real hardware crystal -- the
    // mains are the anchor the ears calibrate against). Leg1's own ring
    // depth is owned by masterDepthGuard; each slave's boundary is synced
    // to leg1's by syncToFirst (the delay-neutral metric: every leg
    // subtracts its own delay). No baseline exists (v8.4.13: the settled
    // latch was an acceptance path), no re-latch (v8.4.12), bite-only
    // (v8.4.16). Written by this leg's device thread ONLY (the
    // masterDepthGuard / syncToFirst call inside its buffer switch);
    // lastSyncMs rate-limits the look; syncDrops/syncPads and depthDrops
    // count the bites (logged rate-limited, per-run like the ledger
    // clocks).
    unsigned long long     lastSyncMs    = 0;
    unsigned long long     syncDrops     = 0;
    unsigned long long     syncPads      = 0;
    unsigned long long     lastSyncLogMs = 0;
    // v9.6.0 THE SYNC TOKEN SPLIT: this is SYNCTOFIRST'S OWN TOKEN. The
    // old code shared lastSyncMs with masterDepthGuard -- and the master
    // guard ran FIRST in every switch (and stamps the field), so
    // syncToFirst's rate-limit check always saw a fresh stamp and its
    // body NEVER ran: the only cross-leg correction in packet_mode = off
    // was unreachable dead code. Two functions, two tokens, both live.
    unsigned long long     lastXSyncMs   = 0;
    // v8.4.11/8.4.16/8.4.17: the warden bite state (this leg's device
    // thread only, the same single-writer discipline). lastBiteMs
    // rate-limits the 240-frame bite to one per 2 s (LATE drop and EARLY
    // pad share it -- a leg never takes both in one window);
    // wardenDrops/wardenPads count the bites, depthDrops counts the
    // dropped frames.
    unsigned long long     lastBiteMs    = 0;
    unsigned long long     wardenDrops   = 0;
    unsigned long long     wardenPads    = 0;
    unsigned long long     depthDrops    = 0;
    // v8.4.21 QUIET-WINDOW DRIFT CORRECTION: the LATE bite is ARMED here
    // (biteDue = the frames to drop, by the guard or the servo) and
    // EXECUTED by the switch loop inside a digital-silence window -- a
    // skip inside silence is bit-silent and cannot click. biteForced is
    // the valve: past 10 ms of accumulated drift the drop executes
    // regardless (10 ms of desync is worse than one gentle skip per
    // hours). Consumed + cleared by the switch loop.
    size_t                 biteDue       = 0;
    bool                   biteForced    = false;
    // v8.4.19 THE PAD BUDGET: one EARLY bite = 240 frames of boundary stall,
    // delivered across consecutive switches (each capped at frameCount-1 by
    // the hold-region clamp). Set by the guard once per 2 s; consumed by
    // bufferSwitchFill as each pad lands. At the field's 48-frame WASAPI
    // callbacks a single-pad bite refilled only ~47 frames -- the
    // Realtek-vs-cable sink cancelled it exactly and the ring sank under
    // its own prefill (the field's "reading 60 ms as the baseline" + the
    // crackle). 240 fr per 2 s = 5 ms/s of refill, five times the sink.
    size_t                 padBudget     = 0;
    // v8.4.14 THE DEFERRED REOPEN LANDING: set by tryRestartLeg (the health
    // thread, BEFORE the new device thread exists -- the write happens-
    // before the thread creation, and the old thread is already joined);
    // consumed and cleared by that new device thread at its FIRST buffer
    // switch, where landReopenedRing discards the refill-bloated backlog
    // with the first pop one instant away. Plain bool: one writer before
    // the thread, one reader after.
    bool                   relandPending = false;
    // ---- v7.9.0 SPIN PACER telemetry (device-thread owned) -----------------
    // The playback callback IS the deadline: the exclusive buffer holds two
    // periods and the event fires with one period left to play, so a switch
    // interval beyond period + 1 ms means the thread was served late and the
    // DAC is eating into its last buffer margin -- the device-side static no
    // ring logic can ever see. Metered, logged, and counted.
    LARGE_INTEGER       lastSwQpc = {};          // previous switch stamp (QPC)
    bool                haveSwQpc = false;       // armed after switch #2
    unsigned long long  lastLateLogMs = 0;       // rate limit: one line / 10 s / leg
    std::atomic<unsigned long long> lateSwitches{0}; // late device switches since boot
    // v9.0.1: the backend field + the KsOut member are REMOVED with WDM-KS --
    // every leg runs WASAPI (miniaudio event mode). The ini's backendN keys
    // are retired; nothing branches on a transport any more.
    // v6.5.14: this leg's DAC is released to the Windows default render
    // device (yield_default): device closed, pump parked; the watchdog,
    // collapse sentinel, stall resync, deep resync and warden all skip it.
    // Cleared + reopened through the watchdog path when the default moves.
    std::atomic<bool>   yielded{false};
    // ---- v6.4 DRIFT WARDEN: frame-interval ledger (v8.1.0: MEASUREMENT ONLY) --
    // The RAW ring's seqTail IS this leg's stream position (the capture
    // sequence of its play boundary). Pops and passive evictions advance it;
    // silence prefills do not. The two legs' difference = the measured
    // inter-speaker offset. The buffer switch owns the boundary, the health
    // loop owns the baseline -- corrections are GONE (v8.1.0). v8.4.7: the
    // INTER-LEG sync returns as a slow servo on this same boundary (see
    // syncToFirst -- out2/3/4 hold their settled offset to leg1, 16 frames
    // at a time (v8.4.9), no key, no UI); the cable clock itself stays
    // measure-only.
    size_t              prefillRemaining = 0;        // delay prefill: carries no sequence
    std::atomic<double> lagMs{0.0};                  // age of the newest played frame (ms)
    // v7.1.5 START ALIGN: the QPC microsecond stamp of this leg's FIRST buffer
    // switch of the run -- the moment THIS device began eating its ring. The
    // two legs' difference is the real start stagger; the start sequence pads
    // the early leg by exactly that gap so both streams open together.
    std::atomic<unsigned long long> firstSwitchUs{0};
    unsigned long long  lastReopenMs = 0;            // warden pauses 10 s after a reopen
    // ---- v7.8.3/v7.8.4 DROP CORRECTION + SHALLOW ESCALATION: REMOVED in
    // v8.1.0 (the whole ring-depth machinery went with them). A short switch
    // plays silence and counts into 'und' -- nothing escalates, nothing
    // restarts, nothing repeats a frame.
};
// v8.4.0: FOUR slots -- 0 = mains (5.1), 1 = center, 2 = the rears (ONE
// stereo device, v8.4.11), 3 = RETIRED (force-disabled; the old leg4's
// slot). The rear leg is OPTIONAL: an empty output_device3 marks it
// disabled.
// v8.4.1: leg1 (center) is optional TOO -- an empty output_device2 marks it
// disabled and turns on THE CENTER FOLD below.
static Leg g_leg[4];

// v8.4.1 THE CENTER FOLD: an EMPTY output_device2 (no center device) means
// leg2 never opens AND ch3 (center) folds onto leg1's FL/FR at gain_center
// -- the LFE fold's pattern: FL = gain_l*L + gain_lfe*LFE + gain_center*C,
// FR the mirror. (The center gates retired v8.4.23 -- the mask isolates
// a stereo source's phantom FC out of the fronts; genuine 5.1 center always
// plays). Plain bool on the g_leg[].disabled discipline: written once per
// engine start on the main thread before any device thread exists. With
// output_device2 set, leg2 plays ch3 on its own device exactly as before
// and the fold stays off.
static bool g_centerFold = false;
// v8.4.26 THE REAR FOLD: leg3 (output_device3) EMPTY -> the surround
// channels fold onto the mains (SL onto L, SR onto R at gain_rl/gain_rr --
// the LFE fold's pattern), so the surround content still plays when no
// rear device is configured. Written once per engine start on the main
// thread, before any device thread exists.
static bool g_rearFold = false;
static int  g_lfeFoldLeg = -1;   // v9.1.4: leg4's LFE fold target (-1 = idle; 1 = leg2, 2 = leg3)

// v8.4.0: one place answers "which ini needle opens leg i" -- every open /
// reopen / yield path asks here, so a rear leg can never fall back to a
// wrong device's needle.
static const char* legNeedle(int i) {
    switch (i) {
        case 0:  return g_cfg.outputDevice1.c_str();
        case 1:  return g_cfg.outputDevice2.c_str();
        case 2:  return g_cfg.outputDevice3.c_str();
        default: return "";            // v8.4.11: leg4 is retired -- never opens, never yields
    }
}

// --------------------------- v9.6.1 THE AUDIO CLOCK -------------------------
// The cross-leg reference resolver: which leg every OTHER leg syncs to.
// The configured value (audio_clock = leg1/leg2/leg3/off) is validated
// against the actual boot state: a disabled or never-opened reference is
// NOT a clock to follow, and the resolver falls back to leg1 (the
// field's proven master, the Realtek) with a boot-time note. Read-only
// after boot (the engine resolves it once; an APPLY + RESTART re-reads
// it with the new ini).
static int audioClockRef()
{
    // off: no cross-leg sync anywhere (the guards and the steer read
    // this once and stand down -- every leg independent, v9.4.0)
    if (g_cfg.audioClock < 0) return -1;
    int r = g_cfg.audioClock;
    if (r < 0 || r > 2) r = 0;                 // a bogus value: leg1, the default
    if (g_leg[r].disabled || g_leg[r].name.empty()) {
        // the configured reference does not exist at boot -- leg1 takes
        // the duty (the field's proven master), unless leg1 itself is
        // gone too (then truly nothing to follow: off)
        if (!g_leg[0].disabled && !g_leg[0].name.empty()) return 0;
        return -1;
    }
    return r;
}

static std::atomic<bool> g_run{true};
static std::atomic<bool> g_stopSilence{false};  // v7.0.0: the stop gap emits silence

// ------------------------------------------------------------ v3.8 volume --
// VOLUME FOLLOW: the Line 1 playback endpoint's Windows volume is the single
// master knob. A 25 ms watcher polls it; the pumps scale every captured
// frame before mixing, so both legs track identically and the out1/out2
// sliders stay pinned at 100%. The universal keep-alive (v8.4.5, every
// leg) is summed at the device layer and is deliberately NOT scaled.
// GUIDs spelled out: zig c++ (GNU mode) has no reliable __uuidof.
static const CLSID kCLSID_MMDeviceEnumerator =
    { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const IID kIID_IMMDeviceEnumerator =
    { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const IID kIID_IAudioEndpointVolume =
    { 0x5CDF2C82, 0x841E, 0x4546, { 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A } };
static const PROPERTYKEY kPKEY_Device_FriendlyName =
    { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };
// v6.5.16: yield re-grab guard -- active-session probe on a leg endpoint.
// (Only IAudioSessionManager2's IID is needed: dev->Activate() takes an IID;
// the enumerator/control objects come back from plain method calls.)
static const IID kIID_IAudioSessionManager2 =
    { 0x77AA99A0, 0x1BD6, 0x484F, { 0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F } };
// v8.4.24 THE STREAM WINDOW: IAudioSessionControl2 (pid per session) --
// the app-level visibility the phantom hunt needed: the sessions audiodg
// is mixing into the cable are listed on the health tick, so an L+R mono
// ghost in ch3 can be traced to the exact streams that produced it.
static const IID kIID_IAudioSessionControl2 =
    { 0x26E49CDA, 0x24B9, 0x4B03, { 0x8F, 0x60, 0x6C, 0x10, 0xA8, 0x18, 0xED, 0xA9 } };

static std::atomic<float>    g_vol{1.0f};             // Line 1 endpoint scalar (0..1)
static std::atomic<bool>     g_volMuted{false};
static std::atomic<bool>     g_volFollowLive{false};  // source endpoint resolved + reading
static IAudioEndpointVolume* g_srcVol = nullptr;      // Line 1 playback side
static std::wstring          g_srcVolName;            // for the banner

struct OutPin {
    std::wstring          id;                       // endpoint id the pin came from
    IAudioEndpointVolume* vol = nullptr;
};
static OutPin g_pin[4];                               // v8.4.0: per-leg endpoint pins (watcher-owned)

// v3.8 watchdog heartbeats: each device callback refreshes its timestamp;
// the health loop reopens any thread that goes silent >5 s.
static std::atomic<unsigned long long> g_hbCap{0};
// v8.4.25 THE PROOF METER: the peak |ch3| level of the CAPTURED data,
// measured pre-volume pre-mask on leg1's popped chunks and read+reset by
// the 10 s health tick. This splits the center-leak question into two
// provable states: 0.0 = the cable's ch3 is genuinely silent (any L+R
// mono mix heard on the center is NOT in twinspeak's data path), nonzero
// with a stereo-only stream list = audiodg's channel-matrix phantom,
// named by the streams window.
static std::atomic<float> g_ch3InPeak{0.0f};
// v8.4.0: one heartbeat slot per leg (was the two scalars g_hbOut0/g_hbOut1).
static std::atomic<unsigned long long> g_hbOutTab[4];
// v6.5.8: set by every successful device reopen -- the health loop invalidates
// and re-arms the warden's baseline, because a reopen can legitimately change
// host-side latency and a boot-time baseline would then "correct" toward a
// number that no longer describes the path.
static std::atomic<bool> g_driftRecalReq{false};
static unsigned long long g_bootMs = 0;
// v6.4: QPC anchors the lag display (age of the newest played frame in
// cable time, ms). The drift metric itself needs no clock at all: it is
// the difference of the two legs' stream positions, pure frame counts.
static LARGE_INTEGER g_qpcBoot = {};
static double        g_qpf     = 0.0;

// ---------------- v9.6.2 THE CROSS-LEG BOUNDARY READER -----------------------
// The pop boundary: seqTail + the leg's delay prefill (the v8.4.15
// delay-neutral metric's own quantity, read snapshot-consistent under the
// leg's seqlock). seqTail advances in DEVICE-TICK STAIRCASES (one bite per
// period), so the RAW difference of two legs' boundaries is a lattice of
// 0/+-period frames -- the v9.6.1 bug read that lattice at free-running
// 100 ms instants: a quantization error with a CONSTANT sign (the devices'
// phase offset), which railed the steer and pitched the center. The reader
// hands back the boundary AND the bite quantization (how far into its own
// current bite the leg's cursor is, in source frames), so the caller can
// sample phase-locked and subtract the lattice (steerLook below).
static bool legBoundaryNow(int idx, long long* bndOut, long long* biteOut)
{
    Leg& L = g_leg[idx];
    for (int spin = 0; spin < 4; ++spin) {
        const unsigned long long s0 = L.ppSeqLockA.load(std::memory_order_acquire);
        if (s0 & 1ull) { continue; }
        const unsigned long long seq = L.ppSeqA.load(std::memory_order_relaxed);
        const unsigned long long us  = L.ppUsA.load(std::memory_order_relaxed);
        if (L.ppSeqLockA.load(std::memory_order_acquire) != s0) continue;
        if (!seq && !us) return false;                  // never published
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        const unsigned long long nowUs =
            (unsigned long long)((double)c.QuadPart * 1e6 / g_qpf);
        unsigned long long el = (nowUs > us) ? (nowUs - us) : 0;
        const unsigned long long maxEl =
            (2ull * (unsigned long long)kOutPeriodFrames * 1000000ull)
            / (unsigned long long)kSampleRate + 20000ull;
        if (el > maxEl) el = maxEl;
        if (bndOut) *bndOut = (long long)seq;
        // the bite quantization: how much of the current bite's content
        // the DAC has already played, in source frames (0 .. ~period)
        if (biteOut) *biteOut = (long long)((double)el * 1e-6
                                          * (double)L.pktRate * L.pktRatio);
        return true;
    }
    return false;
}

static inline void hbOut(int i) {
    g_hbOutTab[i].store(GetTickCount64(), std::memory_order_relaxed);
}
static inline unsigned long long hbOutGet(int i) {
    return g_hbOutTab[i].load(std::memory_order_relaxed);
}

// capture-side restart state (filled by main before start; used by watchdog)
static ma_device g_capDev = {};
static std::string g_capNeedle;
static bool    g_capWantExcl = false;
static bool    g_capIsExcl   = false;
static bool    g_capLoopback = false;   // v9.4.0: the source is a render endpoint (output-as-source)
static float   g_capPeriodMsF = 5.0f;

// -------------------------------------------------- v9.2.0: the CPU map ----
// THE FIELD'S ASK: "the audio flow run on all threads". Two halves: the
// pool must reach every logical processor on the machine (not just group
// 0 -- see centerVirtualInit), and the five device threads must not share
// cores with each other. This block builds the map both use.
//
// THE TOPOLOGY PROBE. GetNativeSystemInfo().dwNumberOfProcessors predates
// processor groups: above 64 logical processors it reports only the
// PRIMARY group's count, and on Windows 10 a plain CreateProcess is born
// inside that single group -- every CreateThread lands there too. The
// Win7 group APIs are the group-aware truth: GetActiveProcessorGroupCount,
// then GetActiveProcessorCount per group (kernel32, called directly like
// every other kernel32 API in this file -- the engine's floor is Win7,
// the D3D11/DWrite imports see to that, and both APIs shipped with it);
// GetNativeSystemInfo stays the answer when the sum is degenerate.
struct CpuTopo {
    int groups = 1;                 // active processor groups
    int lpTotal = 1;                // logical processors across ALL groups
    int lpPinnable = 1;             // LPs with a table entry (lpTotal capped at 512)
    int lpByGroup[64] = { 1 };      // per-group active LP count (groups max 64 by contract)
    bool viaGroups = false;         // true = the group APIs answered
    // LP index -> (group, mask) for the FIRST lpPinnable indices, in group
    // order: LP 0..n0-1 live in group 0, LP n0..n0+n1-1 in group 1, ...
    // (built by probe; a group count of 0 (hot-add hole) is skipped)
    WORD       grp[512] = {};
    DWORD_PTR  mask[512] = {};      // DWORD_PTR: a group holds up to 64 LPs -- the mask is wider than 32 bits
    bool       ok[512]  = {};       // an entry is pinnable
};
static CpuTopo g_cpu;
static void cpuTopoProbe()
{
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    int total = (int)si.dwNumberOfProcessors;
    if (total < 1) total = 1;
    g_cpu.groups = 1;
    g_cpu.viaGroups = false;
    g_cpu.lpByGroup[0] = total;
    {
        int g = (int)GetActiveProcessorGroupCount();
        if (g < 1) g = 1;
        if (g > 64) g = 64;         // MAXIMUM_GROUPS: the table's width, the OS's own ceiling
        int sum = 0;
        for (int i = 0; i < g; ++i) {
            const int c = (int)GetActiveProcessorCount((WORD)i);
            g_cpu.lpByGroup[i] = c;
            sum += c;
        }
        if (sum >= 1) { g_cpu.groups = g; g_cpu.lpTotal = sum; g_cpu.viaGroups = true; }
    }
    // the fallback must UN-WRITE the group loop's zeros: lpByGroup[0] was
    // overwritten with the failed group API's answer (0), and the table
    // builder below reads that array -- without this restore it would find
    // no LPs at all and go degenerate, clobbering the honest GNSI count
    if (!g_cpu.viaGroups) { g_cpu.lpTotal = total; g_cpu.lpByGroup[0] = total; }
    // the LP table: group order, one mask bit per LP within the group
    int lp = 0;
    for (int gi = 0; gi < g_cpu.groups && lp < 512; ++gi) {
        const int n = g_cpu.lpByGroup[gi];
        if (n < 1) continue;        // a group with no active LPs is skipped
        for (int li = 0; li < n && lp < 512; ++li) {
            g_cpu.grp[lp]  = (WORD)gi;
            g_cpu.mask[lp] = ((DWORD_PTR)1) << li;
            g_cpu.ok[lp]   = true;
            ++lp;
        }
    }
    if (lp < 1) {                   // degenerate fallback: one entry, unpinned
        g_cpu.ok[0] = false;
        g_cpu.lpTotal = 1;
        lp = 1;
    }
    g_cpu.lpPinnable = lp;          // the table's true width (lpTotal may exceed it)
}

// v9.2.0: pin the CALLING thread to LP slot slotIdx of the machine (a
// CpuTopo index, group order). Called once per thread, after its MMCSS
// registration (the explicit affinity is final, the task's own mask
// follows). A failed pin leaves the thread floating -- audio is never
// held hostage by topology.
static void cpuPinThreadToLp(const int slotIdx)
{
    if (slotIdx < 0 || slotIdx >= 512 || !g_cpu.ok[slotIdx]) return;
    GROUP_AFFINITY ga;
    ga.Group = g_cpu.grp[slotIdx];
    ga.Mask  = g_cpu.mask[slotIdx];
    ga.Reserved[0] = ga.Reserved[1] = ga.Reserved[2] = 0;
    if (!SetThreadGroupAffinity(GetCurrentThread(), &ga, nullptr))
        g_cpu.ok[slotIdx] = false;  // never try this slot again this run
}

// v9.2.0: THE AUDIO CORE MAP. v9.6.0 THE SMALL-BOX MAP. Five realtime
// threads, and the old ticket was (1 + coreIdx) % lpPinnable: on a
// 4-core box leg3's wrap landed on LP 0 -- the core deliberately left
// to the system (DPCs and ISRs bias low) -- and on a 2-core box
// capture and leg2 stacked one LP under two TIME_CRITICAL threads.
// The new map keeps every rule that matters:
//   - LP 0 is NEVER an audio core (the system's own).
//   - capture -> LP 1 (unchanged, coreIdx 0).
//   - leg1 (the MAINS) -> LP 2 (coreIdx 1) and NEVER wraps: the mains
//     are the sync reference and the heaviest mix -- on any box with
//     >= 2 pinnable LPs they own their core outright.
//   - leg2 (center) -> LP 3, leg3 (rears) -> LP 4 when they exist.
//   - the WRAP (a small box) folds the extra legs onto the CAPTURE's
//     LP 1 first (its callback is a dumb fan-out memcpy, ~1% load,
//     the cheapest neighbor by far) before ever stacking leg1.
// The ticket is STABLE across watchdog reopens: a replacement thread
// lands on the SAME core its dead one had. (tickets: capture + the
// four legs = 5)
static int audioCoreTicket(const int coreIdx)
{
    if (g_cpu.lpPinnable < 2) return -1;   // one LP: everything floats (the system owns it)
    const int n = g_cpu.lpPinnable;        // pinnable LPs (index 0..n-1; slot 0 = the system's LP)
    // v9.6.0: the linear map -- capture=1, leg1=2, leg2=3, leg3=4,
    // leg4=5; LP 0 is never issued.
    int slot = 1 + coreIdx;
    if (slot >= n) {
        // the wrap: the extra legs share the CAPTURE's LP (the cheap
        // fan-out) rather than the mains' or LP 0. (slot-n+1) keeps the
        // mapping stable per coreIdx and lands in 1..n-1.
        slot = 1 + ((slot - n) % (n - 1));
    }
    if (slot <= 0 || slot >= n) return -1;  // cannot happen; the belt
    return slot;
}
// v9.2.0: the pin happens INSIDE the thread, at its first callback, so the
// reopen path (a new thread) re-pins identically -- same ticket, same core.
static void cpuPinAudioThread(const int coreIdx)
{
    const int slot = audioCoreTicket(coreIdx);
    cpuPinThreadToLp(slot);
}

// MMCSS boost for the pump threads (v3.8): at 10 ms targets a normal-
// priority thread that loses one scheduling quantum can miss a refill
// window. "Pro Audio" role + time-critical priority keeps the pumps ahead.
// avrt.dll is loaded dynamically -- no new import-lib dependency.
static void boostAudioThreadEx(int mmcssSubPrio) {
    // v6.5: FTZ/DAZ on every realtime thread -- the standard RT denormal
    // guard. Only touches f32 values below ~-370 dBFS; what it buys is that
    // a 100+ cycle denormal microcode assist can never stall the path when
    // volume_follow multiplies quiet content into the denormal range.
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    static HMODULE av = LoadLibraryW(L"avrt.dll");
    if (av) {
        typedef HANDLE (WINAPI *AvSetMmFn)(LPCWSTR, LPDWORD);
        AvSetMmFn set = (AvSetMmFn)GetProcAddress(av, "AvSetMmThreadCharacteristicsW");
        if (set) {
            DWORD idx = 0;
            HANDLE h = set(L"Pro Audio", &idx);
            // v7.9.0: sub-priority INSIDE the "Pro Audio" task. Within one
            // task every registered thread shares the same base priority and
            // MMCSS round-robins them -- twinspeak's center pump and, say,
            // Chrome's own Pro Audio threads were equals at 100% CPU.
            // AvSetMmThreadPriority raises a thread above its task mates:
            // the center pump takes CRITICAL, the mains pump NORMAL. Values
            // are the AVRT_PRIORITY enum (NORMAL = 0, CRITICAL = 2).
            if (h && mmcssSubPrio >= 0) {
                typedef HRESULT (WINAPI *AvPrioFn)(HANDLE, int);
                AvPrioFn prio = (AvPrioFn)GetProcAddress(av, "AvSetMmThreadPriority");
                if (prio) prio(h, mmcssSubPrio);
            }
        }
    }
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
}
static void boostAudioThread() { boostAudioThreadEx(-1); }   // no sub-priority hint

// v4.0/v9.2.0: miniaudio's own device threads (capture + the playback
// callbacks) only get THREAD_PRIORITY from miniaudio -- no MMCSS
// registration, no placement. Register "Pro Audio" on each device thread
// once, then pin it to its own LP slot (the audio core map above): the
// capture thread calls with coreIdx 0 (LP 1), leg1..4 with 1..4 (LP 2..5).
// The thread_local guard makes it once-per-thread -- a watchdog reopen
// thread re-pins to the SAME slot its dead one had.
static void boostDeviceThreadCore(const int coreIdx) {
    thread_local bool done = false;
    if (done) return;
    done = true;
    boostAudioThread();
    cpuPinAudioThread(coreIdx);   // v9.2.0: one core per realtime thread
}

// v5.0: ONE locked logger. v4.0 printed servo/recovery lines to stderr and
// the health line to stdout from six threads; the two streams interleaved
// mid-line in the console (the garbled paste). Everything funnels through
// here now: one critical section, one stream, ASCII only.
static CRITICAL_SECTION g_logCS;
static bool g_logToFile = false;   // v6.2: stdout is twinspeak.log (background = on)
// v9.0.1: bumped by EVERY tlog print, under the same lock. The three-line
// console status compares its draw-time snapshot against this to know whether
// any event line landed since the last block -- if one did, the next block
// re-anchors on the fresh line below it instead of overwriting the event
// (the freeze-then-scroll idiom the single \r line always had).
static unsigned g_logGen = 0;

// v6.6.0: GUI log tap. When the control window owns the process, every tlog
// line is handed to this sink INSTEAD of stdout (the console is detached and
// the pane is the log). Set once by guiMain before anything else logs.
static void (*g_logSink)(const char* line) = nullptr;

static void tlog(const char* fmt, ...) {
    va_list ap;
    EnterCriticalSection(&g_logCS);
    ++g_logGen;   // v9.0.1: one per print -- the console status reads it above
    if (g_logSink) {
        char buf[8192];
        va_start(ap, fmt);
        const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        if (n >= 0 && n < (int)sizeof(buf)) {
            g_logSink(buf);
        } else {
            // one very long line (the banner essays can exceed 8 KB)
            std::string big((size_t)(n > 0 ? n : 8191) + 1, '\0');
            va_start(ap, fmt);
            vsnprintf(&big[0], big.size(), fmt, ap);
            va_end(ap);
            g_logSink(big.c_str());
        }
    } else {
        va_start(ap, fmt);
        vfprintf(stdout, fmt, ap);
        va_end(ap);
        fflush(stdout);
    }
    LeaveCriticalSection(&g_logCS);
}

// --------------------------------------- v9.6.0 THE RT LOG (SPSC lines) ----
// The late-switch warning and the depth/sync guard lines used to call
// tlog straight from the device callback -- EnterCriticalSection +
// vfprintf + fflush taken with five other threads as writers, exactly
// when the thread was already late: a small glitch stretched into a
// long one. rtlog() is the RT-safe replacement for AUDIO-THREAD lines:
// one vsnprintf into a private stack buffer (no locks, no allocation,
// bounded work), one CAS to claim a slot, one release store of the
// head. The health thread drains the ring once a second (rtLogDrain ->
// tlog, the locked logger, on ITS OWN schedule). A full ring drops the
// line with a count (audio threads emit rate-limited; a drop is the
// right failure, never a block).
struct RtLogLine { char s[kRtLogLen]; };
static RtLogLine         g_rtLog[kRtLogLines];
static std::atomic<int>  g_rtLogHead{0};      // total lines ever published (monotonic)
static std::atomic<int>  g_rtLogNext{0};      // the writers' slot claim (CAS by the producers)
static void rtlog(const char* fmt, ...) {
    char buf[kRtLogLen];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;                        // nothing formatted: drop
    // claim the next slot: five legs share this ring, so the claim is a
    // CAS on the shared cursor; bounded retries, then drop (never block)
    int cl = g_rtLogNext.load(std::memory_order_relaxed);
    bool claimed = false;
    for (int t = 0; t < 4 && !claimed; ++t) {
        const int nx = cl + 1;
        if (g_rtLogNext.compare_exchange_weak(cl, nx,
                std::memory_order_relaxed, std::memory_order_relaxed)) claimed = true;
    }
    if (!claimed) return;                      // contended: drop (rate-limited emitters, a rarity)
    const int slot = cl & (kRtLogLines - 1);
    buf[sizeof(buf) - 1] = '\0';
    memcpy(g_rtLog[slot].s, buf, sizeof(g_rtLog[slot].s));   // copy whole: the head store gates the read
    g_rtLogHead.store(cl + 1, std::memory_order_release);
}
static void rtLogDrain() {
    const int h = g_rtLogHead.load(std::memory_order_acquire);
    static int g_rtLogRead = 0;                // the reader's own cursor (health thread only)
    const int maxRead = g_rtLogRead + kRtLogLines;   // a legging reader never spews a whole wrapped ring
    while (g_rtLogRead < h && g_rtLogRead < maxRead) {
        const RtLogLine& l = g_rtLog[g_rtLogRead & (kRtLogLines - 1)];
        if (l.s[0]) tlog("%s", l.s);
        ++g_rtLogRead;
    }
    if (g_rtLogRead >= maxRead && g_rtLogRead < h) {
        // a full ring wrapped past us: skip the stale tail, keep the newest
        tlog("[twinspeak] rtlog        : %d device-thread line(s) dropped (the line ring wrapped)\n",
             h - g_rtLogRead);
        g_rtLogRead = h;
    }
}
static_assert((kRtLogLines & (kRtLogLines - 1)) == 0, "the RT log line count must be a power of two");

// ------------------------------------ v9.6.0 THE SOFT KNEE (the clamp) ----
// The final +-1.0 clamp after the keep-alive sum was a hard clipper:
// leg1's mix sums up to six terms per output and hot 5.1/stereo content
// crosses full scale routinely -- every crossing flat-topped (the
// crackle). The knee is exact below the threshold and a scaled tangent
// curve above: y = th + (1-th)*tanh((x-th)/(1-th)). Slope at the seam
// is EXACTLY 1.0 (C1-continuous, a true soft limiter's entry) and the
// asymptote is EXACTLY 1.0 (no guard clamp -- a guard re-creates the
// flat-top it exists to remove; the first cut of this exact function
// shipped with one and the harness caught it). The map: 1.0 -> 0.988
// (-0.1 dB), 1.1 -> 0.9997, 1.2+ -> 1.0 to float precision, approached
// with every derivative ~0 -- a gentle loudness compression on the
// peaks instead of a shaved square wave.
static inline float softKnee(const float x) {
    if (x <= (float)kKneeThresh && x >= -(float)kKneeThresh) return x;   // below the knee: bit-exact
    const float a  = (x > 0.0f) ? x : -x;
    const float th = (float)kKneeThresh;
    const float over = a - th;
    const float room = 1.0f - th;    // the curve's travel: th -> 1.0
    const float y = th + room * tanhf(over / room);
    return (x > 0.0f) ? y : -y;
}

// v9.0.1 THE THREE-LINE CONSOLE STATUS (field-directed: "make the console
// status have three lines instead of just one" + "I don't want the console
// to cut off anymore. I want it so the text is always culled down to the
// precise line number"). The single \r health line is retired on the
// console: the fields paint as a three-line block (buffers / clocks /
// faults) that redraws IN PLACE at its anchor row, and every line is
// culled to the LIVE console width before it is written -- whole fields
// drop off (least important first, right to left) until the line fits, so
// the block can never wrap onto a fourth line, never scrolls the buffer by
// itself and is never cut off mid-field: it is ALWAYS exactly three lines,
// at every width, including the default 80-column console where the old
// ~100-column single line wrapped and jittered under its own \r.
static int conWidth() {
    CONSOLE_SCREEN_BUFFER_INFO ci;
    const HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE
        && GetConsoleScreenBufferInfo(h, &ci)) {
        const int w = ci.srWindow.Right - ci.srWindow.Left + 1;
        if (w >= 8) return w;          // the window the user actually sees
        if (ci.dwSize.X > 0) return ci.dwSize.X;
    }
    return 80;                         // redirected / detached: the classic default
}

// joins fields with " | ", dropping whole trailing fields until the joined
// line fits the budget; a lone field that still overflows is truncated.
static std::string cullLine(const char* const* f, int n, int budget) {
    std::string s;
    if (budget <= 0) return s;
    for (int k = n; k >= 1; --k) {
        s.clear();
        for (int i = 0; i < k; ++i) { if (i) s += " | "; s += f[i]; }
        if ((int)s.size() <= budget) return s;
    }
    s.resize((size_t)budget);
    return s;
}

// the block's redraw anchor (buffer coords of line 1) + the g_logGen
// snapshot taken right after the last block -- both live under g_logCS
// like every other console mutation.
static bool     g_stAnchorOK = false;
static COORD    g_stAnchor   = { 0, 0 };
static unsigned g_stGen      = 0;

// paints the three culled lines as one in-place block. Runs under g_logCS
// start to finish (like every tlog print) so no event line can interleave
// mid-block, and counts as ONE g_logGen bump. When anything else logged
// since the last block (g_logGen moved) the block lands fresh BELOW that
// text instead of over it -- the event line stays readable, and the next
// ticks redraw on the new anchor. No console at all (pipe / no-console
// service): append-only, unpadded -- still exactly three lines.
static void statusBlock3(const char* const* f1, int n1,
                         const char* const* f2, int n2,
                         const char* const* f3, int n3) {
    const int w      = conWidth();
    const int budget = w - 1;          // never write the last column -- the
                                       // console's wrap-pending state stays
                                       // unset and every '\n' is a clean linefeed
    std::string ln[3];
    ln[0] = cullLine(f1, n1, budget);
    ln[1] = cullLine(f2, n2, budget);
    ln[2] = cullLine(f3, n3, budget);
    EnterCriticalSection(&g_logCS);
    fflush(stdout);                    // anything still in the CRT buffer must
                                       // land BEFORE the cursor moves, or it
                                       // would flush onto the block's rows
    const HANDLE hc = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO ci;
    const bool conOK = hc && hc != INVALID_HANDLE_VALUE
                       && GetConsoleScreenBufferInfo(hc, &ci);
    bool inPlace = conOK && g_stAnchorOK && g_stGen == g_logGen;
    if (inPlace && (g_stAnchor.Y < ci.srWindow.Top
                    || g_stAnchor.Y > ci.srWindow.Bottom - 2)) {
        // v9.0.1: the stored anchor scrolled out of sight (a very long
        // event-free run eating the whole buffer) -- do NOT redraw up
        // there; drop to append so the block follows the live cursor.
        inPlace = false;
        g_stAnchorOK = false;
    }
    if (inPlace)
        SetConsoleCursorPosition(hc, g_stAnchor);     // the same three rows again
    for (int i = 0; i < 3; ++i) {
        std::string s = ln[i];
        if ((int)s.size() > budget)
            s.resize((size_t)budget);
        else if (inPlace && (int)s.size() < budget)
            s.append((size_t)(budget - (int)s.size()), ' ');  // blank stale chars
        s += '\n';
        fwrite(s.data(), 1, s.size(), stdout);
    }
    ++g_logGen;                        // the block is one print, tlog-style
    if (conOK && GetConsoleScreenBufferInfo(hc, &ci)
        && ci.dwCursorPosition.X == 0 && ci.dwCursorPosition.Y >= 3) {
        g_stAnchor.X = 0;              // line 1 sits three rows above the cursor
        g_stAnchor.Y = (SHORT)(ci.dwCursorPosition.Y - 3);
        g_stAnchorOK = true;
    } else {
        g_stAnchorOK = false;          // no console / odd cursor: append-only
    }
    g_stGen = g_logGen;
    fflush(stdout);
    LeaveCriticalSection(&g_logCS);
}

static std::wstring narrowToWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::wstring wLower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower((wint_t)c);
    return s;
}
static bool wContainsCI(const std::wstring& hay, const std::wstring& needle) {
    if (needle.empty()) return true;
    return wLower(hay).find(wLower(needle)) != std::wstring::npos;
}

static IAudioEndpointVolume* endpointVolFromIdString(LPCWSTR idStr) {
    if (!idStr || !idStr[0]) return nullptr;
    IAudioEndpointVolume* out = nullptr;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return nullptr;
    IMMDevice* dev = nullptr;
    if (SUCCEEDED(en->GetDevice(idStr, &dev)) && dev) {
        dev->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr, (void**)&out);
        dev->Release();
    }
    en->Release();
    return out;
}

// v7.6.3: is this endpoint (by its id string) the CURRENT Windows default
// playback (render) device? The pin layer must never write a volume to the
// endpoint the user is LISTENING on: when a leg's device IS the default
// render endpoint (the yield_default case), its volume slider belongs to
// the user -- engine start and reopen must leave it exactly where it is.
// Exact id-string compare: friendly names can collide, endpoint ids cannot.
static bool isDefaultRenderEndpointId(const wchar_t* idStr) {
    if (!idStr || !idStr[0]) return false;
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    bool mine = false;
    IMMDevice* def = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &def)) && def) {
        LPWSTR defId = nullptr;
        if (SUCCEEDED(def->GetId(&defId)) && defId) {
            mine = wcscmp(defId, idStr) == 0;
            CoTaskMemFree(defId);
        }
        def->Release();
    }
    en->Release();
    return mine;
}

// the render (playback) side of the VAC cable, matched by name against
// input_device -- its IAudioEndpointVolume IS "VAC's volume".
static IAudioEndpointVolume* findRenderEndpointVolume(const std::string& nameNeedle,
                                                      std::wstring* outName) {
    IAudioEndpointVolume* result = nullptr;
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return nullptr;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n && !result; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal) {
                        if (wContainsCI(var.pwszVal, wNeedle)) {
                            const std::wstring nm = var.pwszVal;
                            if (SUCCEEDED(dev->Activate(kIID_IAudioEndpointVolume, CLSCTX_ALL,
                                                        nullptr, (void**)&result)) && result) {
                                if (outName) *outName = nm;
                            }
                        }
                    }
                    PropVariantClear(&var);
                }
                if (ps) ps->Release();
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
    return result;
}

// v8.4.22 THE UPMIX KILL SWITCH: Windows' shared-mode engine upmixes a
// stereo app stream into the cable's multi-channel endpoint, and the
// endpoint's SysFx chain (Speaker Fill et al) spreads it further -- the
// phantom center the upmix guard was built to kill. This writes the
// "Disable all enhancements" flag (PKEY_AudioEndpoint_Disable_SysFx) on
// the cable's playback endpoint -- the same flag the Sound control
// panel's checkbox flips -- so the APO chain stops feeding the phantom at
// the source. Best effort: logged, never fatal (a failure leaves the
// upmix guard's fingerprint doing the same job, and the Sound control
// panel checkbox remains the manual path).
static void disableEndpointSysFx(const std::string& nameNeedle) {
    static const PROPERTYKEY kPKEY_AudioEndpoint_Disable_SysFx = {
        { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 5 };
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    bool match = false;
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                    if (!match) { dev->Release(); continue; }
                    // matched: reopen READWRITE and flip the flag
                    IPropertyStore* psW = nullptr;
                    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READWRITE, &psW)) && psW) {
                        PROPVARIANT cur; PropVariantInit(&cur);
                        bool already = false;
                        if (SUCCEEDED(psW->GetValue(kPKEY_AudioEndpoint_Disable_SysFx, &cur)) &&
                            cur.vt == VT_UI4)
                            already = (cur.ulVal != 0);
                        PropVariantClear(&cur);
                        if (already) {
                            tlog("[twinspeak] upmix kill    : SysFx already disabled on the cable's playback\n"
                                 "                            endpoint (\"%ls\") -- Speaker Fill/enhancements are\n"
                                 "                            not feeding the phantom center\n", dev ? L"" : L"");
                        } else {
                            PROPVARIANT var2; PropVariantInit(&var2);
                            var2.vt = VT_UI4;
                            var2.ulVal = 1;
                            if (SUCCEEDED(psW->SetValue(kPKEY_AudioEndpoint_Disable_SysFx, var2)) &&
                                SUCCEEDED(psW->Commit())) {
                                tlog("[twinspeak] upmix kill    : SysFx DISABLED on the cable's playback endpoint\n"
                                     "                            -- Speaker Fill/enhancements stop feeding the\n"
                                     "                            phantom center at the source (new streams pick it\n"
                                     "                            up; the Sound control panel checkbox is the manual\n"
                                     "                            equivalent)\n");
                            } else {
                                tlog("[twinspeak] upmix kill    : writing SysFx on the cable's playback endpoint\n"
                                     "                            FAILED (err %lu) -- the Sound control panel's\n"
                                     "                            \"Disable all enhancements\" checkbox is the manual\n"
                                     "                            equivalent\n",
                                     (unsigned long)GetLastError());
                            }
                            PropVariantClear(&var2);
                        }
                        psW->Release();
                    }
                    dev->Release();
                    break;   // the first needle match wins, like the volume pin
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
}

// v3.9: when the volume endpoint cannot be matched, show the user EVERY
// render endpoint Windows has, with its state, so the exact playback-side
// name of the cable is visible and can go into volume_endpoint.
static void logRenderEndpoints() {
    tlog( "[twinspeak] volume        : render endpoints on this system (any state):\n");
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en) {
        tlog( "[twinspeak] volume        :   (COM enumeration unavailable)\n");
        return;
    }
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATEMASK_ALL, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                DWORD st = 0;
                dev->GetState(&st);
                const char* stn = (st == DEVICE_STATE_ACTIVE)     ? "active"   :
                                  (st == DEVICE_STATE_DISABLED)   ? "DISABLED" :
                                  (st == DEVICE_STATE_NOTPRESENT) ? "notpres"  : "unplugged";
                char nmA[256] = "(unnamed)";
                IPropertyStore* ps = nullptr;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        WideCharToMultiByte(CP_UTF8, 0, var.pwszVal, -1,
                                            nmA, (int)sizeof(nmA), nullptr, nullptr);
                    PropVariantClear(&var);
                    ps->Release();
                }
                tlog( "[twinspeak] volume        :   [%-8s] \"%s\"\n", stn, nmA);
                dev->Release();
            }
        }
        col->Release();
    } else {
        tlog( "[twinspeak] volume        :   (enumeration failed)\n");
    }
    en->Release();
    tlog( "[twinspeak] volume        : to use one of these, put its exact name into\n"
                    "            volume_endpoint = <name>   in the ini (the endpoint must be\n"
                    "            ACTIVE in Windows sound settings for the slider to move).\n");
}

// every 2 s from the watcher: every WASAPI leg's endpoint must sit at 100%
// unmuted. Also re-resolves a pin whose endpoint id changed (watchdog reopen).
static void pinCheckTick() {
    if (!g_cfg.pinOutputs) return;
    // v3.9: this runs on the watcher thread and no longer touches Leg fields
    // -- tryRestartLeg (main thread) re-pins after a reopen, so the two
    // threads never race on the same Leg state.
    for (int i = 0; i < 4; ++i) {   // v8.4.0: all four legs
        if (g_leg[i].disabled) continue;   // nothing held, nothing to pin
        // v6.5.15: a yielded leg's device IS the Windows default render
        // endpoint -- its volume slider belongs to the user, not to us.
        // (The yield release already drops the handle; this skip is the
        // belt to that suspenders.)
        if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
        IAudioEndpointVolume* v = g_pin[i].vol;
        if (!v) continue;
        float s = 0.0f; BOOL m = FALSE;
        if (SUCCEEDED(v->GetMasterVolumeLevelScalar(&s)) && SUCCEEDED(v->GetMute(&m))) {
            if (m != FALSE || s < 0.999f) {
                v->SetMasterVolumeLevelScalar(1.0f, nullptr);
                v->SetMute(FALSE, nullptr);
                static unsigned long long lastPinLog[4] = { 0, 0, 0, 0 };
                const unsigned long long now = GetTickCount64();
                if (now - lastPinLog[i] >= 5000) {
                    tlog( "[twinspeak] out%d: endpoint volume drifted to %.0f%%%s -- re-pinned to 100%%/unmuted\n",
                            i + 1, s * 100.0f, (m != FALSE) ? " MUTED" : "");
                    lastPinLog[i] = now;
                }
            }
        }
    }
}

static DWORD WINAPI volumeWatchThread(LPVOID) {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    unsigned tick = 0;
    while (g_run.load()) {
        Sleep(25);
        if (!g_run.load()) break;
        if (g_srcVol) {
            float v = 1.0f; BOOL m = FALSE;
            if (SUCCEEDED(g_srcVol->GetMasterVolumeLevelScalar(&v)))
                g_vol.store(v, std::memory_order_relaxed);
            if (SUCCEEDED(g_srcVol->GetMute(&m)))
                g_volMuted.store(m != FALSE, std::memory_order_relaxed);
            g_volFollowLive.store(true, std::memory_order_relaxed);
        }
        if (++tick % 80 == 0) pinCheckTick();   // ~2 s
    }
    if (com) CoUninitialize();
    return 0;
}

// --------------------------------------------------- v6.5.2 POWER GUARD ----
// The adaptive-power layer. g_powerPark is read by the pumps and the
// health loop; the window thread only logs and flips flags -- every
// reopen stays on the health-loop thread that owns the devices.
static std::atomic<bool> g_powerPark{false};    // PBT_APMSUSPEND: pumps idle
static std::atomic<bool> g_powerWoken{false};   // resume: health loop rebuilds
static constexpr long kCollapsePpm = 100000;    // +-10%: 25x the worst healthy
                                                // wobble seen in the field log

static LRESULT CALLBACK powerWndProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    (void)w; (void)lp;
    if (m == WM_POWERBROADCAST) {
        if (wp == PBT_APMSUSPEND) {
            if (!g_powerPark.exchange(true))
                tlog("[twinspeak] power guard : system suspend -- parking the pumps (audio resumes on wake)\n");
        } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
            // RESUMESUSPEND trails RESUMEAUTOMATIC on user-initiated
            // wakes; the health loop consumes the flag once, so raising
            // it twice is harmless.
            g_powerPark.store(false, std::memory_order_relaxed);
            g_powerWoken.store(true, std::memory_order_relaxed);
        }
        return TRUE;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static DWORD WINAPI powerThread(LPVOID) {
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = powerWndProc;
    wc.lpszClassName = L"twinspeak_power_guard";
    wc.hInstance     = GetModuleHandleW(nullptr);
    if (!RegisterClassExW(&wc)) return 0;
    // style 0 = never visible; a NORMAL top-level window so broadcast
    // WM_POWERBROADCAST reaches it (message-only windows get nothing).
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", 0,
                             0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return 0;
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}

// ------------------------------------------------------------- callbacks ----
// capture callback: dumb fan-out. The less work happens here, the better --
// each pump thread does its own leg's mixing, on its own thread, in parallel.
// (v9.1.7: the v9.1.6 chime injection is REVERTED -- the chime is leg1's
// device-layer cue now, and this is the dumb fan-out again, bit-exact.)
static void capCallback(ma_device*, void*, const void* pInput, ma_uint32 frameCount) {
    boostDeviceThreadCore(0);                                      // v9.2.0: MMCSS + the capture core pin (LP 1)
    g_hbCap.store(GetTickCount64(), std::memory_order_relaxed);   // v3.8 watchdog
    if (!pInput || frameCount == 0) return;
    const float* in = (const float*)pInput;
    for (int i = 0; i < 4; ++i) {
        // v8.4.0: a disabled rear leg owns no ring (pushOverwrite on an
        // uninit ring would be UB) -- empty device = nothing to feed.
        if (g_leg[i].disabled) continue;
        size_t dropped = g_leg[i].raw.pushOverwrite(in, frameCount);
        if (dropped) {
            g_leg[i].rawDrop.fetch_add(dropped);
            // v6.4: an overwrite silently consumed the oldest frames -- their
            // sequence numbers are skipped with them (the stream is now that
            // much fresher; the ledger must see the same skip).
            g_leg[i].raw.seqTailAdvance(g_leg[i].raw.seqTail.load(std::memory_order_relaxed)
                                        + dropped);
        }
        g_leg[i].captured.fetch_add(frameCount, std::memory_order_relaxed); // v6.0 off-meter (cable clock)
    }
}

// ------------------------------------------------- v8.4.20 the two halves ---
// v8.4.20 THE REFERENCE IS LEG1 AGAIN (field-directed: "I would just go
// back to having the cable clock be leg1, because I think the mains are
// the better choice of matter anyway ... you're syncing against an
// existing hardware device's clock (which has this crystal built inside it
// anyway)"). The v8.4.17 cable-clock pinning is REVERTED: the CABLE's
// shared-mode "clock" is audiodg's soft mix schedule -- no crystal, all
// jitter -- while LEG1 is an existing hardware device with a real crystal
// inside it, and the mains are the anchor the user's ears calibrate
// against. The two-mechanism split returns, carrying every lesson since:
// (1) masterDepthGuard, below -- LEG1's own ring depth (bloat + the
// mains' own drift), which no difference metric can see; (2) syncToFirst,
// below that -- the cross-leg servo for the slaves, sync to LEG1's
// boundary with v8.4.15's delay-neutral metric standing (each leg
// subtracts its own delay: err = (depth2 - delay2) - (depth1 - delay1),
// so a delay on any leg can never drag the others). The v8.4.13+ rules
// all stand: BITE-ONLY (the 16-frame nudge chased the two rings'
// capture-burst phase jitter ten skips a second -- THE CRACKLE), NO
// BASELINE (the error is the measured offset; nothing is ever blessed),
// NO RE-LATCH (a jump is ground back like any other error), THE PAD
// BUDGET (the EARLY bite delivers 240 frames of stall across consecutive
// switches -- five times the measured Realtek-vs-cable sink), THE
// DEFERRED LANDING and the device-buffer floor anchor (v8.4.18).
static size_t masterDepthGuard(Leg& L, size_t frameCount)
{
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs - L.lastSyncMs < kSyncNudgeMs) return 0;   // slow: one look per window
    L.lastSyncMs = nowMs;
    const long long over = (long long)L.raw.count()
                         - (long long)L.delayFrames     // the real backlog above the leg's own delay
                         - (long long)L.anchorFrames;   // v8.4.18: the leg's own device-buffer floor
    if (over >= (long long)kDriftCorrectFr) {           // LATE: the warden bite -- ARMED, executed quiet
        // v8.4.21 QUIET-WINDOW EXECUTION: the drop is armed here and lands
        // inside a digital-silence window in the switch loop (see
        // bufferSwitchFill) -- a skip inside silence is bit-silent and
        // cannot click. The valve: past 10 ms of accumulated drift the
        // bite executes regardless (10 ms of desync is worse than one
        // gentle skip per hours).
        if (nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.biteDue    = (size_t)kDriftCorrectFr;
            L.biteForced = (over >= (long long)(2 * kDriftCorrectFr));
            L.lastBiteMs = nowMs;
        }
        return 0;
    }
    if (over <= 0) {                                    // EARLY: at/below the device-buffer floor
        // v8.4.19 THE PAD BUDGET: one bite = 240 frames of boundary stall,
        // delivered across consecutive switches (each capped at
        // frameCount-1 by the hold-region clamp). At the field's 48-frame
        // WASAPI callbacks a single-pad-per-2-s refills only ~47 frames --
        // five times weaker than the sink the budget now overpowers. The
        // pad is NOT deferred: a held sample cannot click, and it is the
        // anti-starvation tool.
        if (L.padBudget == 0 && nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.padBudget = (size_t)kDriftCorrectFr;
            L.wardenPads++;
            if (nowMs - L.lastSyncLogMs >= 10000) {
                L.lastSyncLogMs = nowMs;
                rtlog("[twinspeak] depth out1    : ring %lld fr under its anchor -- the guard armed a %d-frame pad\n"
                     "                            budget (%llu total; the stall is delivered across the next\n"
                     "                            switches -- a held sample, never a hole)\n",
                     over, kDriftCorrectFr, (unsigned long long)L.wardenPads);
            }
        }
        if (L.padBudget && frameCount >= 2) {
            const size_t pad = (frameCount - 1 < L.padBudget)
                             ? (frameCount - 1) : L.padBudget;
            return pad;
        }
        return 0;
    }
    return 0;                                           // inside the bite dead-band: hold
}

// v8.4.20 THE CROSS-LEG SERVO, RESTORED (the v8.4.7-8.4.16 lineage, carrying
// every lesson since): out2/out3 sync their UNDELAYED boundaries to LEG1's
// -- the first device is the master and the reference again, its own ring
// depth owned by masterDepthGuard above. The metric is v8.4.15's
// delay-neutral difference (each leg subtracts its own delay), the
// corrections are v8.4.16's BITE-ONLY warden bites, the error is v8.4.13's
// no-baseline measured offset, the EARLY side spends v8.4.19's PAD BUDGET,
// and no re-latch exists anywhere (v8.4.12). A yielded or heart-silent
// leg1 freezes the sync whole (a parked leg's ring still evicts, and
// eviction jitter is not a clock to follow). Returns the number of pad
// frames the switch must synthesize (0, or up to kDriftCorrectFr, clamped
// under the block). No ini key, no UI row: the constants are the engine's
// truth.
static size_t syncToFirst(int idx, Leg& L, size_t frameCount)
{
    const unsigned long long nowMs = GetTickCount64();
    // v9.6.0 THE SYNC TOKEN SPLIT: this is SYNCTOFIRST'S OWN TOKEN. The
    // old check read lastSyncMs -- the SAME field masterDepthGuard stamps
    // a few lines earlier in every switch -- so this body never ran: the
    // master guard always spent the token first, and the only cross-leg
    // correction in packet_mode = off was unreachable dead code.
    if (nowMs - L.lastXSyncMs < kSyncNudgeMs) return 0;   // slow: one look per window
    L.lastXSyncMs = nowMs;
    // v9.6.1 THE AUDIO CLOCK: the reference is whichever leg the ini
    // names (leg1 default -- the Realtek, the field's proven master).
    // The reference leg itself never syncs (its own depth guard owns it).
    const int ref = audioClockRef();
    if (ref < 0) return 0;               // audio_clock = off: no cross-leg sync
    if (idx == ref) return 0;
    // the reference must be ALIVE as a reference: not yielded, its device
    // callback heartbeating. Otherwise freeze (nudge nothing).
    if (g_leg[ref].yielded.load(std::memory_order_relaxed)) return 0;
    if (nowMs - hbOutGet(ref) > kSyncRefDeadMs) return 0;
    // v9.6.2 THE INTERPOLATED-BOUNDARY METRIC (the steer's twin): the
    // old form read the raw seqTail difference, which carries the
    // device-tick lattice -- at the warden's 2 s cadence it read a
    // +-384 fr lattice sample as a real offset. Both legs' pop
    // boundaries are read through the seqlock and interpolated through
    // their current bites (elapsed x rate x ratio from the publish
    // timestamps, SYMMETRIC on both sides): the difference is flat, the
    // device pair's callback phase rides as a bounded constant the
    // warden's own corrections absorb. The delay prefills ride inside
    // each boundary (delay-neutral, a knob on any leg can never drag
    // the others).
    long long bndL = 0, bndR = 0, biteL = 0, biteR = 0;
    if (!legBoundaryNow(idx, &bndL, &biteL) ||
        !legBoundaryNow(ref, &bndR, &biteR)) return 0;
    const long long off = (bndR + biteR) - (bndL + biteL);   // + = this leg AHEAD of the reference
    // settle: the pure startup hush -- the prefills and the start-align
    // pads are through before the first correction (the prefill phase
    // makes the raw difference meaningless; 2 s covers any delay).
    const unsigned long long fsUs = L.firstSwitchUs.load(std::memory_order_relaxed);
    if (fsUs == 0 || nowMs - L.lastReopenMs < kSyncSettleMs) return 0;
    LARGE_INTEGER fsw;
    QueryPerformanceCounter(&fsw);
    const unsigned long long nowUs =
        (unsigned long long)((double)fsw.QuadPart * 1e6 / g_qpf);
    if (nowUs - fsUs < (unsigned long long)kSyncSettleMs * 1000ull) return 0;
    // v8.4.13: NO BASELINE -- the error IS the measured offset.
    const long long err = off;   // + = this leg is LATE vs the reference
    // v8.4.16 BITE-ONLY: the 16-frame nudge chased the two rings'
    // capture-burst phase jitter ten skips a second -- THE CRACKLE. A
    // correction is a 240-frame warden bite, at most one per 2 s, taken
    // only when the drift has actually accumulated past 5 ms. v8.4.12: NO
    // RE-LATCH anywhere -- a jump is ground back like any other error.
    if (err >= (long long)kDriftCorrectFr) {            // LATE: the warden bite -- ARMED, executed quiet
        // v8.4.21 QUIET-WINDOW EXECUTION (see bufferSwitchFill): the drop
        // lands inside a digital-silence window and cannot click. The
        // valve: past 10 ms of accumulated drift it executes regardless.
        if (nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.biteDue    = (size_t)kDriftCorrectFr;
            L.biteForced = (err >= (long long)(2 * kDriftCorrectFr));
            L.lastBiteMs = nowMs;
        }
        return 0;
    }
    if (err <= -(long long)kDriftCorrectFr) {           // EARLY: the pad budget (held samples)
        if (L.padBudget == 0 && nowMs - L.lastBiteMs >= kDriftIntervalMs) {
            L.padBudget = (size_t)kDriftCorrectFr;
            L.wardenPads++;
            if (nowMs - L.lastSyncLogMs >= 10000) {
                L.lastSyncLogMs = nowMs;
                rtlog("[twinspeak] sync out%d     : %lld fr early vs out1 -- the guard armed a %d-frame pad\n"
                     "                            budget (%llu total; the stall is delivered across the next\n"
                     "                            switches -- a held sample, never a hole)\n",
                     idx + 1, err, kDriftCorrectFr, (unsigned long long)L.wardenPads);
            }
        }
        if (L.padBudget && frameCount >= 2) {
            // clamp under the block: the pad region must repeat a REAL mixed
            // frame (holdSrc = the last popped frame), never read past it.
            const size_t pad = (frameCount - 1 < L.padBudget)
                             ? (frameCount - 1) : L.padBudget;
            return pad;
        }
        return 0;
    }
    return 0;                                           // below the bite threshold: hold
}

// --------------------------- v9.6.0/v9.6.1 THE PACKET-MODE CROSS-LEG STEER ---
// Packet mode had NO cross-leg mechanism at all before v9.6.0: the servo
// held each leg independently at delay + anchor + floor, so any difference
// in negotiated period, device buffer, or DAC start between the legs was a
// PERMANENT inter-leg offset only the user's delay knobs could trim.
// v9.6.1: the reference is THE AUDIO CLOCK (audioClockRef -- leg1 by
// default, the field's Realtek), the metric is the reference's own
// expression VERBATIM (the v9.6.0 cut had it inverted and pushed
// misaligned legs APART -- the sign fix), and the law is the DAMPED
// INCREMENTAL form:
//     err  = (seqTail_ref + delay_ref) - (seqTail_L + delay_L)  [+ = LATE]
//     steer -= clamp(err/4, +-60)         (per 100 ms look)
// WHY DAMPED: the naive "exact" law steer = (anchor_ref - anchor_L) - err
// has loop gain -1 at its own fixed point -- at settled depth the measured
// err ALREADY contains the geometric anchor offset, so the law applies the
// geometry correction twice and the setpoint limit-cycles between two
// values (a period-2 oscillation the loop trace proved: 0, -768, 0, -768
// -- an 8 ms square wave in the inter-leg offset). The quarter-step law
// instead walks the setpoint toward the boundary equality: its fixed
// point is err = 0 EXACTLY (the slave's content boundary sits on the
// reference's; anchor differences are absorbed into the setpoint
// automatically, with no explicit anchor term at all), converging at
// (3/4)^n per look -- 90% in ~0.9 s, fully settled in ~2 s -- and a
// transient backlog the depth servo is already draining moves the
// setpoint at most 60 fr (1.25 ms) per look, so the two loops can never
// fight. The delay prefills ride inside the metric (delay-neutral: a
// delay on any leg can never drag the others). The correction spends
// through the SAME PI + slew anti-wobble discipline (<= 0.2 ppm/period
// near target): a rate bend, never a skip. Device-thread only, called
// from bufferSwitchFill before the pop loop.
static void pktSteerToRef(int idx, Leg& L)
{
    const unsigned long long nowMs = GetTickCount64();
    if (nowMs - L.lastSteerMs < 2ull * kSyncNudgeMs) return;   // v9.6.2: one look per 200 ms (the outer loop must be slower than the servo it moves)
    L.lastSteerMs = nowMs;
    const int ref = audioClockRef();
    bool live = true;
    do {
        if (ref < 0) { live = false; break; }           // off: nothing follows anything
        if (idx == ref) { live = false; break; }        // the reference never steers
        // the reference must be ALIVE: not yielded, heartbeating, and
        // past BOTH legs' settle hush (the prefills and the start-align
        // pads are through before the first correction).
        if (g_leg[ref].yielded.load(std::memory_order_relaxed)) { live = false; break; }
        if (L.yielded.load(std::memory_order_relaxed)) { live = false; break; }
        if (nowMs - hbOutGet(ref) > kSyncRefDeadMs) { live = false; break; }
        if (nowMs - hbOutGet(idx) > kSyncRefDeadMs) { live = false; break; }
        if (nowMs - L.lastReopenMs < kSteerSettleMs) { live = false; break; }
        if (nowMs - g_leg[ref].lastReopenMs < kSteerSettleMs) { live = false; break; }
        const unsigned long long fsUs = L.firstSwitchUs.load(std::memory_order_relaxed);
        if (fsUs == 0) { live = false; break; }
    } while (false);
    // THE FREEZE: a dead/yielded/settling reference is not a clock to
    // follow -- and a latched steer is not a safe setpoint to keep. The
    // steer ramps to zero at 1/8 of its travel per look (a full release
    // in ~0.8 s), smooth on the same scale the servo moves. (With the
    // reference dead, each leg's own depth servo still holds it safe.)
    if (!live) {
        if (L.pktSteerFr >  kSteerMaxFr / 8) L.pktSteerFr -= kSteerMaxFr / 8;
        else if (L.pktSteerFr < -kSteerMaxFr / 8) L.pktSteerFr += kSteerMaxFr / 8;
        else L.pktSteerFr = 0;
        return;
    }
    // THE METRIC (v9.6.2: THE INTERPOLATED BOUNDARY, SYMMETRIC): each
    // leg's content position at the DAC, NOW -- the pop boundary (seqTail
    // + delay, the v8.4.15 delay-neutral quantity) plus the linear
    // interpolation through its current bite (elapsed x rate x ratio,
    // computed from the publish timestamp). The interpolation is the
    // whole fix, and it must be applied to BOTH legs symmetrically:
    //   - the RAW boundary difference sampled at free-running instants is
    //     a 0/+-period LATTICE (each boundary is a staircase); a constant
    //     sign at the look rate railed the v9.6.1 steer and wound the
    //     servo into a sustained ~10000 ppm pitch bend -- the field's
    //     "center sounds pitched up";
    //   - the INTERPOLATED difference is FLAT (the staircases become
    //     lines; the residual is sub-ms sampling noise the EMA removes)
    //     and carries the device pair's callback PHASE offset as a
    //     CONSTANT bias, bounded by one period. That bias is a REAL
    //     inter-leg timing offset (each DAC genuinely plays its content
    //     phase-shifted); the steer corrects it ONCE -- a bounded depth
    //     shift inside the travel clamp -- and then holds. No sustained
    //     trim, no pitch error. (An asymmetric correction -- subtracting
    //     only one leg's bite -- leaves a sawtooth; the sim proved both
    //     failure modes.)
    // err: + = this leg's DAC plays a LATER program instant than the
    // reference's = this leg is AHEAD; the step RAISES its target so the
    // ring holds content back. (Sign chain, CONVERGENT: ahead -> err + ->
    // step + -> steer rises -> depth target rises -> bndL drops -> err
    // falls. d(err)/d(steer) = -1, loop gain 1/4.)
    long long bndL = 0, bndR = 0, biteL = 0, biteR = 0;
    if (!legBoundaryNow(idx, &bndL, &biteL) ||
        !legBoundaryNow(ref, &bndR, &biteR)) {
        // an unpublished estimator (pre-first-switch / just-reopened):
        // not a clock to follow -- take the freeze path below
        if (L.pktSteerFr >  kSteerMaxFr / 8) L.pktSteerFr -= kSteerMaxFr / 8;
        else if (L.pktSteerFr < -kSteerMaxFr / 8) L.pktSteerFr += kSteerMaxFr / 8;
        else L.pktSteerFr = 0;
        return;
    }
    const long long err = (bndL + biteL) - (bndR + biteR);   // LEG minus REFERENCE (+ = this leg ahead)
    // the slow EMA of the error (tau ~ 2 s of looks): the flat signal's
    // residual sampling noise (sub-ms) averages away; a step or reopen
    // still passes through at the look rate
    {
        const double a = (double)kSyncNudgeMs / 2000.0;
        L.steerErrEma += a * ((double)err - L.steerErrEma);
    }
    const long long errS = (long long)(L.steerErrEma + ((L.steerErrEma >= 0.0) ? 0.5 : -0.5));
    // THE SETTLE GATE (cascade control's rule): the outer loop may only
    // step when the inner loop is QUIET -- |perr| inside the servo's
    // engage band. Without the gate the steer walks the target while the
    // servo is still draining the last step: the two loops fight, the
    // steer oscillates rail-to-rail (the sim's limit cycle), and the
    // servo's integrator winds with every walk.
    const long long perrNow = L.pktLastPerr;
    if (perrNow > -kPktEngageFr && perrNow < kPktEngageFr) {
        // THE DAMPED STEP: inside the 1/3 ms dead-band, hold; outside,
        // walk the setpoint toward alignment by a quarter, capped at
        // 30 fr/look (a 0.6 ms setpoint move -- the servo closes it in
        // ~0.3 s at the trim's authority, before the next look).
        if (errS > kSteerDeadFr || errS < -kSteerDeadFr) {
            long long step = errS / 4;
            if      (step >  30) step =  30;
            else if (step < -30) step = -30;
            long long s = (long long)L.pktSteerFr + step;   // AHEAD (err>0): the setpoint RISES (hold content back)
            const long long lim = (long long)kSteerMaxFr    // the bite + one period of phase bias:
                                + (long long)kOutPeriodFrames;   // the constant the steer exists to correct
            if      (s >  lim) s =  lim;
            else if (s < -lim) s = -lim;
            if (s != (long long)L.pktSteerFr) {
                L.pktSteerFr = (long)s;
                L.pktSteerReset = true;   // the target moved: the servo's PI starts a fresh settle (no hangover)
            }
        }
    }
}


// ------------------- v9.6.0 SERVO TUNING + ANCHOR RECONCILIATION -----------
// (a) anchorFrames was set ONCE at ring init (1.5 x the REQUESTED period)
// and never followed the device again: a watchdog reopen that landed
// shared, or a driver that negotiated periods x N, left the servo aiming
// at the OLD mode's anchor forever -- a permanent trim bend (a pitch
// error on a matched clock). The anchor is now reconciled from the REAL
// device geometry at EVERY (re)open: period x periods, converted from the
// device's own rate to 48k source frames (the ring is 48k space).
// (b) the EMA alphas are computed from THIS leg's real period so the
// servo's time constants are 1 s / 8 s of REAL TIME on every device
// (the constants assumed 768 fr; at 96 fr the "8 s" slow EMA ran 1 s).
// Main-thread only (the device fields are set before start / inside a
// reopen, before the new device thread exists).
static void legUpdateServoTuning(int idx)
{
    Leg& L = g_leg[idx];
    const ma_device* d = &L.dev;
    unsigned periodFr = d->playback.internalPeriodSizeInFrames;
    unsigned periods  = d->playback.internalPeriods;
    unsigned rate     = d->playback.internalSampleRate;
    if (!periodFr || !periods) { periodFr = kOutPeriodFrames; periods = kOutPeriods; }
    if (!rate) rate = (unsigned)kSampleRate;
    // the REAL device buffer, in SOURCE (48k) frames -- the space the ring
    // and the servo live in. floored at one period so a bogus report can
    // never zero the anchor.
    double buf48 = (double)periodFr * (double)periods * (double)kSampleRate / (double)rate;
    long long anchor = (long long)(buf48 + 0.5);
    const long long minAnchor = (long long)periodFr * (long long)kSampleRate / (long long)rate;
    if (anchor < minAnchor) anchor = minAnchor;
    if (anchor > 4096) anchor = 4096;   // a runaway report: 85 ms of anchor is not physics
    // v9.6.6: in PACKET MODE the anchor is the LATENCY KNOB, not the
    // device buffer. The old anchor (the device buffer, 2 x period = 16 ms
    // on the field's legs) modeled the pre-packet warden's pad target; in
    // packet mode the ring's one real job is bridging the CAPTURE quanta,
    // and the device buffer sits DOWNSTREAM of the ring (it adds its own
    // latency on top; holding ring-space for it double-counted). The
    // servo target becomes delay + latency_ms exactly: the knob the
    // field asked for ("reduce the latency to 10ms max instead of ~24ms
    // as I observe" -- the observed 24 was THIS anchor 16 + the old 8 ms
    // burst floor). Clamped so the engaged span (one callback's take)
    // always fits above the delay floor: latency < one period + the
    // lookahead rides at the clamp. packet_mode = off keeps the warden's
    // device-buffer anchor (the v8.4.18 discipline is untouched).
    if (g_cfg.packetMode) {
        long long want = (long long)((double)kSampleRate * (double)g_cfg.latencyMs / 1000.0)
                       - (long long)kPktFloorFr;
        const long long spanSafe = minAnchor;   // one negotiated period, 48k frames
        if (want < spanSafe) want = spanSafe;
        if (want > 4096) want = 4096;
        anchor = want;
    }
    L.anchorFrames = (size_t)anchor;
    // tau = period / rate seconds per update; alpha = update / (tau + update)
    const double upd = (double)periodFr / (double)rate;   // seconds between once-per-period updates
    L.pktEmaAlpha     = upd / (kPktEmaTauFast + upd);
    L.pktEmaSlowAlpha = upd / (kPktEmaTauSlow + upd);
}

// v8.1.0 forward declarations: the stripped switch sits at the TOP of the
// playback section, above the mixer / tick / EQ definitions it calls (the
// pumps that used to separate them are gone). Definitions stay where they
// were; only their names are promised here.
static void mixBlock(int idx, const float* sc, float* chunk, size_t n);
// v9.3.0: leg1's mix rides the crew (defined with the crew block below)
static void mixCrewLeg1(const float gL, const float gR, const float gLfe,
                        const float gRL, const float gRR, const float gSL, const float gSR,
                        const float gC, bool cLive, bool slLive, bool srLive,
                        bool rlLive, bool rrLive, bool combAdv,
                        const float* sc, float* chunk, const size_t n);
// v9.5.9: the tickSum prototype is RETIRED with the injection tick.
static void centerEqFlushZ();                    // defined next to g_ceq
static void surroundBassFlushZ();                // v8.5.1, defined next to g_sbeq
static void rearCombFlushZ();                    // v9.1.0, defined next to g_rcomb
static void centerVirtualFlushZ();               // v9.1.1, defined next to g_cvc
static void lfePsyFlushZ(const int leg);         // v9.6.0, defined next to g_lfe
static bool bitZero8(const float* p, size_t n);         // v6.6.9, defined below
static void landReopenedRing(int idx);           // v8.4.14: the deferred reopen landing (defined in the reopen section)
static std::atomic<bool> g_tickOn{false};        // moved up from the tick block (v8.1.0)

// v8.1.0 playback core -- THE STRIPPED SWITCH, bit-exact, ONE code path
// (every device callback lands here): pop the leg's raw fan-out ring
// DIRECTLY (the pumps and the out rings are GONE), mix INLINE, and play
// SILENCE for any shortfall -- no replay tile, no miss history, no
// escalation, no hold-off, no gated drops. The DAC hears exactly what
// capture delivered, at the depth delay_ms set. A short switch counts
// into 'und'; capture excess evicts oldest at the raw cap
// (capCallback's pushOverwrite, ledger-true). frameCount = the REAL device
// bite (the negotiated period; v9.0.1: one constant request everywhere).
// -------------------------------------- v9.5.0 PACKET MODE: the sampler ----
// Hermite 4-point, 8ch, stream-continuous across chunks (the 3-knot history
// rides the Leg). Produces up to maxOut DEVICE frames from the popped source
// chunk sc[0..n); returns the count produced. pktPhase is CHUNK-LOCAL: the
// curve's position relative to this chunk's first frame (may be negative --
// knot lookahead the previous chunk left behind); pktHist holds the 3 frames
// before the chunk. At integer positions the Hermite basis is EXACT (h00=1,
// the rest 0); the curve is continuous across chunk seams by construction
// (same knots, same phase).
static size_t pktResample(Leg& L, const float* sc, size_t n, float* dst8, size_t maxOut)
{
    if (!L.pktHaveHist) {
        if (n < 4) return 0;   // too thin to interpolate: the caller re-tracks
        for (int c = 0; c < kInCh; ++c) {
            L.pktHist[0][c] = sc[0 * kInCh + c];
            L.pktHist[1][c] = sc[1 * kInCh + c];
            L.pktHist[2][c] = sc[2 * kInCh + c];
            L.pktHist[3][c] = sc[3 * kInCh + c];
        }
        L.pktPhase = 4.0;      // the one-time prime: the curve starts ON sc[4]
        L.pktHaveHist = true;
    }
    const double ratio = L.pktRatio;
    double s = L.pktPhase;
    size_t j = 0;
    while (j < maxOut) {
        if (s < -3.0 || s + 2.0 >= (double)n) break;  // window out (i0 >= -3 and i0+2 <= n-1: every index in range)
        const double fs = floor(s);                   // v9.5.0b: a truncating cast
        const long long i0 = (long long)fs;           // bends t negative on the
        const double t = s - fs;                      // carried (-2,0) lookahead
        const float* kn[4];
        for (int q = 0; q < 4; ++q) {
            const long long k = i0 - 1 + q;
            kn[q] = (k < 0) ? L.pktHist[4 + (int)k] : sc + (size_t)k * (size_t)kInCh;
        }
        const double t2 = t * t, t3 = t2 * t;
        const double h00 =  2.0*t3 - 3.0*t2 + 1.0;
        const double h10 =        t3 - 2.0*t2 + t;
        const double h01 = -2.0*t3 + 3.0*t2;
        const double h11 =        t3 -       t2;
        float* o = dst8 + j * (size_t)kInCh;
        for (int c = 0; c < kInCh; ++c) {
            const double p1 = kn[1][c], p2 = kn[2][c];
            const double m1 = (kn[2][c] - kn[0][c]) * 0.5;
            const double m2 = (kn[3][c] - kn[1][c]) * 0.5;
            o[c] = (float)(h00 * p1 + h10 * m1 + h01 * p2 + h11 * m2);
        }
        s += ratio;
        ++j;
    }
    L.pktPhase = s - (double)n;   // carry: next chunk's local space
    if (n >= 4)
        for (int c = 0; c < kInCh; ++c) {
            L.pktHist[0][c] = sc[(n - 4) * kInCh + c];
            L.pktHist[1][c] = sc[(n - 3) * kInCh + c];
            L.pktHist[2][c] = sc[(n - 2) * kInCh + c];
            L.pktHist[3][c] = sc[(n - 1) * kInCh + c];
        }
    return j;
}

static inline void pktRetrack(Leg& L, const float* sc, size_t k) {
    // v9.5.0b: advance the curve's history over k RAW-played frames --
    // the last 4 of (old hist ++ the k chunk frames) become the new
    // hist, phase 0. The next engaged packet's first output is then
    // exactly its sc[0] (h00 = 1 at t = 0): frame-exact, no kink.
    if (k >= 4) {
        for (size_t i = 0; i < 4; ++i)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[i][c] = sc[(k - 4 + i) * (size_t)kInCh + (size_t)c];
    } else {
        for (size_t sh = 0; sh + k < 4; ++sh)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[sh][c] = L.pktHist[sh + k][c];
        for (size_t i = 0; i < k; ++i)
            for (int c = 0; c < kInCh; ++c)
                L.pktHist[4 - k + i][c] = sc[i * (size_t)kInCh + (size_t)c];
    }
    L.pktPhase = 0.0;
    L.pktHaveHist = true;
}

static void bufferSwitchFill(int idx, float* out, size_t frameCount) {
    Leg& L = g_leg[idx];
    // v7.0.0: the STOP GAP. APPLY + RESTART (and STOP) silences the legs
    // BEFORE the devices close: from the moment the engine begins its
    // shutdown the callbacks emit literal silence instead of the stream
    // tail, so a restart never spits the last program audio back out.
    if (g_stopSilence.load(std::memory_order_relaxed)) {
        if (frameCount) memset(out, 0, (size_t)frameCount * L.outCh * sizeof(float));
        return;
    }
    // v8.4.14 THE DEFERRED REOPEN LANDING: a reopened leg's NEW device
    // thread trims its ring HERE, at its first switch -- the discard and
    // the first pop are one instant apart, so the capture cannot refill
    // the vacuum the way it did when the landing ran at reopen time (the
    // field's "second ding raised raw2 to 43"). See landReopenedRing.
    if (L.relandPending) {
        L.relandPending = false;
        landReopenedRing(idx);
    }
    // v7.1.5 START ALIGN: stamp the FIRST switch of this run before the pop
    // counter moves (release store, then the relaxed fetch_add -- the start
    // sequence polls popped and can rely on seeing the stamp). WASAPI: the
    // first callback after Start; KS: the pacing thread's first period write,
    // right after its RUN flip. Either way: when THIS DAC began eating.
    if (L.popped.load(std::memory_order_relaxed) == 0 && g_qpf > 0.0) {
        LARGE_INTEGER fsw;
        QueryPerformanceCounter(&fsw);
        L.firstSwitchUs.store((unsigned long long)((double)fsw.QuadPart * 1e6 / g_qpf),
                              std::memory_order_release);
    }
    L.popped.fetch_add((unsigned long long)frameCount, std::memory_order_relaxed);    // device clock

    // ---- the switch: raw -> master volume -> gates -> mix -> out, INLINE ---
    // The hole default is silence; whatever raw holds lands on top of it.
    // The universal keep-alive sums AFTER this at the device layer (v8.4.5),
    // so even a starved leg keeps its wobble through a gap.
    if (frameCount)
        memset(out, 0, (size_t)frameCount * L.outCh * sizeof(float));
    float* sc = L.scratch.data();
    size_t done = 0;
    // v8.4.20 THE REFERENCE IS LEG1 AGAIN: the master's own DEPTH GUARD
    // (leg1's ring bloat + the mains' own drift) runs first, then the
    // cross-leg servo for the slaves (delay-neutral, bite-only,
    // pad-budgeted). A LATE bite is ARMED here and executed in the loop
    // below, inside a digital-silence window; a PAD comes back as padFr --
    // this switch deliberately pops padFr frames less and holds its last
    // mixed frame across the pad region (up to kDriftCorrectFr frames, the
    // warden pad budget).
    // v8.4.26 THE FLOOR GUARD, EVERY LEG: the servo's +-5 ms dead-band let
    // a slave's margin ride BELOW its device-buffer floor (the field's
    // leg2 raw2 = 0.0 trough -- staticey silence holes whenever the center
    // content started). The per-leg floor guard pads at the floor itself
    // and bites 5 ms over it; the servo still tracks leg1 above the floor.
    // v9.5.0 PACKET MODE: the servo owns each leg's depth CONTINUOUSLY --
    // the warden guards and their pads/bites stand down (padFr = 0; biteDue
    // never arms). off = the v9.4.0 clock discipline, byte for byte.
    const bool pktOn = g_cfg.packetMode;
    size_t padFr = pktOn ? (size_t)0 : masterDepthGuard(L, frameCount);
    if (!pktOn && idx != 0) {
        const size_t servoPad = syncToFirst(idx, L, frameCount);
        if (servoPad > padFr) padFr = servoPad;
    }
    // v9.6.0 THE PACKET-MODE CROSS-LEG STEER: packet mode's slaves never
    // ran syncToFirst (the `!pktOn` gate above) and had NO cross-leg
    // mechanism at all -- each leg held its own delay+anchor+floor, so
    // any period/buffer/start difference between devices was a PERMANENT
    // inter-leg offset only the delay knobs could trim. The steer runs
    // now (self-rate-limited, own token): it bends this leg's servo
    // TARGET toward leg1's boundary through the same PI + slew
    // discipline -- a rate bend, never a skip. leg1 is the reference and
    // never steers (pktSteerFr stays 0 from init/reopen).
    if (pktOn) pktSteerToRef(idx, L);   // v9.6.2: EVERY leg looks (the reference returns inside; audio_clock=leg2 now steers leg1 too)
    // v9.6.0 THE PARK/UNPARK + REOPEN FADES: a mid-run soft park (the
    // yield_default flag) used to keep playing LIVE audio -- the flag was
    // never read here -- and an unpark/reopen cut straight to full level
    // on the freshest post-eviction audio (a content jump). The park now
    // fades the program out over kParkFadeFr and plays zeros while the
    // flag holds (the ring keeps being popped, the boundary stays fresh,
    // the wobble keeps running in sumLegExtras -- the DAC never sees a
    // hole); the unpark and a reopen landing fade IN over
    // kReopenFadeFr. Device-thread state only, one period of edge
    // detection, no atomics needed beyond the flag itself.
    const bool yNow = L.yielded.load(std::memory_order_relaxed);
    if (yNow && !L.wasYieldedFade) L.parkFadeOut = kParkFadeFr;
    if (!yNow && L.wasYieldedFade) L.reopenFadeFr = kReopenFadeFr;   // the unpark edge rides the reopen fade
    L.wasYieldedFade = yNow;
    // v8.4.23 THE MASK-COPY-MASK FAN-OUT: each leg's raw ring IS the private
    // copy; the switch MASKS the popped chunk to the leg's own channels.
    static const unsigned char kLegMask[3][kInCh] = {
        { 1, 1, 0, 1, 0, 0, 0, 0 },   // leg1: ch1 ch2 (+ ch4 LFE, + ch3 fold)
        { 0, 0, 1, 0, 0, 0, 0, 0 },   // leg2: ch3
        { 0, 0, 0, 0, 1, 1, 1, 1 },   // leg3: ch5 ch6 ch7 ch8
    };
    float* rs = L.pktRs.data();   // v9.5.0: the engaged path's 8ch resample buffer
    while (done + padFr < frameCount) {
        const size_t want = frameCount - padFr - done;
        const size_t avail = L.raw.count();
        bool engage = false;
        size_t n;
        if (pktOn) {
            // v9.5.0c servo: measure + trim EVERY packet. err = depth -
            // (delay + anchor + kPktFloorFr) -- the LOOKAHEAD FLOOR, not
            // zero: the engaged span needs 3+ frames beyond its outputs
            // (2 knots ahead + carry), and a zero-centered dead-band let
            // the ring ride where the span starves (a short period = a
            // click every few periods, the last field crackle). The trim
            // bends the playout ratio to hold depth AT the floor -- a
            // sub-0.1% rate change, no discontinuity, no click.
            // v9.5.1 SERVO v2: steer the EMA of the depth, not the raw
            // sample -- VAC delivers loopback audio in ~10 ms bursts, so
            // the raw depth sawtooths +-240 fr and the v9.5.0 servo
            // chased every tooth with a saturated +-4000 ppm ratio
            // wobble at burst rate (the field's "tweeting"). The EMA
            // (~1 s) sees through the bursts; the hysteresis latch keeps
            // a matched clock on the bit-exact bypass while the averaged
            // error sits in the +-8..2 fr band.
            // v9.5.5 SERVO v5 HOLD-AND-SMOOTH. The v9.5.4 F2 servo
            // steered a PER-CHUNK fast EMA whose every sample carried a
            // burst-phase bias (+288..518 fr) that CPU load waves
            // modulate -- the field's persistent headphone wobble even
            // on a converged offset (F2 under load waves in the sim:
            // |dTrim| max 950..1300 ppm, 28-30 audible-class steps per
            // 2.4 min). v5 steers ONLY a once-per-period slow EMA via
            // PI with back-calculation anti-windup, and the APPLIED
            // trim is SLEW-LIMITED: 0.2 ppm/period steady (0.0036
            // cents/s -- below any pitch-motion hearing threshold),
            // 5 ppm/period while far from target (a brief glide). The
            // loop model proved the form stable and exactly convergent
            // (a 150 ppm sink -> trim +150.0, then FROZEN); matched
            // clocks still relax to the bit-exact bypass.
            // ONCE-PER-PERIOD SAMPLING: the EMAs update only on the
            // FIRST chunk of each period -- a fixed burst phase (the
            // per-chunk samples of v9.5.0..9.5.4 caught varying phases;
            // the modulated bias IS the wobble). avail stays live for
            // the span/partial-pop guards below, which read it fresh.
            if (done == 0) {
                if (L.pktDepthEma < 0.0) L.pktDepthEma = (double)avail;
                L.pktDepthEma += L.pktEmaAlpha * ((double)avail - L.pktDepthEma);
                if (L.pktDepthEma2 < 0.0) L.pktDepthEma2 = (double)avail;
                L.pktDepthEma2 += L.pktEmaSlowAlpha * ((double)avail - L.pktDepthEma2);
            }
            // v9.6.0: the setpoint carries the CROSS-LEG STEER (see
            // pktSteerToFirst). The floor is the leg's OWN safety net:
            // steer - floor must keep the target above delay + 64 fr
            // (v9.6.6: kPktFloorFr is the 2 ms lookahead only, so the
            // arithmetic no longer guarantees it alone -- the belt
            // clamp below does, and the anchor's own span-safe clamp
            // keeps anchor >= one period for the slack).
            long long steerFr = (long long)L.pktSteerFr;
            {
                const long long minTgt = (long long)L.delayFrames + 64;
                const long long tgt = (long long)L.delayFrames
                                    + (long long)L.anchorFrames + (long long)kPktFloorFr
                                    + steerFr;
                if (tgt < minTgt) steerFr -= (minTgt - tgt);   // never starve the span
            }
            const long long perr = (long long)(L.pktDepthEma2 + 0.5)
                                 - (long long)L.delayFrames
                                 - (long long)L.anchorFrames - (long long)kPktFloorFr
                                 - steerFr;
            L.pktLastPerr = perr;   // v9.6.2: the steer's settle gate reads this
            if (L.pktSteerReset) {  // v9.6.2: the steer stepped the target -- the PI starts a fresh settle (the sim proved the alternative: the integrator's hangover bends pitch ~1000 ppm for minutes)
                L.pktPiI = 0.0;
                L.pktSteerReset = false;
            }
            long ptrim = 0;
            if      (perr >  kPktEngageFr) L.pktEngagedOn = true;
            else if (perr < -kPktEngageFr) L.pktEngagedOn = true;
            // v9.5.5: relax requires the servo fully spent -- the PI
            // integrator near zero AND the applied trim at zero -- so a
            // converged offset stays engaged (constant trim) and a
            // truly matched clock returns to the bit-exact bypass.
            else if (perr <  kPktRelaxFr && perr > -kPktRelaxFr
                     && L.pktPiI > -1.0 && L.pktPiI < 1.0
                     && L.pktAppliedPpm > -0.5 && L.pktAppliedPpm < 0.5) {
                L.pktEngagedOn = false;
                L.pktPiI = 0.0;
                L.pktAppliedPpm = 0.0;
            }
            if (L.pktEngagedOn) {
                // PI on the slow EMA + back-calculation anti-windup
                const double tgt = kPktPiKp * (double)perr
                                 + kPktPiKi * L.pktPiI;
                const double d = tgt - L.pktAppliedPpm;
                const double R = (d > kPktSlewThr || d < -kPktSlewThr)
                               ? kPktSlewFast : kPktSlewSlow;
                if      (d >  R) L.pktAppliedPpm += R;
                else if (d < -R) L.pktAppliedPpm -= R;
                else             L.pktAppliedPpm = tgt;
                L.pktPiI += (double)perr
                          + kPktAwKb * (L.pktAppliedPpm - tgt);
                if (L.pktPiI >  8000000.0) L.pktPiI =  8000000.0;  // Ki*I <= +-4000 ppm
                if (L.pktPiI < -8000000.0) L.pktPiI = -8000000.0;
                ptrim = (long)(L.pktAppliedPpm + (L.pktAppliedPpm >= 0.0 ? 0.5 : -0.5));
                if (ptrim > kPktMaxPpm)  ptrim = kPktMaxPpm;
                if (ptrim < -kPktMaxPpm) ptrim = -kPktMaxPpm;
                // v9.6.2 THE APPLIED-TRIM CLAMP: the design cap is +-4000 ppm
                // (0.4% -- a 4096-fr cable burst drains in ~21 s), but only
                // the log-line INTEGER was capped; the double that bends the
                // ratio ran unbounded, and a railed setpoint wound the PI to
                // ~10000 ppm of sustained pitch. The clamp lives here, on
                // the applied value itself, with the integrator reined to
                // its ceiling so anti-windup unwinds the moment perr recedes.
                if      (L.pktAppliedPpm >  (double)kPktMaxPpm) L.pktAppliedPpm =  (double)kPktMaxPpm;
                else if (L.pktAppliedPpm < -(double)kPktMaxPpm) L.pktAppliedPpm = -(double)kPktMaxPpm;
                if      (L.pktPiI >  (double)kPktMaxPpm / kPktPiKi) L.pktPiI =  (double)kPktMaxPpm / kPktPiKi;
                else if (L.pktPiI < -(double)kPktMaxPpm / kPktPiKi) L.pktPiI = -(double)kPktMaxPpm / kPktPiKi;
            }
            L.pktTrimPpm = ptrim;
            // v9.5.0b: pktRatio is SOURCE frames per DEVICE frame =
            // 48000/rate x trim (the deviceRate/48000 base was inverted
            // -- a 44.1k leg made MORE device frames than it consumed
            // source; at 48k both bases are 1.0, so only non-48k legs
            // were hit). trim > 0 raises the ratio and DRAINS a full
            // ring -- the sign the servo needs.
            // v9.5.6 THE GLIDE RATIO: the ratio takes the UNROUNDED
            // applied trim (a double slewing <= 0.2 ppm/period) -- the
            // 1-ppm integer stairs (the last pitch quantization, max
            // 5 ppm/packet observed) are gone; the ratio glides exactly.
            // The integer trim stays for the log line and the engage
            // gate (ptrim != 0), which want integers.
            L.pktRatio = ((double)kSampleRate / (double)L.pktRate)
                       * (1.0 + L.pktAppliedPpm * 1e-6);
            engage = (L.pktRate != (unsigned)kSampleRate) || (ptrim != 0);
            if (engage) {
                // v9.5.0c THE EXACT KNOT SPAN: pop exactly the frames
                // the sampler will READ -- the last output's last knot
                // (floor(phase + (want-1)*ratio) + 2), +1 to include it.
                // The old ceil(phase + want*ratio + 2) over-grabbed up
                // to ~ratio frames per packet and DISCARDED them: a
                // ~345 fr/s ring leak at 44.1k that the servo could
                // only answer with a saturated -4000 ppm bend (pitch
                // error) while the ring sawtoothed to dryout (crackle).
                // The exact span discards NOTHING; the carry lands in
                // (ratio-3, ratio-2], inside the 4-knot history, and
                // the window guard admits exactly `want` outputs.
                // v9.5.0c: the span is computed from the phase the
                // SAMPLER will use -- the prime's 4.0, not the stale
                // 0 (the first engaged chunk was 4 short and truncated);
                // the floor is 1, not 4 (a fragmented tail chunk needs
                // as little as 1 frame -- forcing 4 popped more than
                // its outputs consumed and stranded the carry below
                // -3, and the sampler is safe for any n >= 1).
                const double ph0 = L.pktHaveHist ? L.pktPhase : 4.0;
                double need = floor(ph0 + (double)(want - 1) * L.pktRatio) + 3.0;
                size_t take = (size_t)(need + 0.999999);
                if (take < 1) take = 1;
                if (take > (size_t)kScratchFrames) take = (size_t)kScratchFrames;
                // v9.5.0c THE PARTIAL-POP GUARD: a partial pop strands
                // the carry and short-changes the period (the tail is
                // silence = a click). Instead: pop NOTHING this
                // iteration and break -- the callback's remaining frames
                // hold the last mixed frame (the engine's own v8.4.7 pad
                // semantics), and the next period opens with a full
                // ring. One period of held frames is inaudible; a
                // stranded carry repeats.
                // v9.6.6 THE PARTIAL POP, RESTORED UNDER THE TOTAL FLOOR:
                // with latency_ms riding the ring close to the source's
                // own quanta (the field's VAC delivers ~528 fr every
                // ~10.5 ms), the burst-trough regularly sits under one
                // full span, and the all-or-nothing guard above turned
                // EVERY trough into a WHOLE held period (the sim, at a
                // 10 ms target vs 10.5 ms quanta: a full-callback hold
                // every burst). The guard's two stated failures predate
                // the v9.6.6 world: the "stranded carry" is exactly what
                // pktResample's chunk-relative carry handles (the window
                // breaks early, the phase lands n-relative, the next
                // chunk re-tracks through pktHist), and the "silence
                // tail" is the hold path (v9.6.0: the tail repeats the
                // last MIXED frame, never a hole). So: pop min(take,
                // usable) -- the sampler produces what its window allows
                // (produced <= want by construction), the last few
                // outputs of the callback hold the last mixed frame
                // (a 1-3 frame repeat at a callback edge -- the sim:
                // ~50 fr/s at 10 ms, ~1 ms of repeated audio per
                // second), and the delay floor stays TOTAL (the pop
                // never reaches below delayFrames; only a usable depth
                // of ZERO breaks and holds, the old semantics).
                // scripts/sim_target.cpp carries the table.
                {
                    const size_t uFloor = (avail > L.delayFrames)
                                        ? (avail - L.delayFrames) : 0;
                    n = (uFloor < take) ? uFloor : take;
                }
                if (n == 0) break;   // nothing usable above the delay floor: the hold
            } else {
                // v9.5.1 POP FLOOR: the bypass never pops below the
                // delay PREFILL. While the cable renders silence the
                // loopback reader is idle (no callbacks), and the
                // v9.5.0 pump happily ate the prefill chasing the
                // period -- every silent gap collapsed delayN_ms to ~0
                // (the field's "the delayN_ms also doesn't work").
                // Popping stops AT delayFrames; the shortfall plays
                // zeros, the prefill survives, and the first frame of
                // the next burst lands exactly delayMs late -- the
                // knob's promise, held through idle.
                const size_t floor = L.delayFrames;
                const size_t usable = (avail > floor) ? (avail - floor) : 0;
                const size_t take = (want < (size_t)kScratchFrames) ? want
                                 : (size_t)kScratchFrames;
                n = (usable < take) ? usable : take;
                L.pktBypass++;
            }
        } else {
            // v9.5.1: the same POP FLOOR on the v9.4.0 discipline --
            // the delay prefill is never eaten, in either mode.
            const size_t floor = L.delayFrames;
            const size_t usable = (avail > floor) ? (avail - floor) : 0;
            const size_t take = (want < (size_t)kScratchFrames) ? want
                             : (size_t)kScratchFrames;
            n = (usable < take) ? usable : take;
        }
        if (n == 0) break;
        L.raw.pop(sc, n);
        // v8.4.25 THE PROOF METER: the peak |ch3| of the RAW capture,
        // measured before volume and before the mask -- the level the cable
        // actually carries, untouched by anything twinspeak does to it.
        if (idx == 0) {
            float pk = g_ch3InPeak.load(std::memory_order_relaxed);
            for (size_t i = 0; i < n; ++i) {
                const float a = fabsf(sc[i * kInCh + 2]);
                if (a > pk) pk = a;
            }
            g_ch3InPeak.store(pk, std::memory_order_relaxed);
        }
        // v3.8 VOLUME FOLLOW: one master gain -- the cable input's own
        // endpoint volume -- applied to the raw 8ch block BEFORE the
        // per-leg mix. Every leg tracks the same knob; the ini gains
        // still stack on it. v9.5.1: the v9.4.0 loopback skip is
        // REVERTED -- the field proved VAC's loopback tap is PRE-volume
        // (muting the cable input left the speakers playing), so the
        // multiply AND the mute apply in output-as-source exactly like
        // capture mode: one knob, every leg, mute included.
        {
            const float vg = g_volMuted.load(std::memory_order_relaxed) ? 0.0f
                           : g_vol.load(std::memory_order_relaxed);
            if (vg != 1.0f) {
                const size_t tot = n * (size_t)kInCh;
                for (size_t s2 = 0; s2 < tot; ++s2) sc[s2] *= vg;
            }
        }
        // THE FIRST MASK: zero every channel outside this leg's own set.
        {
            const unsigned char* mk = kLegMask[idx];
            for (size_t i = 0; i < n; ++i)
                for (int c = 0; c < kInCh; ++c) {
                    unsigned char keep = mk[c];
                    // v8.4.26 THE FOLD CHANNELS (leg1's mask opens for the
                    // folds); v9.1.0: the SURROUND slots open for leg1 in
                    // both cases; the REAR slots only on an empty leg3.
                    if (idx == 0 && c == 2 && g_centerFold) keep = 1;
                    if (idx == 0 && (c == 4 || c == 5)) keep = 1;
                    if (idx == 0 && g_rearFold && (c == 6 || c == 7)) keep = 1;
                    if (idx == g_lfeFoldLeg && c == 3) keep = 1;
                    if (!keep) sc[i * kInCh + c] = 0.0f;
                }
        }
        // v9.5.0b BYPASS RE-TRACK: a bypass packet plays all n frames
        // raw, so the curve's continuation point is exactly the next
        // chunk's frame 0, with the last 4 played frames as history.
        // Re-tracking on EVERY raw chunk makes the next engaged packet
        // frame-exact -- its first output is exactly sc[0]: no skip,
        // no repeat, no fade.
        if (pktOn && !engage && n >= 1) pktRetrack(L, sc, n);
        // v9.5.0: the engaged path resamples the masked chunk (the mask
        // commutes with the per-channel interpolator); the bypass path is
        // the v9.4.0 mix, bit for bit. produced = frames written to dst.
        float* dst = out + done * L.outCh;
        const float* mixSrc = sc;
        size_t produced = n;
        bool skipMix = (L.zeroFast && bitZero8(sc, n));
        size_t rawK = 0;   // v9.5.0b: frames this chunk plays RAW (re-track)
        if (pktOn && engage && n >= 4) {
            const size_t cap = (want < (size_t)kScratchFrames) ? want : (size_t)kScratchFrames;
            const size_t j = pktResample(L, sc, n, rs, cap);
            if (j > 0) {
                produced = j;
                mixSrc = rs;
                skipMix = (L.zeroFast && bitZero8(rs, j));
                L.pktEngaged++;
            } else {
                // v9.5.0b: the window guard refused at entry (the 4-knot
                // carry invariant makes this unreachable in steady
                // state). Play k = min(n, want) frames RAW and re-track
                // by exactly k: no reset, no 3-frame skip, and produced
                // never exceeds want (the old fallback played all n --
                // up to ~215 frames into 192 slots, PAST the end of the
                // callback buffer: heap corruption on the audio thread).
                L.pktBypass++;
                rawK = (n < want) ? n : want;
            }
        } else if (pktOn && engage) {
            // v9.5.0b: engaged but TOO THIN to interpolate (n < 4): the
            // same re-track -- play min(n, want) raw, advance the curve
            // by exactly what played (the old code left the carry stale,
            // pointing into frames that were about to be discarded).
            L.pktBypass++;
            rawK = (n < want) ? n : want;
        }
        if (rawK) {
            produced = rawK;
            skipMix = (L.zeroFast && bitZero8(sc, rawK));
            pktRetrack(L, sc, rawK);
        }
        // v9.6.0 THE PARK FADE-OUT: while the yield_default soft park
        // holds, the program fades to zero over kParkFadeFr and stays
        // there -- the DAC keeps its stream and its wobble (the flag is
        // the park; the fade is the courtesy). The pop loop keeps
        // running (the boundary stays fresh for the unpark); only the
        // mixed output is scaled. Applied AFTER the mix so the EQ/combs
        // keep their state warm through the park.
        if (L.parkFadeOut) {
            const size_t nfade = (L.parkFadeOut < produced) ? L.parkFadeOut : produced;
            for (size_t i = 0; i < nfade; ++i) {
                const float g = (float)(L.parkFadeOut - i) / (float)kParkFadeFr;
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] *= g;
            }
            for (size_t i = nfade; i < produced; ++i) {
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] = 0.0f;
            }
            L.parkFadeOut = (L.parkFadeOut > produced) ? (L.parkFadeOut - produced) : 0;
        }
        // v9.6.0 THE REOPEN FADE-IN: the first kReopenFadeFr frames after
        // a reopen landing (or an unpark edge, above) ramp in from
        // silence -- the hard cut at the gap (DAC wake, landing discard)
        // never steps. Scales the mixed chunk in place; the fade state
        // survives across chunks (a 5 ms fade spans a 16 ms period's
        // tail and the next period's head).
        if (L.reopenFadeFr) {
            const size_t nfade = (L.reopenFadeFr < produced) ? L.reopenFadeFr : produced;
            for (size_t i = 0; i < nfade; ++i) {
                const float g = 1.0f - (float)L.reopenFadeFr / (float)kReopenFadeFr
                              + (float)i / (float)kReopenFadeFr;
                float* o = dst + i * L.outCh;
                for (int c = 0; c < L.outCh; ++c) o[c] *= g;
            }
            L.reopenFadeFr = (L.reopenFadeFr > produced) ? (L.reopenFadeFr - produced) : 0;
        }
        // v6.6.9: silence compression -- a bit-zero masked chunk needs no mix.
        if (skipMix) {
            if (idx == 1) centerEqFlushZ();
            if (idx == 0) { surroundBassFlushZ(); rearCombFlushZ(); centerVirtualFlushZ(); }   // v8.5.1/v9.1.0/v9.1.1: the fold's filters start clean after a skipped block
        } else {
            mixBlock(idx, mixSrc, dst, produced);   // v6.5: the bulk mix, inline now
        }
        // v9.5.9: the sync tick is RETIRED -- the test plays a real WAV
        // through the system mixer now (one graph, one latency for every
        // device); nothing is injected inside the engine anymore.
        // v6.4: advance the play boundary by the REAL frames just played.
        // v9.5.0: the ring popped n SOURCE frames; the engaged path's
        // produced DEVICE frames map onto exactly those n source frames.
        {
            size_t real = n;
            if (L.prefillRemaining) {
                const size_t p = real < L.prefillRemaining ? real : L.prefillRemaining;
                L.prefillRemaining -= p;
                real -= p;
            }
        if (real)
            L.raw.seqTailAdvance(L.raw.seqTail.load(std::memory_order_relaxed) + real);
        }
        // v9.6.2 THE BOUNDARY PUBLISH: after this switch's accounting is
        // final, hand the cross-leg readers the pop boundary (seqTail +
        // the delay prefill it carries) and the QPC instant. The reader
        // derives the leg's bite quantization from the timestamp (how
        // far into its current bite the DAC has played), so BOTH legs'
        // boundaries can be read at their own last bite -- the lattice
        // subtracts out and the difference is the true inter-leg offset.
        // Pads, holds and bites are deliberately content here -- they ARE
        // delay this leg chose or spent, and the reader's dead-band
        // (1/3 ms) ignores their per-look scale. 64-bit seqlock, single
        // writer (this thread).
        if (g_qpf > 0.0) {
            LARGE_INTEGER ppc;
            QueryPerformanceCounter(&ppc);
            const unsigned long long nowUs =
                (unsigned long long)((double)ppc.QuadPart * 1e6 / g_qpf);
            const unsigned long long seq =
                L.raw.seqTail.load(std::memory_order_relaxed) + L.delayFrames;
            L.ppSeqLockA.store(L.ppSeqLockA.load(std::memory_order_relaxed) + 1ull,
                               std::memory_order_relaxed);   // odd: write begins
            std::atomic_thread_fence(std::memory_order_release);
            L.ppSeqA.store(seq, std::memory_order_relaxed);
            L.ppUsA.store(nowUs, std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_release);
            L.ppSeqLockA.store(L.ppSeqLockA.load(std::memory_order_relaxed) + 1ull,
                               std::memory_order_relaxed);   // even: stable again
        }
        // v8.4.21 QUIET-WINDOW DRIFT CORRECTION (dormant in packet mode --
        // the guards never arm a bite; kept whole for packet_mode = off).
        if (L.biteDue) {
            // v9.6.0 THE BITE'S VERDICT WINDOW: the old quiet test read the
            // chunk JUST PLAYED (bitZero8(sc, n)) but the drop consumes the
            // OLDEST frames -- the ones about to play NEXT. A burst starting
            // right after a silent chunk skipped 5 ms of program (a click).
            // The verdict now tests the frames the drop will actually eat
            // (Ring::peekZero). The forced valve is unchanged.
            const bool dropQuiet = (L.biteDue <= L.raw.count()) && L.raw.peekZero(L.biteDue);
            if (dropQuiet || L.biteForced) {
                const size_t drop = L.biteDue;
                L.raw.discardOldest(drop);
                L.biteDue = 0;
                L.biteForced = false;
                L.syncDrops++;
                L.wardenDrops++;
                L.depthDrops += drop;
                const unsigned long long dbn = GetTickCount64();
                if (dbn - L.lastSyncLogMs >= 10000) {
                    L.lastSyncLogMs = dbn;
                    rtlog("[twinspeak] drift out%d    : %llu fr of drift dropped inside a silent window\n"
                         "                            (%llu total; a skip inside digital silence cannot click)\n",
                         idx + 1, (unsigned long long)drop, (unsigned long long)L.syncDrops);
                }
            }
        }
        done += produced;
    }
    const size_t padApplied = (padFr && done + padFr >= frameCount) ? padFr : 0;
    if (padApplied) {
        const float* holdSrc = out + (frameCount - padApplied - 1) * L.outCh;
        for (size_t i = 0; i < padApplied; ++i)
            memcpy(out + (frameCount - padApplied + i) * L.outCh, holdSrc,
                   L.outCh * sizeof(float));
        L.syncPads++;
        if (L.padBudget >= padApplied) L.padBudget -= padApplied;   // v8.4.19: the pad budget spends as it lands
        else                           L.padBudget = 0;
        const unsigned long long nowMs = GetTickCount64();
        if (nowMs - L.lastSyncLogMs >= 10000) {
            L.lastSyncLogMs = nowMs;
            rtlog("[twinspeak] sync out%d     : running early vs out1 -- padded %d frames (%llu total; the warden\n"
                 "                            bite, %d fr / %u ms max, a held sample, never a hole)\n",
                 idx + 1, kDriftCorrectFr, (unsigned long long)L.syncPads, kDriftCorrectFr, kDriftIntervalMs);
        }
    }
    // v9.6.0 THE HOLD FILL (the starvation hole fix): a packet-mode break
    // (avail < take, or the engaged path's delay-floor guard) left the
    // period's tail as hard SILENCE -- the comments promised "the
    // callback's remaining frames hold the last mixed frame" but no such
    // code existed; the tail was a hole, a click, exactly when the ring
    // was driest (burst troughs, post-reopen, capture hiccups). The tail
    // now repeats the last mixed frame -- the v8.4.7 pad semantics, made
    // real: a mid-period break holds THIS period's last mixed frame; a
    // whole-period break holds the PREVIOUS period's tail (L.lastOut --
    // one frame saved per period, updated only on a fully mixed period,
    // so a held frame is never a stale pre-gap sample). Two carve-outs:
    // the IDLE case (the pop floor parked on its delay prefill, capture
    // heartbeat stale -- idle is not starvation, silence is correct and
    // the held frame would drone) and the first period ever (no frame
    // held yet -- silence, as before).
    if (pktOn && done + padApplied < frameCount) {
        const unsigned long long hb = g_hbCap.load(std::memory_order_relaxed);
        const bool flowing = hb && (GetTickCount64() - hb) <= 250;
        if (flowing && done + padApplied > 0) {
            const float* holdSrc = out + (done + padApplied - 1) * L.outCh;
            for (size_t i = done + padApplied; i < frameCount; ++i)
                memcpy(out + i * L.outCh, holdSrc, L.outCh * sizeof(float));
            L.holdFills++;
        } else if (flowing && L.holdValid) {
            // a whole-period shortfall: hold the previous period's saved tail
            for (size_t i = 0; i < frameCount; ++i)
                memcpy(out + i * L.outCh, L.lastOut, L.outCh * sizeof(float));
            L.holdFills += frameCount;
        }
    }
    // v9.6.0: save this period's tail for the next whole-period hold --
    // only when the period was (at least partly) mixed, never from a
    // period that was itself a hold (a held frame must never become the
    // new reference; one drone period maximum, then silence if the ring
    // stays dry -- the honest starvation signal).
    if (pktOn && done > 0) {
        const float* src = out + (done - 1) * L.outCh;
        for (int c = 0; c < L.outCh; ++c) L.lastOut[c] = src[c];
        L.holdValid = true;
    }
    // v8.1.0 SHORTFALL RULE: the hole plays silence, counted -- never a
    // restart, never an escalation. (v8.4.7: the sync pad's frame is not a
    // hole -- it repeated, above; only real holes count.)
    // v9.5.1 IDLE GATE: a silent cable (loopback idle, no callbacks) is
    // NOT a starved source -- the delay prefill legitimately floors the
    // pops through the gap. 'short' counts only while audio FLOWS (the
    // capture heartbeat is fresh); the idle case is the pop floor doing
    // its job, not a fault. (The v9.5.0 line read "+250/250/0/0" on
    // every silent cable -- a phantom the field rightly distrusted.)
    if (done + padApplied < frameCount) {
        const unsigned long long hb = g_hbCap.load(std::memory_order_relaxed);
        const bool flowing = hb && (GetTickCount64() - hb) <= 250;
        if (flowing) L.und.fetch_add(1);
    }
    // v9.5.9: the ride-through and the idle-timeline ledger are RETIRED
    // with the injection tick (their only consumer). The pop loop's own
    // advance (seqTailAdvance by really-played source frames) is the
    // base behavior and stands untouched -- the ledger is the capture
    // side's again, exactly as in the field-built v9.5.6.
    // v8.4.23: THE ABSOLUTE LANE GATE and the device-layer lane verdicts
    // are RETIRED with the mask-copy-mask fan-out -- a masked leg can only
    // ever play its own channels, so there is nothing left to gate, and
    // the 'center gate' / 'rear L gate' / 'side R gate' chatter is gone
    // with the machinery that mistook complex game noise for silence.
    // v9.0.1: the lastBlock save is RETIRED too -- its only consumer was
    // the KS lapse guard's re-prime, gone with the backend. One memcpy +
    // bookkeeping per switch removed from the hot path.

    // v6.4 lag display: the age of the newest played frame, in cable time.
    // Pure display -- the drift metric is the seqTail difference and needs
    // no clock at all.
    if (g_qpf > 0.0) {
        const unsigned long long st = L.raw.seqTail.load(std::memory_order_relaxed);
        if (st) {
            LARGE_INTEGER c;
            QueryPerformanceCounter(&c);
            const double nowUs = (double)(c.QuadPart - g_qpcBoot.QuadPart) * 1e6 / g_qpf;
            const double capUs = (double)st * 1e6 / (double)kSampleRate;
            L.lagMs.store((nowUs - capUs) / 1000.0, std::memory_order_relaxed);
        }
    }
}

// v8.4.5: the device-layer extras -- the UNIVERSAL keep-alive tone on
// every leg, plus leg2's chime -- as their own function so the device
// callbacks all sum them exactly alike.
static void sumLegExtras(int idx, float* out, ma_uint32 frameCount) {
    // v8.4.5 THE UNIVERSAL KEEP-ALIVE: 20 Hz @ 0.1% rides EVERY leg, every
    // block -- through the lane gates (a gated block is PROGRAM silence,
    // never device silence) and through the stop gap (bridging gaps is the
    // wobble's whole job). Phase is PER LEG: each device thread owns its
    // own index into the shared read-only table, no atomics. leg1 (the 6ch
    // stream) carries it on FL/FR only -- the FC/LFE/rear slots stay
    // driven silence, the upmixer-exclusion contract.
    // v9.1.7 THE CHIME PLAYS ON THE MAINS: leg1's device layer, both L+R,
    // not volume-followed (the v6.2 out2 contract, moved to out1). The
    // v9.1.6 ch3 ride depended on the center routing and the virtual
    // center's shaping ate the 134 ms blip on an empty leg2 -- a UI cue
    // must always sound, and the mains always do. Only idx==0 loads
    // g_chimeSel, so g_chimeIdx keeps its single owner (leg1's thread).
    // v9.1.8 THE BOOT CHIME WAITS 400 MS OF SERVICE: the boot arm fires
    // HERE, from leg1's own thread, once it has served kChimeBootFr frames
    // of real callbacks -- the first ~134 ms after open vanish into the
    // device-open window (exclusive negotiation, yield, the USB amp
    // waking) before the DAC produces sound, and a boot-time arm was
    // consumed by exactly that void. A yielded leg serves nothing: the
    // wait starts when the stream actually runs.
    if (idx == 0 && g_chimeBootWait.load(std::memory_order_acquire)) {
        g_chimeBootServed += frameCount;
        if (g_chimeBootServed >= kChimeBootFr) {
            g_chimeBootWait.store(false, std::memory_order_release);
            armChime(true);   // the device has WORKED for 400 ms -- now the cue
        }
    }
    int chSel = (idx == 0) ? g_chimeSel.load(std::memory_order_acquire) : -1;
    const int och = 2;                          // v8.4.23: every leg is stereo L+R (the second mask)
    // v6.5: with no chime armed the tone is summed in wrap-free RUNS over
    // the table -- same sample sequence and clamps, bit-exact
    // (harness-proven).
    if (chSel < 0) {
        const unsigned len = g_kaLen;
        unsigned ka = g_kaIdxLeg[idx];
        ma_uint32 done = 0;
        while (done < frameCount) {
            const ma_uint32 run = (frameCount - done) < (ma_uint32)(len - ka)
                                ? (frameCount - done) : (ma_uint32)(len - ka);
            for (ma_uint32 i = 0; i < run; ++i, ++ka) {
                const float s = g_kaTable[ka];
                float l = out[(done + i) * och + 0] + s;
                float r = out[(done + i) * och + 1] + s;
                // v9.6.0 THE SOFT KNEE: the hard +-1.0 clamp flat-topped
                // every over-full-scale sum (leg1's mix sums up to six
                // terms per slot -- hot 5.1 crossed it routinely). The
                // knee is bit-exact below 0.95 and C1-continuous above.
                l = softKnee(l);
                r = softKnee(r);
                out[(done + i) * och + 0] = l;
                out[(done + i) * och + 1] = r;
            }
            done += run;
            if (ka >= len) ka -= len;
        }
        g_kaIdxLeg[idx] = ka;
        return;
    }
    for (ma_uint32 i = 0; i < frameCount; ++i) {
        float l = out[i * och + 0];
        float r = out[i * och + 1];
        const float s = g_kaTable[g_kaIdxLeg[idx]];   // the wobble rides every leg, chime or not
        if (++g_kaIdxLeg[idx] >= g_kaLen) g_kaIdxLeg[idx] = 0;
        l += s;
        r += s;
        if (chSel >= 0) {
            const unsigned ci = g_chimeIdx.fetch_add(1, std::memory_order_relaxed);
            if (ci < g_chimeBuf.size()) {
                const float c = g_chimeBuf[ci];
                l += c;
                r += c;
            } else {
                g_chimeSel.store(-1, std::memory_order_release);
                chSel = -1;
            }
        }
        // v9.6.0: the soft knee (see the run path above)
        l = softKnee(l);
        r = softKnee(r);
        out[i * och + 0] = l;
        out[i * och + 1] = r;
    }
}

static void playCore(int idx, float* out, ma_uint32 frameCount) {
    boostDeviceThreadCore(1 + idx);   // v9.2.0: MMCSS + one core per leg (LP 2..5)
    // v7.9.0: DEVICE-SWITCH LATENESS METER -- the ground truth the ring
    // cannot see. The event fires with one period still to play, so a
    // service interval beyond period + 1 ms means this thread was scheduled
    // late and the DAC is into its buffer margin; beyond 2 periods it has
    // already crossed into stale audio (device-side static). Logged
    // rate-limited; counted for the record.
    {
        Leg& L = g_leg[idx];
        LARGE_INTEGER qn;
        QueryPerformanceCounter(&qn);
        if (g_qpf > 0.0 && L.haveSwQpc) {
            const double periodMs = (double)frameCount * 1000.0 / (double)kSampleRate;
            const double gapMs    = (double)(qn.QuadPart - L.lastSwQpc.QuadPart) * 1000.0 / g_qpf;
            if (gapMs > periodMs + 1.0) {
                L.lateSwitches.fetch_add(1, std::memory_order_relaxed);
                const unsigned long long nowMs = GetTickCount64();
                if (nowMs - L.lastLateLogMs >= 10000) {
                    L.lastLateLogMs = nowMs;
                    // v9.6.0: rtlog, not tlog -- this fires EXACTLY when the
                    // thread is already late; a CS + vfprintf + fflush here
                    // stretched a small glitch into a long one (the ring is
                    // lock-free; the health thread drains it off-deadline).
                    rtlog("[twinspeak] leg%d device    : switch served %.2f ms after the previous one (%.2f ms period)\n"
                         "                            -- %.2f ms of device-buffer margin left%s (%llu late switch(es) since boot)\n",
                         idx + 1, gapMs, periodMs, 2.0 * periodMs - gapMs,
                         gapMs > 2.0 * periodMs
                             ? " -- the DAC crossed into stale audio"
                             : "",
                         (unsigned long long)L.lateSwitches.load(std::memory_order_relaxed));
                }
            }
        }
        L.lastSwQpc = qn;
        L.haveSwQpc = true;
    }
    hbOut(idx);   // v3.8 watchdog heartbeat
    bufferSwitchFill(idx, out, (size_t)frameCount);
}

static void playCallback1(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(0, (float*)pOutput, frameCount);
    sumLegExtras(0, (float*)pOutput, frameCount);   // v8.4.5: the universal wobble, stop gap included
}

static void playCallback2(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(1, (float*)pOutput, frameCount);
    sumLegExtras(1, (float*)pOutput, frameCount);   // v8.4.5: the wobble + the chime, through the stop gap
}
// v8.4.0: the rear legs -- 2ch switches. v8.4.5: they sum the universal
// keep-alive like every leg (no chime -- that stays out2's own test).
static void playCallback3(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(2, (float*)pOutput, frameCount);
    sumLegExtras(2, (float*)pOutput, frameCount);
}
static void playCallback4(ma_device*, void* pOutput, const void*, ma_uint32 frameCount) {
    playCore(3, (float*)pOutput, frameCount);
    sumLegExtras(3, (float*)pOutput, frameCount);
}

// ------------------------------------------- v6.5.18 center dialogue EQ ----
// RBJ peaking biquad on the center channel, out2 only. One filter serves
// both out2 channels (the mixer writes the SAME center value to L and R, so
// filter once before the fan-out). Coefficients computed ONCE at startup;
// transposed DF2 -- no division in the hot loop. Touched only by the leg2
// pump thread (both pump loops live in pumpThread, no locking).
struct CenterEq {
    bool    on     = false;
    float   f0     = 0.0f;   // clamped values, for the banner
    float   gainDb = 0.0f;
    float   q      = 0.0f;
    float   b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float   z1 = 0.0f, z2 = 0.0f;          // transposed DF2 state
};
static CenterEq g_ceq;

// v8.1.0: the stripped switch calls this when a bit-zero block skips the
// mix -- the center EQ's filter state must not carry across silence.
static void centerEqFlushZ()
{
    if (g_ceq.on) { g_ceq.z1 = 0.0f; g_ceq.z2 = 0.0f; }
    // v9.6.0: the psychoacoustic LFE chain rides the same silence contract
    lfePsyFlushZ(1);
}

static void centerEqInit() {
    g_ceq.on = g_cfg.centerEq;
    if (!g_ceq.on) return;
    // clamp to sane bands so a typo in the ini cannot nuke the coefficients
    const float f0  = g_cfg.centerEqFreq < 20.0f    ? 20.0f
                    : g_cfg.centerEqFreq > 20000.0f ? 20000.0f
                    : g_cfg.centerEqFreq;
    const float gdb = g_cfg.centerEqGain < -12.0f   ? -12.0f
                    : g_cfg.centerEqGain > 12.0f    ? 12.0f
                    : g_cfg.centerEqGain;
    const float qv  = g_cfg.centerEqQ < 0.1f        ? 0.1f
                    : g_cfg.centerEqQ > 10.0f       ? 10.0f
                    : g_cfg.centerEqQ;
    // RBJ audio-EQ-cookbook peaking section
    const double A     = pow(10.0, (double)gdb / 40.0);
    const double w0    = kTwoPi * (double)f0 / (double)kSampleRate;
    const double alpha = sin(w0) / (2.0 * (double)qv);
    const double b0 = 1.0 + alpha * A, b1 = -2.0 * cos(w0), b2 = 1.0 - alpha * A;
    const double a0 = 1.0 + alpha / A, a1 = -2.0 * cos(w0), a2 = 1.0 - alpha / A;
    g_ceq.f0 = f0; g_ceq.gainDb = gdb; g_ceq.q = qv;
    g_ceq.b0 = (float)(b0 / a0); g_ceq.b1 = (float)(b1 / a0);
    g_ceq.b2 = (float)(b2 / a0); g_ceq.a1 = (float)(a1 / a0);
    g_ceq.a2 = (float)(a2 / a0);
    g_ceq.z1 = g_ceq.z2 = 0.0f;
}

// ------------------------ v9.6.0 THE PSYCHOACOUSTIC LFE CHAIN ----------------
// Field-directed (the Equalizer APO recipe, hardcoded): the 3-inch-driver
// safety net + the missing-fundamental trick, in-engine, always on, on
// EVERY ch4 (LFE) fold term -- leg1's built-in fold AND leg4's fold to
// leg2/leg3. The chain, in order:
//   HP  42 Hz Q 0.707  x2  (cascaded = 24 dB/oct -- the 30-40 Hz content
//                           that makes a small driver flap and distort
//                           never reaches it)
//   PK  60 Hz Q 1.4  +3.0 dB  \ the BRAIN HACK: the 1st and 2nd harmonics
//   PK  90 Hz Q 1.4  +2.0 dB  / boosted so the brain reconstructs the
//                              30-40 Hz fundamental the HP removed
//   PK 125 Hz Q 2.0  -2.0 dB   the MUD SCOOP: the cabinet resonance
// Five RBJ biquads, transposed DF2 (the center EQ's exact op structure),
// coefficients computed ONCE at startup. ONE state chain, shared by every
// fold site: only one thread mixes a given leg at a time, and leg1/leg2/
// leg3 each have their OWN Leg-scoped state? No -- the folds are per-leg
// threads, so the state is PER LEG (three chains, indexed by leg; the
// zeroFast skip contract flushes each chain on its own leg's silence).
// The silence contract (the center EQ's): an all-zero LFE lane RESETS
// its chain instead of feeding it (a biquad fed zeros still rings; a
// silent lane must contribute exactly zero).
struct LfePsyChain {
    float z1 = 0.0f, z2 = 0.0f;
};
struct LfePsy {
    // per-stage coefficients (b0,b1,b2,a1,a2) and per-leg state pairs
    float b0[5] = {1,1,1,1,1}, b1[5] = {0,0,0,0,0}, b2[5] = {0,0,0,0,0};
    float a1[5] = {0,0,0,0,0}, a2[5] = {0,0,0,0,0};
    LfePsyChain st[3];   // legs 1,2,3 (leg1's fold, leg4-to-leg2, leg4-to-leg3)
};
static LfePsy g_lfe;
// the chain's spec, one place: stage, type (true = HP), f0, Q, gain dB
static void lfePsyInit() {
    struct Spec { bool hp; double f, q, g; };
    static const Spec spec[5] = {
        { true,  42.0, 0.707, 0.0 },
        { true,  42.0, 0.707, 0.0 },
        { false, 60.0, 1.4,  +3.0 },
        { false, 90.0, 1.4,  +2.0 },
        { false,125.0, 2.0,  -2.0 },
    };
    for (int s = 0; s < 5; ++s) {
        const double A     = pow(10.0, spec[s].g / 40.0);
        const double w0    = kTwoPi * spec[s].f / (double)kSampleRate;
        const double alpha = sin(w0) / (2.0 * spec[s].q);
        double b0, b1, b2, a0, a1, a2;
        if (spec[s].hp) {
            b0 = (1.0 + cos(w0)) / 2.0;  b1 = -(1.0 + cos(w0));  b2 = (1.0 + cos(w0)) / 2.0;
            a0 =  1.0 + alpha;           a1 = -2.0 * cos(w0);    a2 =  1.0 - alpha;
        } else {
            b0 =  1.0 + alpha * A;       b1 = -2.0 * cos(w0);    b2 =  1.0 - alpha * A;
            a0 =  1.0 + alpha / A;       a1 = -2.0 * cos(w0);    a2 =  1.0 - alpha / A;
        }
        g_lfe.b0[s] = (float)(b0 / a0); g_lfe.b1[s] = (float)(b1 / a0);
        g_lfe.b2[s] = (float)(b2 / a0); g_lfe.a1[s] = (float)(a1 / a0);
        g_lfe.a2[s] = (float)(a2 / a0);
    }
    for (int l = 0; l < 3; ++l) { g_lfe.st[l].z1 = 0.0f; g_lfe.st[l].z2 = 0.0f; }
}
// one sample through the five stages (transposed DF2 per stage, chained)
static inline float lfePsyRun(const int leg, const float x) {
    float y = x;
    LfePsyChain& c = g_lfe.st[leg];
    for (int s = 0; s < 5; ++s) {
        const float t = g_lfe.b0[s] * y + c.z1;
        c.z1 = g_lfe.b1[s] * y - g_lfe.a1[s] * t + c.z2;
        c.z2 = g_lfe.b2[s] * y - g_lfe.a2[s] * t;
        y = t;
    }
    return y;
}
static inline void lfePsyFlushZ(const int leg) {
    g_lfe.st[leg].z1 = 0.0f;
    g_lfe.st[leg].z2 = 0.0f;
}

// ------------------------------ v8.5.1 surround bass restore (the hollow) ----
// RBJ peaking biquad on the cable's SURROUND channels (ch5 SL / ch6 SR), taken
// from their ORIGINAL pre-trick samples, riding leg1's wide fold ONLY. The
// v8.4.26/27 fold is the matrix-encoding phase trick -- each surround feeds
// its own side in-phase and the opposite side INVERTED at half gain -- and
// the inverted copy partially CANCELS the surround's own bass at the seat
// (bass is omnidirectional and the polarity survives the air path at 200 Hz,
// so the two speakers sum coherently to ~0.5x -- a ~6 dB dip in the
// surround's low band: THE HOLLOW the field reported). The boost reinforces
// the surround's low band FIRST, so the cancellation starts from a fuller
// signal while the matrix ratios themselves stay untouched (the same filter
// feeds both fold paths, own side and cross). ONE filter, TWO state pairs --
// the surrounds are independent channels. Coefficients computed ONCE at
// startup; transposed DF2 -- no division in the hot loop. Touched only by
// leg1's switch thread (the fold and leg3's native mix are mutually
// exclusive -- g_rearFold == g_leg[2].disabled -- so a block is never
// double-processed).
struct SurroundBassEq {
    bool    on     = false;
    float   f0     = 0.0f;   // clamped values, for the banner
    float   gainDb = 0.0f;
    float   q      = 0.0f;
    float   b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float   z1L = 0.0f, z2L = 0.0f;          // transposed DF2 state, ch5 (SL)
    float   z1R = 0.0f, z2R = 0.0f;          // transposed DF2 state, ch6 (SR)
};
static SurroundBassEq g_sbeq;

// The center EQ's silence contract, extended to the fold: a skipped
// (bit-zero) block must not leave ringing state behind -- the next fold
// starts clean.
static void surroundBassFlushZ()
{
    if (g_sbeq.on) {
        g_sbeq.z1L = 0.0f; g_sbeq.z2L = 0.0f;
        g_sbeq.z1R = 0.0f; g_sbeq.z2R = 0.0f;
    }
    // v9.6.0: the psychoacoustic LFE chain rides the same silence contract
    lfePsyFlushZ(0);
}

// One sample through the peaking section (transposed DF2, the center EQ's
// exact op structure: multiply + add, never FMA). Inlined into the fold loops.
static inline float sbPeak(const float x, float& z1, float& z2)
{
    const float y = g_sbeq.b0 * x + z1;
    z1 = g_sbeq.b1 * x - g_sbeq.a1 * y + z2;
    z2 = g_sbeq.b2 * x - g_sbeq.a2 * y;
    return y;
}

static void surroundBassInit() {
    g_sbeq.on = g_cfg.surroundBass;
    if (!g_sbeq.on) return;
    // clamp to sane bands so a typo in the ini cannot nuke the coefficients
    const float f0  = g_cfg.surroundBassFreq < 20.0f    ? 20.0f
                    : g_cfg.surroundBassFreq > 20000.0f ? 20000.0f
                    : g_cfg.surroundBassFreq;
    const float gdb = g_cfg.surroundBassGain < -12.0f   ? -12.0f
                    : g_cfg.surroundBassGain > 12.0f    ? 12.0f
                    : g_cfg.surroundBassGain;
    const float qv  = g_cfg.surroundBassQ < 0.1f        ? 0.1f
                    : g_cfg.surroundBassQ > 10.0f       ? 10.0f
                    : g_cfg.surroundBassQ;
    // RBJ audio-EQ-cookbook peaking section
    const double A     = pow(10.0, (double)gdb / 40.0);
    const double w0    = kTwoPi * (double)f0 / (double)kSampleRate;
    const double alpha = sin(w0) / (2.0 * (double)qv);
    const double b0 = 1.0 + alpha * A, b1 = -2.0 * cos(w0), b2 = 1.0 - alpha * A;
    const double a0 = 1.0 + alpha / A, a1 = -2.0 * cos(w0), a2 = 1.0 - alpha / A;
    g_sbeq.f0 = f0; g_sbeq.gainDb = gdb; g_sbeq.q = qv;
    g_sbeq.b0 = (float)(b0 / a0); g_sbeq.b1 = (float)(b1 / a0);
    g_sbeq.b2 = (float)(b2 / a0); g_sbeq.a1 = (float)(a1 / a0);
    g_sbeq.a2 = (float)(a2 / a0);
    g_sbeq.z1L = g_sbeq.z2L = 0.0f;
    g_sbeq.z1R = g_sbeq.z2R = 0.0f;
}

// ------------------------------ v9.1.0 the rear comb (the 0.51 ms trick) ----
// On an EMPTY leg3 the rears fold to the mains -- and the field found, on
// Equalizer APO, that a 0.51 ms comb filter on that fold produces the same
// rear effect as the plain fold, only further back. The fold's rear term now
// RUNS THROUGH ONE: y = x + x delayed by 0.51 ms. REAR CHANNELS ONLY (the
// surround's wide fold is untouched) and EMPTY-LEG3 ONLY (a real rear device
// carries the rears natively, no comb anywhere). 0.51 ms is 24.48 frames at
// 48 kHz -- a first-order fractional delay: the 24- and 25-frame taps,
// lerped at 0.52 / 0.48 (no resampler, no pitch path -- a two-tap filter
// with one shared write cursor, the sbeq pattern). Feedforward only -- no
// feedback, no ringing; a fed-zeros lane drains itself in 25 frames, but
// the silence contract holds lane-by-lane anyway: an all-zero rear lane
// RESETS its line and contributes exactly zero (g * 0 = 0), and the cursor
// advances only while at least one lane is live.
static constexpr float kRearCombMs   = 0.51f;    // the comb's delay (the field's number)
static constexpr int   kRearCombInt  = 24;       // 0.51 ms * 48 kHz = 24.48 frames
static constexpr float kRearCombFrac = 0.48f;    // the fractional part (the -25 tap's weight)
static_assert(kRearCombInt + 2 <= 32, "the comb lines must hold both taps");
static constexpr float kSurroundSplit = 0.6f;    // v9.1.0: the super-wide split (60% to the mains, 60% to the rears)

struct RearComb {
    float bufL[32] = {};            // the rear-L line (taps at cursor-24 / cursor-25)
    float bufR[32] = {};            // the rear-R line
    int   idx = 0;                  // the shared write cursor (wraps at 32)
};
static RearComb g_rcomb;

// The center EQ's silence contract, extended to the comb: a skipped
// (bit-zero) block must not leave state behind -- the next fold starts cold.
static void rearCombFlushZ()
{
    memset(g_rcomb.bufL, 0, sizeof(g_rcomb.bufL));
    memset(g_rcomb.bufR, 0, sizeof(g_rcomb.bufR));
    // v9.6.0: the psychoacoustic LFE chain rides the same silence contract
    lfePsyFlushZ(2);
}

// One sample through the comb: y = x + ((1 - frac) * x[-24] + frac * x[-25]),
// the first-order fractional delay at 24.48 frames (0.51 ms). The lane's
// buffer is written; the shared cursor is advanced by the caller once per
// sample, only while at least one lane is live.
static inline float rearCombRun(const float x, float* buf, const int idx)
{
    const int   i24 = (idx + 32 - kRearCombInt) & 31;
    const int   i25 = (idx + 32 - kRearCombInt - 1) & 31;
    const float d   = (1.0f - kRearCombFrac) * buf[i24] + kRearCombFrac * buf[i25];
    buf[idx] = x;
    return x + d;
}

// ---------------- v9.1.1 the virtual center (the HRTF + XTC fold) -----------
// With leg2 EMPTY the center folds onto the mains -- but no longer as the
// plain mono phantom (the same sample on both speakers, which the acoustic
// comb of the speaker pair renders in-head). The fold's center term now runs
// through a virtual 0-degree center speaker: THE CROSSTALK CANCELLATION
// first, then THE HRTF CONVOLUTION, and the result lands on BOTH mains
// (symmetric at 0 degrees: no ILD, no ITD -- the image stays dead center,
// only the timbre and the externalization change). The center EQ stays
// out2-only; the fold never ran it and still does not.
static constexpr float  kCvcXtcMs   = 0.26f;     // the crosstalk delay of a +-30-degree triangle
static constexpr int    kCvcXtcInt  = 12;        // 0.26 ms * 48 kHz = 12.48 frames
static constexpr float  kCvcXtcFrac = 0.48f;     // the fractional part (the -13 tap's weight)
static constexpr float  kCvcXtcA    = 0.70f;     // the XTC regularization (a = 1 leaves 1 - e^-2jwt nulls)
static constexpr double kCvcHpHz    = 700.0;     // the subtracted branch's highpass (band-limited XTC)
static constexpr int    kCvcHrTapK[4] = { 0, 6, 17, 30 };        // the synthesized 0-degree kernel's taps (frames)
static constexpr float  kCvcHrTapG[4] = { 1.0f, 0.30f, -0.22f, 0.10f };   // direct, concha, pinna, torso
static_assert(kCvcXtcInt + 2 <= 16, "the XTC line must hold both taps");
static_assert(kCvcHrTapK[3] + 1 <= 32, "the HRTF line must hold the longest tap");
// v9.1.3: the mask blend + the parallel robustness estimator
static constexpr float  kCvcShufG  = 0.85f;    // the shuffler comb's regularization (its poles sit on the acoustic nulls)
static constexpr float  kCvcMaskSm = 0.0005f;  // the per-sample one-pole smoothing (~40 ms at 48 kHz)
static constexpr double kCvcMaskLo = 0.25;     // comb exposure below: pure chain A (the approved sound)
static constexpr double kCvcMaskHi = 0.65;     // comb exposure above: half the shuffler in
static constexpr int    kCvcEstLags[4] = { 12, 13, 24, 25 };   // the fixed combs' own periods (tau and 2*tau, both taps)
static constexpr size_t kCvcMinFrames = 4096;  // 85 ms: a shorter window keeps the last verdict

struct CenterVirtual {
    // the XTC branch's highpass (RBJ, transposed DF2 -- the sbPeak pattern)
    float hpB0 = 1.0f, hpB1 = 0.0f, hpB2 = 0.0f, hpA1 = 0.0f, hpA2 = 0.0f;
    float hpZ1 = 0.0f, hpZ2 = 0.0f;
    float xdl[16] = {};             // the XTC line (taps at cursor-12 / cursor-13)
    int   xidx = 0;
    float hline[32] = {};           // the HRTF convolution line
    float hg[4] = { 1.0f, 0.0f, 0.0f, 0.0f };   // the kernel, normalized to unit DC at init
    int   hidx = 0;
    // v9.1.3: chain B -- the phase-shuffled comb correction (the recursive
    // shuffler comb). Its feedback taps read PAST OUTPUTS at 2*tau (24/25);
    // its feedforward taps read past INPUTS at tau (12/13).
    float brng[32] = {};
    float xrng[16] = {};
    int   bidx = 0, xidx2 = 0;
};
static CenterVirtual g_cvc;

// The center EQ's silence contract, extended to the virtual chain: a dead
// center lane (or a skipped bit-zero block) RESETS everything -- the next
// fold starts cold and silent lanes contribute exactly zero (g * 0 = 0).
static void centerVirtualFlushZ()
{
    g_cvc.hpZ1 = 0.0f; g_cvc.hpZ2 = 0.0f;
    memset(g_cvc.xdl, 0, sizeof(g_cvc.xdl));
    memset(g_cvc.hline, 0, sizeof(g_cvc.hline));
    g_cvc.xidx = 0;
    g_cvc.hidx = 0;
    memset(g_cvc.brng, 0, sizeof(g_cvc.brng));   // v9.1.3: chain B starts cold too
    memset(g_cvc.xrng, 0, sizeof(g_cvc.xrng));
    g_cvc.bidx = 0;
    g_cvc.xidx2 = 0;
}

// ---------------- v9.1.3: the mask + the parallel robustness estimator ------
// The float mask blends the two chains: 1 = pure HRTF + XTC, 0 = pure
// phase-shuffled comb correction. Its TARGET is the estimator's verdict;
// the mix thread smooths toward it so the crossfade is silent.
static float              g_cvcMask = 1.0f;      // the smoothed mask (the mix thread owns it)
static std::atomic<float> g_cvcMaskTarget{1.0f}; // the estimator's verdict (chain-A weight)

// the SPSC center ring: the mix thread writes the RAW center samples, the
// estimator drains them (the writer drops the OLDEST frame on overrun)
static constexpr size_t kCvcRingFrames = 16384; // 341 ms @ 48 kHz, power of two
static constexpr size_t kCvcRingMask   = kCvcRingFrames - 1;
static std::vector<float> g_cvcRing;
static std::atomic<size_t> g_cvcHead{0};
static std::atomic<size_t> g_cvcTail{0};

// the pool: one thread per PROCESSOR, plain partial sums (no SIMD -- the
// window splits into disjoint slices, each worker computes its part, the
// coordinator merges). Generation-counted: a slow worker publishing an old
// round can never pollute the current one.
// v9.2.0: 64 -> 512. The old cap matched GetNativeSystemInfo's blind spot
// (one group = at most 64 LPs); the group-aware probe can count far more
// (a 4-socket 128-core box = 512 LPs). The window is 16384 samples, so at
// 512 workers a slice is 32 samples -- the floor where extra threads buy
// only wakeups, which is why the cap STOPS there.
static constexpr int kCvcMaxWorkers = 512;
static std::vector<float> g_cvcWin;             // the window copy (the coordinator fills it)
static int                g_cvcWinN = 0;
static HANDLE             g_cvcPool[kCvcMaxWorkers] = {};
static int                g_cvcWorkers = 0;     // participants (the coordinator is slot 0)
static CRITICAL_SECTION   g_cvcPoolCS;
static CONDITION_VARIABLE g_cvcWorkCv;
static CONDITION_VARIABLE g_cvcDoneCv;
static int                g_cvcGen = 0;
static int                g_cvcSeen[kCvcMaxWorkers] = {};
static HANDLE             g_cvcThread = nullptr;
static std::atomic<bool>  g_cvcRun{false};
struct CvcPart {
    double dot[4] = {};             // sum x[i] * x[i+L]
    double e0[4]  = {};             // sum x[i]^2
    double eL[4]  = {};             // sum x[i+L]^2
};
static CvcPart g_cvcParts[kCvcMaxWorkers] = {};

// One slice's partial sums for all four lags. The slices partition the
// window's indices; a tail index whose lag partner falls past the window is
// simply not counted (every worker applies the same rule -- the union is
// exact).
static void cvcPartial(const float* w, const int n, const int a, const int b, CvcPart& part)
{
    for (int k = 0; k < 4; ++k) {
        const int L = kCvcEstLags[k];
        double dot = 0.0, e0 = 0.0, eL = 0.0;
        const int lim = (b < n ? b : n);
        for (int i = a; i < lim; ++i) {
            if (i + L >= n) break;
            const double xi = (double)w[i], xj = (double)w[i + L];
            dot += xi * xj;
            e0  += xi * xi;
            eL  += xj * xj;
        }
        part.dot[k] = dot;
        part.e0[k]  = e0;
        part.eL[k]  = eL;
    }
}

static DWORD WINAPI cvcWorkerThread(LPVOID p)
{
    const int me = (int)(INT_PTR)p;
    // v9.2.0: every worker pins ITSELF, top-down (pinnable-1-me; the
    // coordinator takes the top LP -- together the participant set spans
    // every pinnable LP exactly once). Two reasons: (1) above 64 LPs the
    // process is born in group 0 and every plain CreateThread lands there --
    // SetThreadGroupAffinity is the ONE API that moves a thread into a
    // group the process was not born in, so without this pin the "one per
    // processor" pool is really one per processor OF GROUP 0; (2) top-down
    // starts the background estimator from the machine's LAST LP while the
    // audio map holds LP 1..5 -- on a full-width pool the bottom workers
    // eventually reach down and share those LPs with the audio threads, but
    // the estimator is preemptible background work riding MMCSS-boosted
    // threads -- the audio preempts it, never the reverse.
    // A failed pin leaves the worker floating in group 0 (still a correct
    // participant -- only its placement is lost).
    cpuPinThreadToLp(g_cpu.lpPinnable - 1 - me);
    while (g_cvcRun.load(std::memory_order_acquire)) {
        EnterCriticalSection(&g_cvcPoolCS);
        while (g_cvcRun.load(std::memory_order_acquire) && g_cvcSeen[me] == g_cvcGen)
            SleepConditionVariableCS(&g_cvcWorkCv, &g_cvcPoolCS, 250);
        const int gen = g_cvcGen;
        LeaveCriticalSection(&g_cvcPoolCS);
        if (!g_cvcRun.load(std::memory_order_acquire) || gen == g_cvcSeen[me]) continue;
        const int n = g_cvcWinN;
        const int chunk = (n + g_cvcWorkers - 1) / g_cvcWorkers;
        int b = (me + 1) * chunk;
        if (b > n) b = n;
        CvcPart part;
        cvcPartial(g_cvcWin.data(), n, me * chunk, b, part);
        EnterCriticalSection(&g_cvcPoolCS);
        g_cvcParts[me] = part;
        g_cvcSeen[me] = gen;
        LeaveCriticalSection(&g_cvcPoolCS);
        WakeConditionVariable(&g_cvcDoneCv);
    }
    return 0;
}

// The coordinator: drains the ring, dispatches a round, takes slice 0
// itself, merges the parts and publishes the mask target. The verdict is
// THE COMB-EXPOSURE FIGURE -- the max normalized autocorrelation across the
// fixed combs' own periods. Content that is comb-like at those periods is
// exactly where a fixed-geometry comb's wrong-geometry exposure bites;
// smooth content (dialogue, most music) reads low and keeps chain A pure.
static DWORD WINAPI cvcEstimatorThread(LPVOID)
{
    // v9.2.0: the coordinator takes the pool's TOP LP (the workers walk
    // down from pinnable-2) -- the participant set spans the table exactly
    cpuPinThreadToLp(g_cpu.lpPinnable - 1);
    while (g_cvcRun.load(std::memory_order_acquire)) {
        Sleep(100);
        if (!g_cvcRun.load(std::memory_order_acquire)) break;
        const size_t head = g_cvcHead.load(std::memory_order_acquire);
        const size_t tail = g_cvcTail.load(std::memory_order_acquire);
        const size_t avail = (head + kCvcRingFrames - tail) & kCvcRingMask;
        if (avail < kCvcMinFrames) continue;          // too short a window: keep the last verdict
        const size_t n = avail;
        for (size_t i = 0; i < n; ++i)
            g_cvcWin[i] = g_cvcRing[(tail + i) & kCvcRingMask];
        g_cvcTail.store(head, std::memory_order_release);
        g_cvcWinN = (int)n;
        // dispatch the round (the coordinator's own slice runs after the
        // wake, on this thread)
        EnterCriticalSection(&g_cvcPoolCS);
        ++g_cvcGen;
        WakeAllConditionVariable(&g_cvcWorkCv);
        LeaveCriticalSection(&g_cvcPoolCS);
        {
            const int chunk = (g_cvcWinN + g_cvcWorkers - 1) / g_cvcWorkers;
            int b = chunk; if (b > g_cvcWinN) b = g_cvcWinN;
            cvcPartial(g_cvcWin.data(), g_cvcWinN, 0, b, g_cvcParts[0]);
            EnterCriticalSection(&g_cvcPoolCS);
            g_cvcSeen[0] = g_cvcGen;
            LeaveCriticalSection(&g_cvcPoolCS);
            WakeConditionVariable(&g_cvcDoneCv);
        }
        // wait for THIS generation's workers (a generation-aware test -- a
        // stale round's publish never counts)
        EnterCriticalSection(&g_cvcPoolCS);
        while (g_cvcRun.load(std::memory_order_acquire)) {
            bool all = true;
            for (int i = 0; i < g_cvcWorkers; ++i)
                if (g_cvcSeen[i] != g_cvcGen) { all = false; break; }
            if (all) break;
            SleepConditionVariableCS(&g_cvcDoneCv, &g_cvcPoolCS, 250);
        }
        if (g_cvcRun.load(std::memory_order_acquire)) {
            double combVis = 0.0;
            for (int k = 0; k < 4; ++k) {
                double dot = 0.0, e0 = 0.0, eL = 0.0;
                for (int m = 0; m < g_cvcWorkers; ++m) {
                    dot += g_cvcParts[m].dot[k];
                    e0  += g_cvcParts[m].e0[k];
                    eL  += g_cvcParts[m].eL[k];
                }
                const double r = fabs(dot) / sqrt(e0 * eL + 1e-30);
                if (r > combVis) combVis = r;
            }
            double blend = (combVis - kCvcMaskLo) / (kCvcMaskHi - kCvcMaskLo);
            if (blend < 0.0) blend = 0.0;
            if (blend > 1.0) blend = 1.0;
            g_cvcMaskTarget.store((float)(1.0 - 0.5 * blend), std::memory_order_release);
        }
        LeaveCriticalSection(&g_cvcPoolCS);
    }
    return 0;
}

static void centerVirtualInit()
{
    // the kernel, normalized so the fold's loudness is the phantom's
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i) sum += kCvcHrTapG[i];
    for (int i = 0; i < 4; ++i) g_cvc.hg[i] = kCvcHrTapG[i] / sum;
    // RBJ audio-EQ-cookbook highpass at kCvcHpHz, Q = 0.707 (Butterworth)
    const double w0  = kTwoPi * kCvcHpHz / (double)kSampleRate;
    const double cw  = cos(w0), sw = sin(w0);
    const double al  = sw / (2.0 * 0.70710678118654752);
    const double b0  =  (1.0 + cw) / 2.0, b1 = -(1.0 + cw), b2 = (1.0 + cw) / 2.0;
    const double a0  = 1.0 + al, a1 = -2.0 * cw, a2 = 1.0 - al;
    g_cvc.hpB0 = (float)(b0 / a0); g_cvc.hpB1 = (float)(b1 / a0);
    g_cvc.hpB2 = (float)(b2 / a0); g_cvc.hpA1 = (float)(a1 / a0);
    g_cvc.hpA2 = (float)(a2 / a0);
    // v9.1.3: the estimator's pool -- ONE thread per processor (the
    // coordinator is slot 0 of the participant set), started once and
    // living until centerVirtualShutdown. A restart only ever arrives here
    // after a shutdown, so the exchange guard catches a true double start.
    if (g_cvcRun.exchange(true)) return;
    InitializeCriticalSection(&g_cvcPoolCS);
    InitializeConditionVariable(&g_cvcWorkCv);
    InitializeConditionVariable(&g_cvcDoneCv);
    // v9.2.0: THE GROUP-AWARE COUNT. GetNativeSystemInfo reported one
    // group (at most 64 LPs) no matter the machine; the probe counts every
    // active group. The audio core map is already built (the probe ran at
    // engine start, before any device opens) -- the workers pin themselves
    // top-down against it.
    cpuTopoProbe();
    int cores = g_cpu.lpTotal;
    if (cores < 1) cores = 1;
    if (cores > kCvcMaxWorkers) cores = kCvcMaxWorkers;
    g_cvcWorkers = cores;
    g_cvcRing.assign(kCvcRingFrames, 0.0f);
    g_cvcWin.assign(kCvcRingFrames, 0.0f);
    g_cvcHead.store(0, std::memory_order_relaxed);
    g_cvcTail.store(0, std::memory_order_relaxed);
    g_cvcGen = 0;
    g_cvcWinN = 0;
    for (int i = 0; i < kCvcMaxWorkers; ++i) g_cvcSeen[i] = 0;
    for (int i = 1; i < g_cvcWorkers; ++i) {
        g_cvcPool[i] = CreateThread(nullptr, 0, cvcWorkerThread, (LPVOID)(INT_PTR)i, 0, nullptr);
        // v9.2.0: THE FAILED-CREATE TRIM. The old loop let a failed
        // CreateThread leave a phantom participant -- g_cvcWorkers still
        // counted it, the coordinator's generation test waited for a
        // 'seen' that would never come, and the verdict never published.
        // Now the first hole trims the participant set for THIS run; a
        // later start retries the full width.
        if (!g_cvcPool[i]) {
            tlog("[twinspeak] center        : pool thread %d could not start -- trimming to %d threads\n",
                 i, i);
            g_cvcWorkers = i;
            break;
        }
    }
    g_cvcThread = CreateThread(nullptr, 0, cvcEstimatorThread, nullptr, 0, nullptr);
    if (g_cvcThread)
        tlog("[twinspeak] center        : the mask estimator is up (%d threads, one per logical processor across %d group%s)\n",
             g_cvcWorkers, g_cpu.groups, g_cpu.groups == 1 ? "" : "s");
    else
        tlog("[twinspeak] center        : the mask estimator's coordinator could not start -- the pool idles\n");
}

static void centerVirtualShutdown()
{
    if (!g_cvcRun.exchange(false)) return;
    if (g_cvcThread) {
        WaitForSingleObject(g_cvcThread, 2000);
        CloseHandle(g_cvcThread);
        g_cvcThread = nullptr;
    }
    WakeAllConditionVariable(&g_cvcWorkCv);      // the workers see run=false within their 250 ms wait
    for (int i = 1; i < kCvcMaxWorkers; ++i) {
        if (g_cvcPool[i]) {
            WaitForSingleObject(g_cvcPool[i], 2000);
            CloseHandle(g_cvcPool[i]);
            g_cvcPool[i] = nullptr;
        }
    }
    DeleteCriticalSection(&g_cvcPoolCS);
    g_cvcRing.clear();
    g_cvcRing.shrink_to_fit();
    g_cvcWin.clear();
    g_cvcWin.shrink_to_fit();
    g_cvcWinN = 0;
}

// One sample through the virtual center: the speaker-pair signal both mains
// receive. y = x - a * hp(x[n - 12.48 fr]) -- the shuffler canceller, the
// acoustic comb of the pair pre-notched (the subtraction is HIGH passed, so
// the LF stays the harmless phantom) -- then the HRTF convolution over the
// kernel's four nonzero taps.
//
// v9.3.0: the math lives in cvRun -- the EXACT op sequence above lifted to
// a pure function with the state in/explicit/out (so the mix crew can run
// the same lane on a SNAPSHOT; see the mix crew block). The globals-
// writing wrapper below is what the serial path calls; byte-for-byte the
// same FP ops in the same order.
static inline float cvRun(const float x, CenterVirtual& cv, float& mask)
{
    // 1) CHAIN A -- THE CROSSTALK CANCELLATION (first-order fractional
    //    delay, the rear comb's pattern)
    const int   i12 = (cv.xidx + 16 - kCvcXtcInt) & 15;
    const int   i13 = (cv.xidx + 16 - kCvcXtcInt - 1) & 15;
    const float d   = (1.0f - kCvcXtcFrac) * cv.xdl[i12] + kCvcXtcFrac * cv.xdl[i13];
    cv.xdl[cv.xidx] = x;
    if (++cv.xidx >= 16) cv.xidx = 0;
    const float dh  = cv.hpB0 * d + cv.hpZ1;
    cv.hpZ1 = cv.hpB1 * d - cv.hpA1 * dh + cv.hpZ2;
    cv.hpZ2 = cv.hpB2 * d - cv.hpA2 * dh;
    const float y   = x - kCvcXtcA * dh;
    // 2) THE HRTF CONVOLUTION (the direct tap reads the sample just written)
    cv.hline[cv.hidx] = y;
    const int iA = (cv.hidx + 32 - kCvcHrTapK[1]) & 31;
    const int iB = (cv.hidx + 32 - kCvcHrTapK[2]) & 31;
    const int iC = (cv.hidx + 32 - kCvcHrTapK[3]) & 31;
    const float zA = cv.hg[0] * y + cv.hg[1] * cv.hline[iA]
                   + cv.hg[2] * cv.hline[iB] + cv.hg[3] * cv.hline[iC];
    if (++cv.hidx >= 32) cv.hidx = 0;
    // 3) CHAIN B -- THE PHASE-SHUFFLED COMB CORRECTION: the recursive
    //    shuffler comb, the phantom's acoustic comb inverted exactly --
    //      y[n] = g*y[n - 2tau] + x[n] - x[n - tau]
    //    (1/(1 + e^-jwt) factored: the numerator kills DC/LF by itself, the
    //    regularized pole lifts the acoustic nulls back flat)
    const int   xi12 = (cv.xidx2 + 16 - kCvcXtcInt) & 15;
    const int   xi13 = (cv.xidx2 + 16 - kCvcXtcInt - 1) & 15;
    const float xd   = (1.0f - kCvcXtcFrac) * cv.xrng[xi12] + kCvcXtcFrac * cv.xrng[xi13];
    cv.xrng[cv.xidx2] = x;
    if (++cv.xidx2 >= 16) cv.xidx2 = 0;
    const int   yi24 = (cv.bidx + 32 - kCvcXtcInt * 2) & 31;
    const int   yi25 = (cv.bidx + 32 - kCvcXtcInt * 2 - 1) & 31;
    const float yd   = (1.0f - kCvcXtcFrac) * cv.brng[yi24] + kCvcXtcFrac * cv.brng[yi25];
    const float zB   = kCvcShufG * yd + x - xd;
    cv.brng[cv.bidx] = zB;
    if (++cv.bidx >= 32) cv.bidx = 0;
    // 4) THE MASK BLEND (the smoothed one-pole toward the estimator's
    //    verdict: 1 = pure chain A, 0 = pure chain B)
    mask += kCvcMaskSm * (g_cvcMaskTarget.load(std::memory_order_relaxed) - mask);
    return mask * zA + (1.0f - mask) * zB;
}

static inline float centerVirtualRun(const float x)
{
    // 0) THE ROBUSTNESS ESTIMATOR'S RING (SPSC -- the mix thread is the only
    //    writer; on overrun the OLDEST frame is dropped, the estimator keeps
    //    the freshest window)
    {
        const size_t h = g_cvcHead.load(std::memory_order_relaxed);
        g_cvcRing[h] = x;
        const size_t nh = (h + 1) & kCvcRingMask;
        const size_t t = g_cvcTail.load(std::memory_order_acquire);
        if (nh == t) g_cvcTail.store((t + 1) & kCvcRingMask, std::memory_order_release);
        g_cvcHead.store(nh, std::memory_order_release);
    }
    return cvRun(x, g_cvc, g_cvcMask);
}

// ------------------- v9.3.0 THE MIX CREW (the audio flow on the crew) --------
// The field's follow-up to v9.2.0: "having the audio flow run on all
// threads" -- the mix ITSELF, not just the estimator. What is safely
// parallel in a bit-exact callback is the FILTER LANES: each lane is an
// independent recurrence over the shared read-only block, and the two
// output sums keep their ORIGINAL expression order (that order IS the
// bit-exactness contract). The lanes of leg1's mix (the only filter mix):
//   lane 0: the center's virtual chain (ch3 -> cvRun -> raw terms)
//   lane 1: surround bass L   (ch5 -> sbPeak)
//   lane 2: surround bass R   (ch6 -> sbPeak)
//   lane 3: rear comb L       (ch7 -> rearCombRun; zeros when the lane is dead)
//   lane 4: rear comb R       (ch8 -> rearCombRun; zeros when the lane is dead)
// Everything else (LFE, the straight gains, the final sums) is one op per
// term -- the merge does those INLINE on leg1's own thread, cheaper than
// any handoff. One worker per lane, pinned off the audio tickets.
//
// THE PROTOCOL (why this cannot corrupt or block):
//   DISPATCH: the mix thread snapshots the lane state into the job, bumps
//   the seqlock (odd = mid-write, even = stable), wakes the crew. Workers
//   park on the FUTEX DOORBELL between rounds (WaitOnAddress on the seq
//   word; Win8+, spin+Sleep fallback). The RT thread NEVER enters a kernel
//   lock -- v9.3.0 parked the workers on a critical section and woke them
//   with WakeAllConditionVariable taken ON the audio thread; that priority
//   inversion (RT blocked behind a NORMAL worker holding the CS, 250x/sec)
//   was the field's crackle, and it is gone.
//   RUN: a worker seqlock-reads the job, runs its lane's EXACT op sequence
//   on the SNAPSHOT into its own private term buffer + end-state, then
//   publishes landed = the round's tag (store-release). Workers pin
//   TOP-DOWN from the last LP at ABOVE_NORMAL -- the audio threads always
//   preempt them, never the reverse.
//   MERGE (never waits): the mix thread builds the two output slots per
//   frame, adopting each lane's term buffer if landed == tag, else
//   SELF-COMPLETING that lane inline on the same snapshot (identical ops,
//   identical result). A slow worker costs nothing; the callback returns
//   when the last frame is written, not when the last worker lands.
//   COMMIT: the mix thread writes the adopted end states back into the
//   single-owner globals (g_sbeq / g_rcomb / g_cvc / g_cvcMask), feeds
//   the estimator's SPSC ring with the center samples (the mix thread
//   stays its only writer), done. Rounds the crew loses (adopted < 2 of
//   5, 32 in a row) stand it down for 32 rounds of pure serial, then a
//   probe re-arms it (the adaptive skip).
// A straggler publishing an old round's tag is ignored by the tag compare;
// per-worker buffers are reused only after the next dispatch, which the
// mix thread issues strictly AFTER this merge -- a late writer can never
// touch a buffer the merge is reading. FTZ/DAZ are set on every worker
// (the device threads' denormal guard -- without it a denormal could
// flush differently between lanes and break the byte contract).
static constexpr size_t kMixCrewMinFrames = 64;   // below: the inline mix (handoff would cost more than the work)
static constexpr int    kMixLanes         = 5;    // cf, s5, s6, r6, r7
// v9.3.1: the adaptive skip's window -- after this many consecutive losing
// rounds the crew stands down for the same count of rounds (pure serial,
// zero crew overhead), then re-arms and tries again. Machines that never
// win settle into a mostly-serial duty cycle with a periodic probe.
static constexpr unsigned kMixCrewArms    = 32;   // rounds per arm/probe window

// the dispatch job: the snapshot + the lane liveness, published under the seqlock
struct MixJob {
    const float* sc = nullptr;
    size_t       n  = 0;
    bool centerFold = false, cLive = false;
    bool sbOn = false, slLive = false, srLive = false;
    bool rlLive = false, rrLive = false, combAdv = false;
    float sbZ1L = 0.0f, sbZ2L = 0.0f, sbZ1R = 0.0f, sbZ2R = 0.0f;   // the biquad state
    float rcBufL[32] = {}, rcBufR[32] = {};                          // the comb lines
    int   rcIdx = 0;                                                 // the shared cursor
    CenterVirtual cvc;                                               // the chain state
    float mask = 1.0f;                                               // the smoothed mask
};
static MixJob         g_mixJob;              // written ONLY by the mix thread, under the seqlock
static std::atomic<long> g_mixSeq{0};        // the seqlock: even = stable, odd = mid-write; the round tag

// one worker's private output (terms + end state + the landed flag)
struct alignas(64) MixLaneOut {
    float term[kScratchFrames] = {};        // the lane's per-frame terms
    float sbZ1L = 0.0f, sbZ2L = 0.0f, sbZ1R = 0.0f, sbZ2R = 0.0f;
    float rcBufL[32] = {}, rcBufR[32] = {};
    int   rcIdx = 0;
    CenterVirtual cvc;
    float mask = 1.0f;
    std::atomic<long> landed{0};            // the round tag this output was published under
};
static MixLaneOut  g_mixW[kMixLanes];       // the workers' outputs (one per lane)
static MixLaneOut  g_mixSelf[kMixLanes];    // the mix thread's self-completion outputs
// v9.3.1 THE RT DISCIPLINE: the mix thread NEVER enters a kernel lock, never
// allocates, never blocks -- only atomic stores and wake syscalls. The first
// cut parked the workers on a CRITICAL_SECTION + WakeAllConditionVariable
// taken ON THE AUDIO THREAD, and the field heard it at once: a buzz. The RT
// thread entering a lock shared with NORMAL workers is priority inversion
// 250x/sec -- one blocked handoff is one missed 4 ms period, one glitch; a
// steady stream of them is a crackle. (The estimator pool's CS+CV dispatch
// is safe because its dispatcher is a NORMAL background coordinator, never
// an audio thread.) The doorbell is now a futex: the workers WaitOnAddress
// on the seq word; the RT thread only WakeByAddressAll's it. WaitOnAddress
// is Win8+ -- a one-time GetProcAddress, with a spin+sleep fallback if it
// is missing (the lane math never depends on the wake).
static std::atomic<bool>  g_mixCrewRun{false};
static std::atomic<int>   g_mixCrewLive{0}; // workers in the loop (0 = nobody to wake)
static HANDLE      g_mixCrewThread[kMixLanes] = {};
static unsigned long long g_mixCrewRounds  = 0;
static unsigned long long g_mixCrewAssists = 0;   // lanes the mix thread self-completed
static unsigned long long g_mixCrewAdopted = 0;   // v9.3.1: lanes a worker landed in time
static unsigned long long g_mixCrewSkips   = 0;   // v9.3.1: rounds not dispatched (the crew was not winning)
// v9.3.1 THE ADAPTIVE SKIP: when the crew lands too few lanes to pay for the
// wake, stop waking -- the mix self-completes everything (the serial mix,
// zero crew overhead) for a cooldown window, then re-arms and probes again.
// A busy machine backs off to pure serial instead of burning the RT thread's
// time on futile syscalls; a quiet one never notices (every round wins).
static unsigned g_mixCrewMissStreak = 0;    // consecutive dispatched rounds that adopted < 2 lanes
static unsigned g_mixCrewCool       = 0;    // rounds left in the stand-down window (0 = armed)

// One lane's exact op sequence, state in (the job snapshot) / terms + end
// state out (the caller's MixLaneOut). NOTHING global is touched -- the
// same function runs on a worker or on the mix thread's self-completion,
// so the math has ONE definition. Dead lanes: state copies through
// untouched (identity), terms only filled where the merge reads them
// (rear lanes must read zeros; bass/center lanes are bypassed by the
// merge's own liveness ternary, like the serial loops).
static void mixCrewLane(const MixJob& j, const int lane, MixLaneOut& out)
{
    out.sbZ1L = j.sbZ1L; out.sbZ2L = j.sbZ2L;
    out.sbZ1R = j.sbZ1R; out.sbZ2R = j.sbZ2R;
    memcpy(out.rcBufL, j.rcBufL, sizeof(out.rcBufL));
    memcpy(out.rcBufR, j.rcBufR, sizeof(out.rcBufR));
    out.rcIdx = j.rcIdx;
    out.cvc   = j.cvc;
    out.mask  = j.mask;
    const size_t n = j.n;
    const float* sc = j.sc;
    if (lane == 0) {
        // the center's virtual chain: RAW terms (the merge applies gC after,
        // the serial order). Only a live chain steps state or fills terms.
        if (j.centerFold && j.cLive) {
            CenterVirtual cv = out.cvc;
            float m = out.mask;
            for (size_t i = 0; i < n; ++i)
                out.term[i] = cvRun(sc[i * kInCh + 2], cv, m);
            out.cvc = cv;
            out.mask = m;
        }
    } else if (lane == 1) {
        // surround bass L (ch5): only a live lane steps the biquad
        if (j.sbOn && j.slLive) {
            float z1 = out.sbZ1L, z2 = out.sbZ2L;
            for (size_t i = 0; i < n; ++i)
                out.term[i] = sbPeak(sc[i * kInCh + 4], z1, z2);
            out.sbZ1L = z1; out.sbZ2L = z2;
        }
    } else if (lane == 2) {
        // surround bass R (ch6)
        if (j.sbOn && j.srLive) {
            float z1 = out.sbZ1R, z2 = out.sbZ2R;
            for (size_t i = 0; i < n; ++i)
                out.term[i] = sbPeak(sc[i * kInCh + 5], z1, z2);
            out.sbZ1R = z1; out.sbZ2R = z2;
        }
    } else if (lane == 3) {
        // rear comb L (ch7): a dead lane reads ZEROS (the serial ternary),
        // but the cursor still advances while the comb is live at all
        float buf[32];
        memcpy(buf, j.rcBufL, sizeof(buf));
        int idx = j.rcIdx;
        if (j.rlLive) {
            for (size_t i = 0; i < n; ++i) {
                out.term[i] = rearCombRun(sc[i * kInCh + 6], buf, idx);
                if (j.combAdv) { if (++idx >= 32) idx = 0; }
            }
        } else {
            for (size_t i = 0; i < n; ++i) out.term[i] = 0.0f;
            if (j.combAdv) for (size_t i = 0; i < n; ++i) { if (++idx >= 32) idx = 0; }
        }
        memcpy(out.rcBufL, buf, sizeof(out.rcBufL));
        out.rcIdx = idx;
    } else {
        // rear comb R (ch8), the mirror
        float buf[32];
        memcpy(buf, j.rcBufR, sizeof(buf));
        int idx = j.rcIdx;
        if (j.rrLive) {
            for (size_t i = 0; i < n; ++i) {
                out.term[i] = rearCombRun(sc[i * kInCh + 7], buf, idx);
                if (j.combAdv) { if (++idx >= 32) idx = 0; }
            }
        } else {
            for (size_t i = 0; i < n; ++i) out.term[i] = 0.0f;
            if (j.combAdv) for (size_t i = 0; i < n; ++i) { if (++idx >= 32) idx = 0; }
        }
        memcpy(out.rcBufR, buf, sizeof(out.rcBufR));
        out.rcIdx = idx;
    }
}

// v9.3.1: the futex doorbell (Win8+; resolved once). WaitOnAddress semantics:
// park until the 4 bytes at addr != expected. The workers park on the seq
// word's RAW value (odd values park -- mid-write is transient), the RT
// thread wakes by storing an even (published) value. A missing API falls
// back to spin+Sleep(1) -- correctness never depends on the wake arriving.
static BOOL (WINAPI *g_pWaitOnAddress)(volatile VOID*, PVOID, SIZE_T, DWORD) = nullptr;
static void (WINAPI *g_pWakeByAddressAll)(PVOID) = nullptr;
static bool g_futexReady = false;
static void futexResolve()
{
    if (g_futexReady) return;
    g_futexReady = true;
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (!k32) return;
    g_pWaitOnAddress   = (BOOL (WINAPI*)(volatile VOID*, PVOID, SIZE_T, DWORD))
                         GetProcAddress(k32, "WaitOnAddress");
    g_pWakeByAddressAll= (void (WINAPI*)(PVOID)) GetProcAddress(k32, "WakeByAddressAll");
}
// park until the seq word changes from 'expect' (futex if available)
static void futexPark(const long expect)
{
    if (g_pWaitOnAddress && g_pWakeByAddressAll) {
        long e = expect;
        g_pWaitOnAddress((volatile VOID*)&g_mixSeq, &e, sizeof(e), 250);
    } else {
        // the fallback: brief spin, then yield -- a wake-less machine still
        // serves every round within one 250 ms timeout window
        for (int i = 0; i < 400; ++i) { _mm_pause(); }
        Sleep(1);
    }
}

// the worker: parked on the futex doorbell, wakes on a dispatch,
// seqlock-reads the job, runs ITS lane, publishes the tag. A straggler for
// an old round publishes an old tag -- the merge's tag compare ignores it.
// v9.3.1: pinned TOP-DOWN (the estimator pool's pattern -- the audio core
// map holds LP 1..5, so lane workers start from the machine's LAST LP and
// never contend the audio cores on any but the smallest machines), at
// ABOVE_NORMAL priority: below the RT threads (they always preempt us --
// the audio never waits for a lane worker) yet above the UI and background
// work, so a dispatched lane usually lands inside the merge's runway.
// FTZ/DAZ on entry (the device threads' denormal guard -- a lane must
// flush denormals exactly like the serial loop did).
static DWORD WINAPI mixCrewWorker(LPVOID p)
{
    const int lane = (int)(INT_PTR)p;
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    _MM_SET_DENORMALS_ZERO_MODE(_MM_DENORMALS_ZERO_ON);
    cpuPinThreadToLp(g_cpu.lpPinnable - 1 - lane);          // top-down, off the audio cores
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    long lastTag = 0;
    while (g_mixCrewRun.load(std::memory_order_acquire)) {
        // v9.3.2 THE FREEZE FIX: parking is a LOOP, and a stable-but-STALE
        // read goes back to the park. v9.3.1's seqlock read had an exit for
        // "fresh round" and for "engine stop" but none for "stable and
        // stale" -- so the first time a worker's 250 ms park timed out with
        // no new round (parallel_mix toggled off, blocks under
        // kMixCrewMinFrames, or the adaptive skip's own cooldown pausing
        // dispatches), it spun the read at 100% CPU: a ~300-byte job copy
        // per iteration, no yield, no syscall, at ABOVE_NORMAL on a pinned
        // core. Five burners starve every NORMAL thread under them (DWM,
        // the shell, input rendering) while the TIME_CRITICAL audio threads
        // preempt them and play on -- the field's frozen screen with the
        // sound still going. A parked worker's ONLY work is one bounded
        // wait per 250 ms; anything else is a desktop killer.
        long cur = g_mixSeq.load(std::memory_order_acquire);
        while (g_mixCrewRun.load(std::memory_order_acquire) &&
               cur / 2 <= lastTag) {
            futexPark(cur);                 // waits while the seq word == cur
            cur = g_mixSeq.load(std::memory_order_acquire);
        }
        if (!g_mixCrewRun.load(std::memory_order_acquire)) break;
        // seqlock-read a stable, FRESH job (the mix thread writes it under
        // odd seq). A torn read retries; a stable-but-stale round re-parks;
        // the odd-spin yields (a worker may yield -- only the RT thread
        // never may) and re-checks run so no branch can burn unbounded.
        MixJob j;
        long tag = 0;
        bool fresh = false;
        int pauses = 0;
        for (;;) {
            const long s1 = g_mixSeq.load(std::memory_order_acquire);
            if (s1 & 1) {                   // mid-write: pause; yield now and then
                if (++pauses >= 1024) {
                    pauses = 0;
                    if (!g_mixCrewRun.load(std::memory_order_acquire)) return 0;
                    Sleep(0);
                }
                _mm_pause();
                continue;
            }
            j = g_mixJob;                   // the stable copy
            tag = s1 / 2;
            const long s2 = g_mixSeq.load(std::memory_order_acquire);
            if (s1 != s2) continue;         // torn: re-read
            if (tag > lastTag) { fresh = true; break; }   // stable and fresh
            break;                          // stable but stale: re-park, never spin
        }
        if (!fresh) continue;               // back to the parking lot
        if (!g_mixCrewRun.load(std::memory_order_acquire)) break;
        mixCrewLane(j, lane, g_mixW[lane]);
        g_mixW[lane].landed.store(tag, std::memory_order_release);
        lastTag = tag;
    }
    return 0;
}

// the crew's start/stop (engine start/stop; centerVirtualInit's pattern)
static void mixCrewInit()
{
    if (g_mixCrewRun.exchange(true)) return;
    futexResolve();                      // v9.3.1: resolve the doorbell before any worker parks
    g_mixCrewLive.store(0, std::memory_order_relaxed);
    g_mixSeq.store(0, std::memory_order_relaxed);
    g_mixCrewRounds = 0;
    g_mixCrewAssists = 0;
    g_mixCrewAdopted = 0;
    g_mixCrewSkips = 0;
    g_mixCrewMissStreak = 0;
    g_mixCrewCool = 0;
    int started = 0;
    for (int lane = 0; lane < kMixLanes; ++lane) {
        g_mixCrewThread[lane] = CreateThread(nullptr, 0, mixCrewWorker,
                                             (LPVOID)(INT_PTR)lane, 0, nullptr);
        if (g_mixCrewThread[lane]) ++started;
    }
    g_mixCrewLive.store(started, std::memory_order_release);
    tlog("[twinspeak] mix          : the crew is up (%d lane workers, %s, %s)\n",
         started, g_cfg.parallelMix ? "parallel_mix on" : "parallel_mix off -- standing by",
         (g_pWaitOnAddress && g_pWakeByAddressAll) ? "futex doorbell" : "polling fallback");
}
static void mixCrewShutdown()
{
    if (!g_mixCrewRun.exchange(false)) return;
    // wake any parked worker (the seq word itself is the doorbell)
    if (g_pWakeByAddressAll) g_pWakeByAddressAll((PVOID)&g_mixSeq);
    for (int lane = 0; lane < kMixLanes; ++lane) {
        if (g_mixCrewThread[lane]) {
            WaitForSingleObject(g_mixCrewThread[lane], 2000);
            CloseHandle(g_mixCrewThread[lane]);
            g_mixCrewThread[lane] = nullptr;
        }
    }
    g_mixCrewLive.store(0, std::memory_order_relaxed);
    if (g_mixCrewRounds)
        tlog("[twinspeak] mix          : the crew idles (%llu rounds, %llu lane adopts, %llu assists, %llu skips)\n",
             g_mixCrewRounds, g_mixCrewAdopted, g_mixCrewAssists, g_mixCrewSkips);
}

// THE DISPATCH + MERGE (the mix thread only). Serial-equivalent by
// construction: the same lane math (mixCrewLane), the same output sums in
// the same expression order, state committed only here. If the crew is
// off, empty, or the block too small, this IS the serial mix (the lanes
// run inline into g_mixSelf) -- one code path, no drift between builds.
static void mixCrewLeg1(const float gL, const float gR, const float gLfe,
                        const float gRL, const float gRR, const float gSL, const float gSR,
                        const float gC, bool cLive, bool slLive, bool srLive,
                        bool rlLive, bool rrLive, bool combAdv,
                        const float* sc, float* chunk, const size_t n)
{
    // ---- snapshot the lane state into the job ----
    MixJob j;
    j.sc = sc;  j.n = n;
    j.centerFold = g_centerFold;
    j.cLive = cLive;
    j.sbOn = g_sbeq.on;  j.slLive = slLive;  j.srLive = srLive;
    j.rlLive = rlLive;   j.rrLive = rrLive;  j.combAdv = combAdv;
    j.sbZ1L = g_sbeq.z1L; j.sbZ2L = g_sbeq.z2L;
    j.sbZ1R = g_sbeq.z1R; j.sbZ2R = g_sbeq.z2R;
    memcpy(j.rcBufL, g_rcomb.bufL, sizeof(j.rcBufL));
    memcpy(j.rcBufR, g_rcomb.bufR, sizeof(j.rcBufR));
    j.rcIdx = g_rcomb.idx;
    j.cvc = g_cvc;
    j.mask = g_cvcMask;

    // ---- dispatch (only when the crew can actually carry it) ----
    // v9.3.1 THE ADAPTIVE SKIP: the RT thread never blocks, but every wake
    // is still a syscall on the audio thread's time -- so if the crew is not
    // WINNING (the last dispatched rounds adopted < 2 of 5 lanes), stop
    // dispatching and run pure serial (zero crew overhead) until the next
    // WINDOW re-arms the doorbell. A busy machine degrades to exactly the
    // serial mix instead of buzzing the RT thread with futile syscalls.
    bool crew = g_cfg.parallelMix &&
                g_mixCrewLive.load(std::memory_order_acquire) == kMixLanes &&
                n >= kMixCrewMinFrames &&
                g_mixCrewCool == 0;          // v9.3.1: 0 = armed; a losing streak stands the crew down
    if (g_mixCrewCool > 0) --g_mixCrewCool;  // the cooldown window burns one round at a time
    long tag = 0;
    if (crew) {
        tag = g_mixSeq.load(std::memory_order_relaxed) / 2 + 1;
        g_mixSeq.store(tag * 2 + 1, std::memory_order_release);   // odd: mid-write
        g_mixJob = j;
        g_mixSeq.store(tag * 2, std::memory_order_release);       // even: published
        ++g_mixCrewRounds;
        // v9.3.1: THE FUTEX WAKE -- a store and one syscall. NO kernel lock
        // on the audio thread, ever (the first cut took a CS here and the
        // field heard the buzz of one RT deadline after another missed to a
        // priority-inverted handoff).
        if (g_pWakeByAddressAll) g_pWakeByAddressAll((PVOID)&g_mixSeq);
    }

    // ---- the mix thread's OWN work while the crew runs: the estimator
    // ring feed (the serial path did this inside centerVirtualRun; the mix
    // thread stays its only writer) + lane 0 self-completed as the head
    // start. Lane 0 (the HRTF/XTC chain) is the LONGEST lane -- running it
    // here gives the workers the whole merge's worth of runway, and if the
    // crew's lane-0 worker lands in time, the merge simply adopts its
    // buffer instead (identical values).
    if (g_centerFold && cLive) {
        for (size_t i = 0; i < n; ++i) {
            const float x = sc[i * kInCh + 2];
            const size_t h = g_cvcHead.load(std::memory_order_relaxed);
            g_cvcRing[h] = x;
            const size_t nh = (h + 1) & kCvcRingMask;
            const size_t t = g_cvcTail.load(std::memory_order_acquire);
            if (nh == t) g_cvcTail.store((t + 1) & kCvcRingMask, std::memory_order_release);
            g_cvcHead.store(nh, std::memory_order_release);
        }
    }
    mixCrewLane(j, 0, g_mixSelf[0]);
    ++g_mixCrewAssists;   // lane 0 always self-run: the head start (counted)

    // ---- the merge: build both output slots per frame, adopting landed
    // worker buffers, self-completing any lane that missed ----
    const MixLaneOut* Lc  = &g_mixSelf[0];
    const MixLaneOut* L5  = nullptr;
    const MixLaneOut* L6  = nullptr;
    const MixLaneOut* L6r = nullptr;
    const MixLaneOut* L7r = nullptr;
    int adopted = 0;                          // v9.3.1: lanes the crew landed in time
    if (crew && g_mixW[0].landed.load(std::memory_order_acquire) == tag) {
        Lc = &g_mixW[0]; ++adopted;           // the worker beat us: adopt
    }
    for (int lane = 1; lane < kMixLanes; ++lane) {
        const bool landed = crew &&
            g_mixW[lane].landed.load(std::memory_order_acquire) == tag;
        const MixLaneOut* src = landed ? &g_mixW[lane] : nullptr;
        if (landed) ++adopted;
        else { mixCrewLane(j, lane, g_mixSelf[lane]); ++g_mixCrewAssists; src = &g_mixSelf[lane]; }
        switch (lane) {
            case 1: L5 = src; break;
            case 2: L6 = src; break;
            case 3: L6r = src; break;
            case 4: L7r = src; break;
        }
    }
    // v9.3.1: meter the round -- the adaptive skip's verdict (and the log's
    // honesty: adopts vs assists tells you whether the crew ever wins here)
    if (crew) {
        g_mixCrewAdopted += adopted;
        if (adopted >= 2) g_mixCrewMissStreak = 0;
        else if (++g_mixCrewMissStreak >= kMixCrewArms) {
            g_mixCrewSkips += kMixCrewArms;   // the cooldown window: kMixCrewArms rounds of pure serial
            g_mixCrewCool   = kMixCrewArms;   // then re-arm (a busy machine probes periodically)
        }
    }

    // the two output sums, the ORIGINAL expression order (bit-exactness):
    //   with the center fold:   o[0] = gL*f[0] + lfe + cf + gRL*r6 + gSL*s5 - 0.5f*gSR*s6
    //                           o[1] = gR*f[1] + lfe + cf + gRR*r7 + gSR*s6 - 0.5f*gSL*s5
    //   without:                o[0] = gL*f[0] + lfe + gRL*r6 + gSL*s5 - 0.5f*gSR*s6
    //                           o[1] = gR*f[1] + lfe + gRR*r7 + gSR*s6 - 0.5f*gSL*s5
    // (s5/s6 fall back to the RAW sample when the SCAN said dead -- the
    // serial ternary, lane by lane; a dead bass lane does not read the
    // worker's stale terms)
    // v9.6.0: the lfe term runs through THE PSYCHOACOUSTIC LFE CHAIN
    // (lfePsyRun, leg 0's state) -- the 3-inch-driver HP + the missing-
    // fundamental boosts + the mud scoop, hardcoded (see g_lfe). The
    // chain is applied to the PRE-gain sample so the gain knob scales
    // the shaped bass, not the other way around. The LFE lane's own
    // silence contract: the switch's skipMix flushes the chain on an
    // all-zero block; a nonzero block runs every sample (the same
    // discipline the surround-bass lanes use).
    if (g_centerFold) {
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRun(0, f[3]);
            const float cf  = cLive ? gC * Lc->term[i] : 0.0f;
            const float s5  = (g_sbeq.on && slLive) ? L5->term[i] : f[4];
            const float s6  = (g_sbeq.on && srLive) ? L6->term[i] : f[5];
            o[0] = gL * f[0] + lfe + cf + gRL * L6r->term[i] + gSL * s5 - 0.5f * gSR * s6;
            o[1] = gR * f[1] + lfe + cf + gRR * L7r->term[i] + gSR * s6 - 0.5f * gSL * s5;
        }
    } else {
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            float* o = chunk + i * kOutCh1;
            const float lfe = gLfe * lfePsyRun(0, f[3]);
            const float s5  = (g_sbeq.on && slLive) ? L5->term[i] : f[4];
            const float s6  = (g_sbeq.on && srLive) ? L6->term[i] : f[5];
            o[0] = gL * f[0] + lfe + gRL * L6r->term[i] + gSL * s5 - 0.5f * gSR * s6;
            o[1] = gR * f[1] + lfe + gRR * L7r->term[i] + gSR * s6 - 0.5f * gSL * s5;
        }
    }

    // ---- commit the lane states back to the single-owner globals ----
    g_sbeq.z1L = L5->sbZ1L; g_sbeq.z2L = L5->sbZ2L;
    g_sbeq.z1R = L6->sbZ1R; g_sbeq.z2R = L6->sbZ2R;
    memcpy(g_rcomb.bufL, L6r->rcBufL, sizeof(g_rcomb.bufL));
    memcpy(g_rcomb.bufR, L7r->rcBufR, sizeof(g_rcomb.bufR));
    g_rcomb.idx = L6r->rcIdx;                  // the shared cursor: both comb lanes counted the same steps
    g_cvc = Lc->cvc;
    g_cvcMask = Lc->mask;
}

// ----------------------------------------------------------------- mixer ----
// v6.5: whole-BLOCK mix with the ini gains hoisted into locals. Every
// per-frame FP op is unchanged (multiply + add, never FMA -- -ffp-contract
// off) so the mix is bit-identical to v6.4 (harness-proven). v8.4.0: the
// discrete-LFE branch is RETIRED with the lfe_fold toggle -- the fold (the
// confirmed routing) is the only path and its FP ops are untouched.
// v8.4.0 THE REAR LEGS + v8.4.6 THE SIDE FOLD; v8.4.11 THE ONE REAR LEG:
// out1's 5.1 side slots are DRIVEN SILENCE -- the cable's rear pair (ch7 RL
// / ch8 RR of the VAC 8ch map: 1L 2R 3C 4LFE 5SL 6SR 7RL 8RR) plays on ONE
// stereo leg: leg3's LEFT output = gain_rl * ch7, its RIGHT output =
// gain_rr * ch8, the leg2 pattern (one source per output). v8.4.6: the
// SIDES (ch5 SL / ch6 SR -- the slots a 5.1 movie's surround lands on)
// FOLD onto their same-side rear OUTPUT at that side's gain: out L =
// gain_rl*(ch7 + ch5), out R = gain_rr*(ch8 + ch6); out1's side slots stay
// hard 0.0f so the sides never play anywhere but the rears. A rear leg
// with an EMPTY device never runs -- empty in = empty out (stereo content
// plays with silent rears; that is the truth), and an empty leg3 takes its
// side fold down with it. A 5.1 movie (surround on ch5/ch6) plays its
// surround on the rear speakers natively now. v9.1.0: BOTH statements lose
// their absoluteness -- the sides ALSO fold onto the mains (the super-wide
// split: the phase trick at 60% on leg1, the rear device's side fold at
// 60%), and on an EMPTY leg3 the rears' own fold runs through a 0.51 ms
// comb (the EQ-APO rear effect, built in). See the v9.1.0 changelog above.
static void mixBlock(int idx, const float* sc, float* chunk, size_t n) {
    if (idx == 0) {
        // v8.4.23 leg1 = THE MASKED STEREO COPY: the chunk arrives with
        // everything but ch1/ch2 (+ch4 for the confirmed LFE fold, +ch3
        // when the center fold is active on an empty leg2) already zeroed
        // by the first mask, and the output is the SECOND mask -- stereo
        // L+R only, exactly two slots per frame. No 6ch layout, no driven-
        // silence slots, no channel conversion anywhere downstream: there
        // is no upmix risk by construction.
        const float gL = g_cfg.gainL, gR = g_cfg.gainR, gLfe = g_cfg.gainLfe;
        // v8.4.26/27 THE REAR + SURROUND FOLD (leg3 empty): the rears (ch7
        // RL, ch8 RR) fold to their own sides -- their own specific type,
        // now THROUGH THE 0.51 ms REAR COMB below (v9.1.0). The surrounds
        // (ch5 SL, ch6 SR) fold WIDE -- the
        // matrix-encoding phase trick: each surround feeds its own side
        // in-phase and the opposite side INVERTED at half gain, so the
        // surround pushes outward instead of smearing the front image.
        const float gRL = g_rearFold ? g_cfg.gainRl : 0.0f;
        const float gRR = g_rearFold ? g_cfg.gainRr : 0.0f;
        // v9.1.0 THE SUPER-WIDE SPLIT: the surround fold runs in BOTH cases
        // now -- FULL gain on an empty leg3 (the pure 2.1 simulation), and
        // 60% when a real rear device carries most of the work (the same
        // 60% rides the rear device's own side fold below -- surround plays
        // on BOTH at once, with the phase trick, the full super-wide
        // effect).
        const float gSL = g_rearFold ? g_cfg.gainSl : g_cfg.gainSl * kSurroundSplit;
        const float gSR = g_rearFold ? g_cfg.gainSr : g_cfg.gainSr * kSurroundSplit;
        // v8.5.1 THE SURROUND BASS RESTORE: the fold's surround lanes run
        // through the peaking biquad FIRST (surround_bass_gain dB @
        // surround_bass_freq, from the ORIGINAL pre-trick samples -- the
        // SAME filter feeds both fold paths, own side and cross, so the
        // matrix ratios stay exact). The center EQ's silence contract, per
        // LANE: a block whose surround lane is all-zero RESETS that lane's
        // filter instead of feeding it (a biquad fed zeros still rings; a
        // silent lane must contribute exactly zero -- g * 0 = 0, the fold's
        // bit-exactness). Nonzero lanes run every sample, internal zeros
        // included.
        bool slLive = false, srLive = false;
        // v9.1.0: the surround lanes feed leg1 in BOTH cases now -- the
        // bass filter's scan drops the g_rearFold condition.
        if (g_sbeq.on) {
            for (size_t i = 0; i < n; ++i) {
                if (sc[i * kInCh + 4] != 0.0f) slLive = true;
                if (sc[i * kInCh + 5] != 0.0f) srLive = true;
                if (slLive && srLive) break;
            }
            if (!slLive) { g_sbeq.z1L = 0.0f; g_sbeq.z2L = 0.0f; }
            if (!srLive) { g_sbeq.z1R = 0.0f; g_sbeq.z2R = 0.0f; }
        }
        // v9.1.0 THE REAR COMB: the rear lanes gate themselves (the center
        // EQ's silence contract, lane by lane) -- a dead lane RESETS its
        // comb line and contributes exactly zero; the live lanes run the
        // 0.51 ms comb below. REAR CHANNELS ONLY, EMPTY LEG3 ONLY (the
        // scan is gated on g_rearFold; a real rear device never combs).
        bool rlLive = false, rrLive = false;
        if (g_rearFold) {
            for (size_t i = 0; i < n; ++i) {
                if (sc[i * kInCh + 6] != 0.0f) rlLive = true;
                if (sc[i * kInCh + 7] != 0.0f) rrLive = true;
                if (rlLive && rrLive) break;
            }
            if (!rlLive) memset(g_rcomb.bufL, 0, sizeof(g_rcomb.bufL));
            if (!rrLive) memset(g_rcomb.bufR, 0, sizeof(g_rcomb.bufR));
        }
        const bool combAdv = g_rearFold && (rlLive || rrLive);
        // v9.3.0: the center's liveness scan, then THE MIX CREW carries the
        // filter lanes (or the same code runs inline -- mixCrewLeg1 IS the
        // serial mix when the crew is off/short/small, one path, no drift).
        bool cLive = false;
        if (g_centerFold)
            for (size_t i = 0; i < n; ++i)
                if (sc[i * kInCh + 2] != 0.0f) { cLive = true; break; }
        if (!cLive && g_centerFold) centerVirtualFlushZ();   // the silence contract, unchanged
        mixCrewLeg1(gL, gR, gLfe, gRL, gRR, gSL, gSR, g_cfg.gainCenter, cLive,
                    slLive, srLive, rlLive, rrLive, combAdv, sc, chunk, n);
    } else if (idx == 1) {
        // v6.0 EXPLICIT CENTER ISOLATION: the out2 copy of the block READS
        // ONLY ch3 -- every other channel is muted by never being touched,
        // so out2 can never be a clone of the program audio.
        const float gC = g_cfg.gainCenter;
        // v9.1.4 LEG4: the LFE fold -- gain_lfe * ch4 rides BOTH of this
        // leg's outputs when leg4 targets leg2. The silence contract holds
        // for the CENTER lane: a dead ch3 resets the EQ and still passes
        // the bass. Idle (no leg4) the ops are untouched -- bit-exact.
        const float lfe4g = (g_lfeFoldLeg == 1) ? g_cfg.gainLfe : 0.0f;
        if (g_ceq.on) {
            // v6.5.18: peaking EQ on the center sample, BEFORE the gain. A
            // bit-zero ch3 block RESETS the filter instead of feeding it (a
            // biquad fed zeros still rings; the gate contract says a gated
            // block emits NOTHING). Nonzero blocks run every sample through
            // the filter, internal zeros included.
            bool allZero = true;
            for (size_t i = 0; i < n; ++i)
                if (sc[i * kInCh + 2] != 0.0f) { allZero = false; break; }
            if (allZero) {
                g_ceq.z1 = 0.0f;
                g_ceq.z2 = 0.0f;
                for (size_t i = 0; i < n; ++i) {
                    float c = 0.0f;
                    if (lfe4g != 0.0f) c = lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);   // v9.1.4 + v9.6.0: the LFE rides a dead center, through the psychoacoustic chain
                    chunk[i * 2 + 0] = c;
                    chunk[i * 2 + 1] = c;
                }
            } else {
                for (size_t i = 0; i < n; ++i) {
                    const float x = sc[i * kInCh + 2];
                    const float y = g_ceq.b0 * x + g_ceq.z1;
                    g_ceq.z1 = g_ceq.b1 * x - g_ceq.a1 * y + g_ceq.z2;
                    g_ceq.z2 = g_ceq.b2 * x - g_ceq.a2 * y;
                    float c = gC * y;
                    if (lfe4g != 0.0f) c += lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);   // v9.1.4 + v9.6.0: the fold rides the same sum, through the chain
                    // the boost can push past full scale; the v9.6.0 soft
                    // knee replaces the old hard clamp (the same curve the
                    // device layer applies a moment later -- self-contained,
                    // but gentle on the peaks now)
                    c = softKnee(c);
                    chunk[i * 2 + 0] = c;
                    chunk[i * 2 + 1] = c;
                }
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                float c = gC * sc[i * kInCh + 2];
                if (lfe4g != 0.0f) c += lfe4g * lfePsyRun(1, sc[i * kInCh + 3]);   // v9.1.4 + v9.6.0
                chunk[i * 2 + 0] = c;
                chunk[i * 2 + 1] = c;
            }
        }
    } else {
        // v8.4.0 THE REAR LEGS; v8.4.11 THE ONE REAR LEG: ONE stereo device
        // carries both rears -- the leg2 pattern minus the fingerprint
        // guard and the chime (a rear has no upmix fingerprint to guard;
        // v8.4.5: the lane gates and the universal keep-alive ride it from
        // the switch/device layers). The gain multiplies are the ONLY ops:
        // g * 0 = 0, so a silent cable channel stays bit-zero silence, and
        // a gated lane contributes exactly zero to the sum. v8.4.6 THE
        // SIDE FOLD: each output's SAME-SIDE side channel appends AFTER
        // the rear term, riding that side's gain (one calibrated knob per
        // speaker): out L = gain_rl*ch7 + gain_rl*ch5, out R = gain_rr*ch8
        // + gain_rr*ch6. g*0 = 0 and x + 0 = x, so a silent side lane
        // leaves the bytes bit-identical; the switch layer skips the whole
        // mix only when ALL FOUR lanes are all-zero (each lane's gate is
        // its own, above).
        const float gRL = g_cfg.gainRl, gRR = g_cfg.gainRr;
        // v9.1.0 THE SUPER-WIDE SPLIT: the sides ride the rear device at 60%
        // (the mains carry their own 60% with the phase trick above -- the
        // full super-wide effect, both at once). The REAR term keeps its
        // full knob: the dedicated speaker does most of the work. The rears
        // NEVER comb here -- the 0.51 ms comb is the empty-leg3 fold only.
        // v9.1.4 LEG4: the LFE fold -- gain_lfe * ch4 (0-based 3) adds to
        // both outputs, the sub's channel riding the same device as the
        // rears/surround. Idle the ops are untouched -- bit-exact.
        const float gLfe4 = (g_lfeFoldLeg == 2) ? g_cfg.gainLfe : 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const float* f = sc + i * kInCh;
            chunk[i * 2 + 0] = gRL * f[kRearLCh] + kSurroundSplit * gRL * f[kSideLCh];   // rear L ch7 + side L ch5 at 60%
            chunk[i * 2 + 1] = gRR * f[kRearRCh] + kSurroundSplit * gRR * f[kSideRCh];   // rear R ch8 + side R ch6 at 60%
            if (gLfe4 != 0.0f) {
                const float lfe = gLfe4 * lfePsyRun(2, f[3]);   // v9.1.4 + v9.6.0: through the psychoacoustic chain
                chunk[i * 2 + 0] += lfe;
                chunk[i * 2 + 1] += lfe;
            }
        }
    }
}

// ---- v6.6.9: silence compression -------------------------------------------
// TRUE bit-zero test, two frames per word: every sample must be the LITERAL
// +0.0f bit pattern (a == 0.0f compare would also match -0.0f, whose mix
// output carries the sign). Scratch always holds whole ring frames, so the
// word count is exact; the loop bails at the first nonzero word.
static inline bool bitZero8(const float* p, size_t n) {
    unsigned long long w;
    const size_t nw = n * (size_t)(kInCh / 2);
    for (size_t i = 0; i < nw; ++i) {
        memcpy(&w, p + i * 2, sizeof(w));
        if (w) return false;
    }
    return true;
}

// ---- v7.0.0: the 120 BPM tempo tick (the sync test) ------------------------
// v9.5.9 THE EXTERNAL TICK WAV -- the same tick, one latency for every
// device (field-directed: "I strictly require that there be consistent
// latency across devices, and that tick test code that currently
// exists isn't cutting it"). The v7.0.0 injection was a MEASUREMENT
// tool -- it summed the same samples at the same capture-seq position
// on every leg BY DESIGN with "no latency compensation -- the flam IS
// the data", so per-device delay differences were the POINT; they can
// never be consistent. The test is now a REAL FILE: 48 kHz, 8ch,
// 16-bit PCM, the same 1500 Hz / 7.5 ms / 0.3 amplitude / 120 bpm / 8
// beats tick on ch1-4 (FL/FR/FC/LFE -- exactly what the mask-copy-mask
// fan-out keeps: leg1 ch1+ch2 (+ch4 for the LFE fold), leg2 ch3),
// ch5-8 digital silence (an empty rear leg folds nothing, the mask
// strips nothing). Played by the associated player through the system
// graph: ONE submission, ONE shared-mode mixer, every device on the
// same timeline -- consistent latency is the property of the path,
// not a knob to trim.
static std::atomic<long long> g_tickSeq0{-1};      // RETIRED (v9.5.9): the
                                                 // injection anchor -- kept as a
                                                 // tombstone; never armed now
static std::atomic<unsigned long long> g_tickEndMs{0};   // RETIRED (v9.5.9):
                                                 // the 4 s auto-end -- the
                                                 // player owns playback now
// v9.6.3: the burst is 0 dBFS -- peak-normalized to 1.0 (the old 0.3
// pre-scale made a -10.5 dB test file; the field wants the tick generated
// at full scale).
static constexpr size_t kTickPeriod = 24000;       // 500 ms @ 48 kHz = 120 bpm
static constexpr size_t kTickCount  = 8;           // 8 beats = 4 s, then it stops

// Generate the WAV if it does not exist yet. Returns the full path (or
// empty on a write failure -- the caller reports it and does NOT open).
static std::string tickWavPath(const char* iniDir) {
    // v9.6.3: the -0db suffix versions the generator -- the old 0.3-scale
    // file (twinspeak-tick.wav, -10.5 dBFS) is a DIFFERENT name, so the
    // existence gate generates the 0 dBFS file fresh on every machine
    // instead of re-opening a stale quiet copy (the field's "generated at
    // 0 db" must reach the disk even where the old file exists).
    return std::string(iniDir && *iniDir ? iniDir : ".") + "\\twinspeak-tick-0db.wav";
}

static bool tickWavWrite(const std::string& path) {
    const size_t nBurst = 360;                     // 7.5 ms @ 48 kHz
    const size_t nTail  = 4800;                    // 100 ms of silence after the last beat
    const size_t nFrames = kTickCount * kTickPeriod + nTail;
    const size_t nCh     = 8;                      // the capture cable's own width
    const unsigned dataBytes = (unsigned)(nFrames * nCh * 2);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    unsigned char hdr[44];
    auto wr32 = [&](unsigned off, unsigned v) { for (int b = 0; b < 4; ++b) hdr[off + b] = (unsigned char)((v >> (8 * b)) & 0xFF); };
    auto wr16 = [&](unsigned off, unsigned v) { for (int b = 0; b < 2; ++b) hdr[off + b] = (unsigned char)((v >> (8 * b)) & 0xFF); };
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr +  0, "RIFF", 4);  wr32(4, 36 + dataBytes);
    memcpy(hdr +  8, "WAVE", 4);
    memcpy(hdr + 12, "fmt ", 4);  wr32(16, 16);
    wr16(20, 1);                    // PCM
    wr16(22, (unsigned)nCh);        // 8 channels
    wr32(24, kSampleRate);          // 48000
    wr32(28, (unsigned)(kSampleRate * nCh * 2));  // byte rate
    wr16(32, (unsigned)(nCh * 2));  // block align
    wr16(34, 16);                   // bits per sample
    memcpy(hdr + 36, "data", 4);  wr32(40, dataBytes);
    fwrite(hdr, 1, sizeof(hdr), f);
    // v9.6.3 0 dBFS: the burst is generated at unit envelope and then
    // NORMALIZED by its measured peak (the exact 1.0 range the field
    // asked for -- a fixed pre-scale could clip the int16 ceiling or land
    // off-peak; the normalizer guarantees the file's peak is exactly
    // 32767). The shape is unchanged: 1500 Hz x 2 ms decay, 7.5 ms long.
    double peak = 0.0;
    for (size_t ph = 0; ph < nBurst; ++ph) {
        const double s = sin(kTwoPi * 1500.0 * (double)ph / (double)kSampleRate)
                       * exp(-(double)ph / (double)kSampleRate / 0.002);
        const double a = s < 0.0 ? -s : s;
        if (a > peak) peak = a;
    }
    const double burstScale = peak > 0.0 ? 1.0 / peak : 1.0;
    std::vector<short> row(nCh, 0);
    for (size_t fr = 0; fr < nFrames; ++fr) {
        const size_t ph = fr % kTickPeriod;
        const double s  = (ph < nBurst)
            ? burstScale * sin(kTwoPi * 1500.0 * (double)ph / (double)kSampleRate)
                        * exp(-(double)ph / (double)kSampleRate / 0.002)
            : 0.0;
        double v = s * 32767.0;
        if      (v >  32767.0) v =  32767.0;   // the clamp is belt-only (the
        else if (v < -32768.0) v = -32768.0;   //  normalizer already peaks at 1.0)
        const short pcm = (short)(s >= 0.0 ? v + 0.5 : v - 0.5);
        // ch1-4 = FL/FR/FC/LFE (the fan-out's kept channels), ch5-8 = 0
        for (int c = 0; c < 4; ++c) row[c] = pcm;
        for (int c = 4; c < (int)nCh; ++c) row[c] = 0;
        fwrite(row.data(), sizeof(short) * nCh, 1, f);
    }
    fclose(f);
    return true;
}

// ----------------------------------------------------------------- pacing --
// (v6.5.7's kTick500us / v8.1.0's kTick100ns one-shot timer constants are
// REMOVED in v9.0.1 with the WDM-KS pacer -- their only consumer was the KS
// deadline poll. WASAPI's own event paces the device threads now.)

// (v9.0.1: THE WDM-KS SECTION IS REMOVED WHOLE -- ksuser pin creation, the
// WaveRT looped-buffer allocation, the position-register mapping, the
// enumeration, the pacing thread and the lapse guard. WASAPI exclusive is
// the one transport; see the v9.0.1 changelog at the top of this file.)

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
static std::string lower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = (char)tolower((unsigned char)c);
    return r;
}
static bool containsCI(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(hay).find(lower(needle)) != std::string::npos;
}
static bool isOff(const std::string& v) {
    std::string l = lower(v);
    return l == "off" || l == "0" || l == "no" || l == "false";
}

static void writeTemplate(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f,
        "; twinspeak v9.0.1 config -- BIT-EXACT ASIO-strict engine: out1 = L/R + LFE fold,\n"
        "; out2 = center ONLY, out3 = the rear pair ON ONE DEVICE + the v8.4.6 side\n"
        "; folds (ch5 onto the left output, ch6 onto the right; optional; an EMPTY\n"
        "; device keeps the rears silent), no resampler anywhere.\n"
        "; v8.1.0 THE STRIPPED PATH: no out rings, no pumps, no capture-burst\n"
        "; accounting -- the buffer switch pops the capture fan-out ring\n"
        "; directly and mixes inline (v9.0.1: the WASAPI exclusive event\n"
        "; paces every switch; WDM-KS is gone).\n"
        "; cap_ms / ring1_ms / ring2_ms are read-and-ignored.\n"
        "\n"
        "; v8.2.0: out1ms / out2ms (and the legacy buffer_size alias) are\n"
        "; read-and-ignored too -- the WASAPI device period is an engine\n"
        "; constant now (v9.0.1: 128 fr x 3, the constant frame request).\n"
        "; v8.3.0: volume_follow, drift_correct_ms, drift_interval_ms and\n"
        "; deep_resync_min joined them -- hardcoded from the fielded ini\n"
        "; (on / 5 / 5000 / 30). The knobs that are left: the delays + the\n"
        "; rear offsets below, the gains, the EQ and the chime.\n"
        "; v8.4.0: lfe_fold joined them too -- the fold is the confirmed\n"
        "; routing, built in; gain_lfe below still scales it. v8.4.0 also\n"
        "; adds THE REAR LEGS: output_device3, offset3_ms and gain_rl/gain_rr\n"
        "; (an EMPTY rear device keeps the rears silent). v8.4.11: ONE rear\n"
        "; device carries BOTH rears (the old output_device4/offset4_ms were\n"
        "; read-and-ignored through v9.1.3). v9.1.4: output_device4 is BACK --\n"
        "; leg4 NEVER opens a device: its needle must match a leg that is\n"
        "; already playing, and THAT leg's outputs gain gain_lfe*ch4 (LFE).\n"
        "; offset4_ms stays retired.\n"
        "; v9.1.0: the rears' fold to the mains (empty leg3) runs through a\n"
        "; 0.51 ms comb -- the EQ-APO rear effect, built in. A REAL leg3\n"
        "; splits the surround 60/60: the mains carry it with the phase\n"
        "; trick AND the rears carry it natively, both at 60%.\n"
        "; v9.1.1: an EMPTY center device folds ch3 onto the mains through a\n"
        "; virtual 0-degree center -- crosstalk cancellation + an HRTF\n"
        "; convolution (the phantom's acoustic comb is pre-notched and the\n"
        "; image externalizes).\n"
        "\n"
        "; ALIGNMENT DELAY (v6.1): delay1_ms / delay2_ms push ONE leg's output\n"
        "; later by whole milliseconds -- a BIT-EXACT ring delay: the leg's ring\n"
        "; target grows, the samples leave it later, nothing is resampled or\n"
        "; regenerated. Put the delay on whichever leg arrives EARLY:\n"
        ";   * the center speaker's USB path (amp + DSP) lags the mains -> raise\n"
        ";     delay1_ms so out1 waits for it;\n"
        ";   * the center leg runs early instead -> raise delay2_ms.\n"
        "; The banner prints each leg's 'est path' -- start at the printed\n"
        "; difference between the two legs, then trim by ear in 1-2 ms steps.\n"
        "; (The S5's own amp latency is OUTSIDE the printed path -- only the ear\n"
        "; can see it.) Each ms costs 1 ms of latency on that leg only.\n"
        "delay1_ms = 0\n"
        "delay2_ms = 0\n"
        "offset3_ms = 0\n"
        "\n"
        "; LATENCY (v9.6.6): latency_ms is the ring depth (in ms, ON TOP of the\n"
        "; delay prefills above) the packet servo holds on every leg -- the\n"
        "; engine's own jitter-buffer latency. The v9.6.5 default was the device\n"
        "; buffer + the burst floor (24 ms); the sim table against the VAC's\n"
        "; ~10.5 ms quanta: 16 = artifact-free, 14 = ~19 fr/s held tails,\n"
        "; 12 = ~23, 10 = ~50 (a 1-3 frame repeat at callback edges -- ~1 ms of\n"
        "; repeated audio per second, inaudible class). Clamped so one engaged\n"
        "; span always fits; below ~10 the real lever is the VAC's own cadence.\n"
        "latency_ms = 10\n"
        "\n"
        "; v6.6.8: exclusive (WASAPI, both legs), capture_exclusive and\n"
        "; align_modes are part of the engine now -- ALWAYS ON, no ini key.\n"
        "; Both legs open WASAPI-exclusive together (a driver refusal reopens\n"
        "; BOTH shared so device buffering stays identical) and the VAC capture\n"
        "; pin is taken exclusive with a logged shared fallback. Exclusive\n"
        "; bypasses the Windows volume slider -- that is what volume_follow\n"
        "; exists for. (pin_outputs is part of the engine now -- ALWAYS ON.)\n"
        "\n"
        "; Fold the cable's LFE onto FL/FR at gain_lfe -- the CONFIRMED routing\n"
        "; (\"LFE is mixed fully into the left and right channels\"). The sub is\n"
        "; not discrete; it lives inside the front channels. v8.4.0: the fold\n"
        "; is BUILT IN -- always on, no key (a stale lfe_fold line in an old\n"
        "; ini loads clean and is ignored); gain_lfe below still scales it.\n"
        "\n"
        "; v8.4.1 THE CENTER FOLD: an EMPTY output_device2 (no center device)\n"
        "; is LEGAL -- leg2 never opens, and the center channel (ch3) FOLDS\n"
        "; onto leg1's FL/FR at gain_center, exactly the LFE fold's pattern:\n"
        "; FL = gain_l*L + gain_lfe*LFE + gain_center*C, FR the mirror. The\n"
        "; center upmix guard rides the fold too -- a stereo source's phantom\n"
        "; FC (a*FL + b*FR, filled in by the Windows engine at the cable's\n"
        "; playback side) is ZEROED out of the fronts immediately (v8.4.11:\n"
        "; no fade -- the zeroing renders the moment the fingerprint is\n"
        "; measured), so it can never double onto FL/FR; genuine 5.1 center\n"
        "; always plays. A\n"
        "; NON-empty output_device2 that matches no device is still a hard\n"
        "; error. The center EQ is out2-only: with the fold active it does\n"
        "; not apply (the fold is a plain gain_center sum).\n"
        "\n"
        "; v8.4.0 THE REAR LEGS + v8.4.6 THE SIDE FOLD; v8.4.11 THE ONE REAR\n"
        "; LEG: ONE stereo device carries the cable's rear pair -- ch7 (RL)\n"
        "; and ch8 (RR) -- with the SIDES folded onto their same-side output:\n"
        "; out L = gain_rl * (ch7 + ch5), out R = gain_rr * (ch8 + ch6) --\n"
        "; the side (ch5 SL / ch6 SR, the slots a 5.1 movie's surround lands\n"
        "; on) rides its same-side rear output at that side's gain, each\n"
        "; lane gated BY ITSELF (see CENTER PRESENCE below); a 7.1 movie\n"
        "; sums sides and backs on each rear output.\n"
        "; offset3_ms stays the leg's bit-exact delay (offset4_ms is retired\n"
        "; with the merge, read-and-ignored). An EMPTY device (as shipped\n"
        "; below) keeps the rears SILENT -- no error, no output: empty in =\n"
        "; empty out, the truth, and an empty leg3 takes its side fold down\n"
        "; with it. out1's 5.1 side slots stay DRIVEN SILENCE, hardcoded --\n"
        "; the sides never play out1, they ride the rears ONLY. A 5.1\n"
        "; movie's surround now plays the rear speakers natively.\n"
        "\n"
        "; Substring match against device names (see: twinspeak --list).\n"
        "; v8.4.0: the rear leg -- output_device3 EMPTY (as shipped) keeps the\n"
        "; rears silent; fill it when the rears get their own device (ONE\n"
        "; device carries both -- v8.4.11).\n"
        "; v8.4.1: output_device2 may stay EMPTY too -- the center then folds\n"
        "; onto leg1's FL/FR at gain_center (see THE CENTER FOLD above).\n"
        "; v9.4.0 OUTPUT-AS-SOURCE: input_is_output = on (the default, and\n"
        "; the only thing the picker offers) means input_device names a\n"
        "; RENDER endpoint -- e.g. \"CABLE Input\" for Virtual Audio Cable\n"
        "; by VB -- and that output becomes the SOURCE: its data is read (a\n"
        "; one-way loopback of that one endpoint; nothing is written back,\n"
        "; so no echo) and routed to the legs by channel, exactly as the\n"
        "; capture path did. The picker lists OUTPUTS only, plain names.\n"
        "; off = capture endpoints (hand-typed; the picker does not offer\n"
        "; them).\n"
        "input_is_output = on\n"
        "; v9.5.0 PACKET MODE: on (default) = every leg corrects clock drift\n"
        "; EVERY packet (a sub-0.1% rate bend -- the ring never runs dry,\n"
        "; nothing clicks) and a device set to a non-48k rate is resampled\n"
        "; BY THE ENGINE (Hermite) to exactly that rate; matched clocks ride\n"
        "; the bit-exact path unchanged. off = the v9.4.0 warden discipline.\n"
        "packet_mode = on\n"
        "; v9.6.1 THE AUDIO CLOCK: which leg every OTHER leg syncs its play\n"
        "; boundary to -- the reference all the delays are measured against.\n"
        "; leg1 (default -- the Realtek, the proven master), leg2, leg3, or\n"
        "; off (every leg independent). The sync compensates each leg's own\n"
        "; delay_ms inside the metric (your alignment offsets are preserved,\n"
        "; never ground away) and works in both packet and warden modes.\n"
        "audio_clock = leg1\n"
        "input_device   = Line 1\n"
        "output_device1 = Realtek\n"
        "output_device2 = Xtream\n"
        "output_device3 =\n"
        "\n"
        "; optional mixes (gain_lfe = the LFE fold gain onto FL/FR; 1.0 = a\n"
        ";                    unity fold; gain_rl/gain_rr scale the rear legs\n"
        ";                    AND their v8.4.6 side folds; gain_center scales\n"
        ";                    ch3 -- out2's mix, and the leg1 fold when\n"
        ";                    output_device2 is EMPTY)\n"
        "gain_l = 1.0\n"
        "gain_r = 1.0\n"
        "gain_rl = 1.0\n"
        "gain_rr = 1.0\n"
        "gain_sl = 1.0\n"
        "gain_sr = 1.0\n"
        "gain_lfe = 0.4\n"
        "gain_center = 1.0\n"
        "\n"
        "; CENTER DIALOGUE EQ (v6.5.18): an opt-in peaking boost on the center\n"
        "; channel, applied ONLY to out2 (the center speaker). Built for exactly\n"
        "; one job: lifting dialogue presence without touching the mains. It\n"
        "; CANNOT be done with Equalizer APO on the legs -- exclusive WASAPI\n"
        "; bypasses the shared-mode engine chain the APO rides on.\n"
        "; center_eq = off keeps out2 bit-exact (the default). When on:\n"
        ";   center_eq_freq -- the peak's center in Hz. Dialogue presence and\n"
        ";     intelligibility live around 1.5-3 kHz (v8.4.27: the field pick is\n"
        ";     287 Hz).\n"
        ";   center_eq_gain -- boost in dB. +2..+4 subtle, +6 obvious; the path\n"
        ";     clamps at full scale and gain_center stacks on top, so loud\n"
        ";     center peaks may clip first -- lower gain_center if they do.\n"
        ";   center_eq_q    -- sharpness. 0.7-1.0 = broad musical bump; 2+ = a\n"
        ";     narrow spike (harsh faster).\n"
        "center_eq = off\n"
        "center_eq_freq = 287\n"
        "center_eq_gain = 4.0\n"
        "center_eq_q = 0.8\n"
        "; v7.1.9 EQ SAVE SLOTS: five user slots replace the old built-in\n"
        "; presets. Left-click a slot applies it AND arms it; adjust the\n"
        "; sliders, press SAVE TO SLOT on the CENTER EQ page and the curve\n"
        "; + the EQ pill land in the armed slot (right-click a slot saves\n"
        "; straight into it) -- either way this file is spliced at once.\n"
        "; Slot 1 ships reserved with the dialogue curve below; a freq of 0\n"
        "; marks an empty slot.\n"
        "eq_slot1_on = on\n"
        "eq_slot1_freq = 387\n"
        "eq_slot1_gain = 3.5\n"
        "eq_slot1_q = 0.30\n"
        "eq_slot2_on = off\n"
        "eq_slot2_freq = 0\n"
        "eq_slot2_gain = 0\n"
        "eq_slot2_q = 0\n"
        "eq_slot3_on = off\n"
        "eq_slot3_freq = 0\n"
        "eq_slot3_gain = 0\n"
        "eq_slot3_q = 0\n"
        "eq_slot4_on = off\n"
        "eq_slot4_freq = 0\n"
        "eq_slot4_gain = 0\n"
        "eq_slot4_q = 0\n"
        "eq_slot5_on = off\n"
        "eq_slot5_freq = 0\n"
        "eq_slot5_gain = 0\n"
        "eq_slot5_q = 0\n"
        "\n"
        "; SURROUND BASS RESTORE (v8.5.1): a peaking boost on the cable's\n"
        "; SURROUND channels (ch5 SL / ch6 SR), taken from their ORIGINAL\n"
        "; samples BEFORE the wide fold applies the matrix-encoding phase\n"
        "; trick (each surround in-phase on its own side, inverted at half\n"
        "; gain on the opposite side). The trick keeps the surround off the\n"
        "; front image, but the inverted copy partially CANCELS the\n"
        "; surround's own bass at the seat -- bass is omnidirectional and\n"
        "; the polarity survives the air path at these frequencies, so the\n"
        "; two speakers sum coherently to ~0.5x, a ~6 dB dip in the\n"
        "; surround's low band: THE HOLLOW. The boost reinforces the\n"
        "; surround's low band first so the cancellation starts from a\n"
        "; fuller signal; the matrix ratios themselves are untouched. It\n"
        "; rides the fold ONLY: the mains, center, LFE and rears are\n"
        "; untouched, and with a rear device set (leg3) the surround plays\n"
        "; natively with no trick -- the boost stays off there too.\n"
        "; surround_bass       -- on/off (default ON: the fold is built in\n"
        ";                        and ships hollow; off restores the\n"
        ";                        bit-exact fold).\n"
        "; surround_bass_freq  -- the peak's center in Hz (default 200).\n"
        "; surround_bass_gain  -- boost in dB (default 2.0). The fold's bass\n"
        ";                        dip is ~6 dB deep at the seat; +2 hands two\n"
        ";                        of those back (subtle), raise toward +6 to\n"
        ";                        fully even it out. Stacks with gain_sl /\n"
        ";                        gain_sr like the center EQ stacks with\n"
        ";                        gain_center.\n"
        "; surround_bass_q     -- sharpness (default 0.8, a broad musical\n"
        ";                        bump covering roughly 100-500 Hz).\n"
        "surround_bass = on\n"
        "surround_bass_freq = 200\n"
        "surround_bass_gain = 2.0\n"
        "surround_bass_q = 0.8\n"
        "\n"
        "; VOLUME (v9.5.1: volume_endpoint RETIRED): the Windows volume of\n"
        "; the cable input itself -- input_device's own render endpoint -- is\n"
        "; THE single master knob. twinspeak multiplies every captured frame\n"
        "; by it (MUTE included, v9.5.1: the loopback tap proved pre-volume),\n"
        "; so every leg tracks it identically. The endpoint is matched by\n"
        "; name: input_device first, then any 'Virtual Audio Cable' render\n"
        "; endpoint. If nothing matches, the banner prints EVERY render\n"
        "; endpoint with its state.\n"
        "; v7.0.0: pin_outputs is part of the engine now -- ALWAYS ON: both\n"
        "; endpoint volumes are pinned 100%% / unmuted while the engine runs,\n"
        "; EXCEPT a leg whose device IS the current default playback device:\n"
        "; that slider belongs to the user and is never written (v7.6.3).\n"
        "; v9.5.1: out2_first is RETIRED -- the center-first open order is part of\n"
        "; the engine now (the key is accepted and ignored on old files).\n"
        "\n"
        "; KEEP-ALIVE (v7.1.7: BUILT IN -- no keys, no UI; v8.4.5: UNIVERSAL):\n"
        "; EVERY output leg sums a sine on its driven slots every frame\n"
        "; (gated or not, silence or not) so no device ever sees digital\n"
        "; silence -- 20 Hz @ 0.1%% (0.001, -60 dBFS) since v8.4.5 (was 40 Hz\n"
        "; @ 0.5%% since v7.1.24): far below hearing, and a wobble every\n"
        "; amp's sleep timer treats as signal. A gated block (any lane:\n"
        "; ch3/ch7/ch8 all-zero, or the v8.4.6 side lanes ch5/ch6) is\n"
        "; PROGRAM silence -- the wobble rides on, the amp stays fed. The\n"
        "; watchdog reopens a failed leg automatically\n"
        "; whenever it comes back.\n"
        "; POST-MIX: the tone (and out2's chime) are summed in the OUTPUT\n"
        "; callbacks, after the mix -- they never enter the capture stream\n"
        "; an OBS capture records.\n"
        "\n"
        "; CHIMES (v6.2): the CenterFold startup signature is back, modernized.\n"
        "; The old jingle was a rising SQUARE fifth (G5 784 Hz -> D6 1174.66 Hz);\n"
        "; the modernized chime keeps the rising fifth but plays two short\n"
        "; TRIANGLE BLIPS in the low treble instead: C7 2093 Hz (42 ms) -> G7\n"
        "; 3136 Hz (72 ms), fast decay -- a blip, not a horn. It plays on the\n"
        "; CENTER speaker the moment the engine goes live, and again whenever\n"
        "; the watchdog brings out2 back (3 s cooldown). It is a UI cue, not\n"
        "; program audio: summed at the out2 device layer exactly like the\n"
        "; keep-alive, so volume_follow does NOT scale it -- and the chime is\n"
        "; out2-ONLY (out1 carries just the universal wobble, never the\n"
        "; chime). chime_gain is the blip\n"
        "; peak (0..1; 0.4 = clearly audible; lower it if the center speaker\n"
        "; runs hot). chimes = off restores the v6.1 silence.\n"
        "chimes = on\n"
        "chime_gain = 0.4\n"
        "\n"
        "; v6.6.8: background is part of the engine now -- ALWAYS ON. The\n"
        "; console detaches after a successful start and everything logs to\n"
        "; twinspeak.log next to this ini. Stop a background run with:\n"
        ";   taskkill /IM twinspeak.exe\n"
        "; Start it visible anyway with:   twinspeak --foreground\n"
        "\n"
        "; v6.6.8: yield_default is part of the engine now -- ALWAYS ON: when\n"
        "; the WINDOWS DEFAULT render endpoint is (or becomes) one of\n"
        "; twinspeak's leg devices, that leg's DAC is released so the app\n"
        "; playing to the default owns the hardware; the leg reopens by\n"
        "; itself once the default moves elsewhere AND the device is QUIET\n"
        "; (the log announces both directions -- 'legN YIELD').\n"
        "\n"
        "; v9.0.1: THE WDM-KS BACKEND IS REMOVED -- WASAPI EXCLUSIVE is the\n"
        "; one transport (miniaudio event mode, MMCSS \"Pro Audio\"). The\n"
        "; engine asks for a CONSTANT buffer size: 128 frames x 3 periods\n"
        "; (~2.67 ms a switch, ~375 switches/s, a 384-fr / 8.0 ms exclusive\n"
        "; buffer) on EVERY leg -- the v8.4.24 field-validated geometry, in\n"
        "; frames now instead of the 1 ms hint each driver rounded its own\n"
        "; way. The event-mode cushion (the two periods the DAC still holds\n"
        "; when the event fires, ~5.3 ms) equals the old KS write lead, so a\n"
        "; late service has the same margin before the DAC grazes the edge.\n"
        "; backend1/backend2 (and ks_period_frames / ks_periods) lines in an\n"
        "; old ini are read-and-ignored -- they load clean.\n"
        "\n"
        "; CLOCK SYNC (v6.0, ASIO-strict): the audio path is BIT-EXACT -- there\n"
        "; is no resampler and no pitch control anywhere in twinspeak. Clock\n"
        "; drift between the cable's virtual clock and each device crystal is\n"
        "; absorbed by two device-master rules at the buffer switch:\n"
        ";   * a buffer switch the ring cannot fill is an UNDERRUN: it is a\n"
        ";     clean dropout (v7.8.4, built in): the leg goes\n"
        ";     silent while the ring restarts from the freshest capture (see\n"
        ";     the UNDERRUN RULE block below) -- never a replay tile.\n"
        ";   * ring excess above the natural sawtooth (cable faster than device)\n"
        ";     is dropped OLDEST-first, at most once per 5 s per leg, logged.\n"
        "; The health line shows the measured offset ('off +N ppm', a 5-second\n"
        "; window over fully-flowing seconds -- burst-quiet and idle-clean; 'warm'\n"
        "; fills the first window after audio resumes). At crystal\n"
        "; level both events are minutes apart. If 'off' sits far from 0, the\n"
        "; one-shot hint prints the value -- enable Clock Correction for the\n"
        "; cable in the VAC Control Panel and trim it until 'off' reads ~0; a\n"
        "; bit-exact path + a corrected cable clock = a silent path forever.\n"
        "; v6.6.8: clock_sync is part of the engine now -- ALWAYS ON.\n"
        "\n"
        "; DRIFT WARDEN (v6.4) -- the timestamp system. Every capture burst is\n"
        "; stamped into a frame-interval ledger: each leg tracks the capture\n"
        "; sequence number of its play boundary, advanced by exactly the real\n"
        "; frames that cross it (pops, gated drops, warden skips; replays and\n"
        "; deliberate pads never advance it). The difference of the two\n"
        "; boundaries IS the measured delay between the two speakers, printed\n"
        "; every second as 'drift' on the health line -- pure frame arithmetic,\n"
        "; no clock involved, so it cannot lie. The drift column INCLUDES your\n"
        "; own delay1_ms/delay2_ms: at delay1_ms = 60 it reads about -65 (the\n"
        "; few-ms remainder is the legs' natural start asymmetry) -- that\n"
        "; offset IS the alignment your ear asked for, not a fault. The 'err'\n"
        "; column beside it is the distance from the calibrated baseline --\n"
        "; the number the warden acts on; err ~ +0.0 means the path is pinned.\n"
        "; For ~9 s after boot the warden\n"
        "; CALIBRATES: it averages the settled drift into a baseline (your\n"
        "; delay1_ms/delay2_ms calibration is inside that number). v8.1.0: the\n"
        "; warden is OBSERVE ONLY -- a drift that leaves the baseline by\n"
        "; >= 5 ms (v8.3.0: hardcoded, was drift_correct_ms) for 3 consecutive\n"
        "; seconds LOGS an OBSERVE line (at most once per 5 s -- hardcoded,\n"
        "; was drift_interval_ms) naming the drift and advising a delay trim\n"
        "; BY EAR. No skip, no pad, no hold exists; the stripped path plays\n"
        "; what capture delivers. Two honest limits:\n"
        ";   * the ledger sees the HOST pipeline only -- anything below the USB\n"
        ";     packetizer (the S5's own receiver FIFO / amp silicon) is\n"
        ";     invisible. If the drift column stays flat while your ears hear\n"
        ";     drift, the offset is device silicon and no host trigger exists --\n"
        ";     the log then proves exactly that.\n"

        "; v6.6.8: drift_guard is part of the engine now -- ALWAYS ON (the\n"
        "; ledger + the drift column were never optional anyway).\n"
        "; v8.3.0: drift_correct_ms is RETIRED with the key -- hardcoded\n"
        "; 5 ms (the OBSERVE band), from the fielded ini.\n"
        "\n"
        "; v8.3.0: drift_interval_ms is RETIRED with the key -- hardcoded\n"
        "; 5000 ms, the OBSERVE line's spacing, from the fielded ini. Also\n"
        "; (in v6.5.8): any device reopen (sleep/wake, USB re-enumeration) now\n"
        "; invalidates the drift baseline and re-arms it once the path settles\n"
        "; (~9 s: 5 s settle + a 4-sample average) -- a boot-time-only\n"
        "; baseline went stale against exactly those events.\n"
        "; v8.4.7 SLOW SYNC -> v8.4.20 THE REFERENCE IS LEG1: the mains are\n"
        "; an existing hardware device with a real crystal -- out2/out3 sync\n"
        "; their UNDELAYED boundaries to it (each leg subtracts its own\n"
        "; delay, v8.4.15), and LEG1's own ring depth is guarded at its\n"
        "; device-buffer anchor. A leg 5 ms late drops 240 frames (the\n"
        "; warden bite), a leg 5 ms early pads 240 held frames across\n"
        "; consecutive switches (the pad budget), at most one bite per 2 s.\n"
        "; The 16-frame nudge (v8.4.9) is retired: it chased the two rings'\n"
        "; capture-burst phase jitter ten skips a second (the center\n"
        "; crackle). creep is CORRECTED, never accepted, no baseline, and\n"
        "; no re-latch exists. No key, no UI row.\n"
        "\n"
        "; UNDERRUN RULE (v8.1.0, built in -- no key, no switch): a buffer\n"
        "; switch the raw ring cannot fully fill plays SILENCE for the hole\n"
        "; and counts it in the health line's 'short' column -- never a\n"
        "; repeated frame, never a replay tile, never a restart (v8.4.7: the\n"
        "; slow sync's one-frame pad is not a hole-filler -- it is a held\n"
        "; sample, rate-limited, holding the leg to out1): seams are gone by\n"
        "; construction, and what remains is the honest hole. 3 s of\n"
        "; sustained starvation (short switches every second) reopens the\n"
        "; leg fresh -- which also resets the device's own silicon. Capture\n"
        "; excess beyond the raw cap evicts the OLDEST frames (counted in\n"
        "; 'evict'), so the path can only ever run late -- never torn.\n"
        "\n"
        "; STALL RESYNC (v6.5.11, always on -- no ini key): if a leg starves\n"
        "; (an interrupt storm, a 100%% CPU hog) the shortfall rule counts it\n"
        "; ('short' climbs every second). Starvation lasting 3 consecutive\n"
        "; seconds reopens the leg fresh -- which also resets whatever the\n"
        "; device's own silicon accumulated during the storm. v8.4.10: every\n"
        "; reopen first discards the raw ring's backlog -- the leg resumes at\n"
        "; the freshest capture (see DEEP RESYNC).\n"
        "\n"
        "; (v9.0.1: the KS LAPSE GUARD note is removed with the WDM-KS pacing\n"
        "; thread it described -- WASAPI's event paces the device; there is\n"
        "; no looped register whose lap history could be lost.)\n"
        "\n"
        "; DEEP RESYNC (v6.5.12, optional): the S5's below-packetizer layer\n"
        "; (endpoint FIFO + amp silicon) can deepen silently over a long\n"
        "; session -- the drift ledger stays pinned while the center audibly\n"
        "; lags again. No host meter can see that layer; a scheduled fresh\n"
        "; reopen of the center leg re-primes it. Each resync is a brief\n"
        "; center gap and the warden re-arms ~9 s later; your delay1_ms\n"
        "; calibration holds across it. v8.3.0: hardcoded -- 30 min, the\n"
        "; long-movie setting (was deep_resync_min). v8.4.10: every reopen\n"
        "; first discards the raw ring's backlog -- while the leg was down\n"
        "; the ring filled to cap and eviction pinned its read position\n"
        "; ~170 ms behind the freshest capture, and a leg resumed from\n"
        "; there played a permanent delayed copy of the stream (the\n"
        "; loopback-sounding echo only a reset cleared). The leg now\n"
        "; resumes at the freshest capture, its delay calibration intact.\n"
        "\n"
        "; POWER GUARD (v6.5.2) -- sleep / Modern-Standby survival. Field log\n"
        "; (Lenovo M720Q): after sleep the S5's stream consumed ~42%% of the\n"
        "; cable's rate with a FRESH heartbeat -- the silence watchdog is blind\n"
        "; to that, and the path glitched forever in a drop/re-pin limit cycle.\n"
        "; With the guard ON: suspend parks the legs; resume rebuilds the\n"
        "; capture pin + both legs (and replays the startup chime); any leg\n"
        "; whose measured clock offset ('off') leaves +-10%% for 2 s is reopened\n"
        "; fresh -- that catches the degraded sleep-ENTRY window too, which\n"
        "; fires before the suspend broadcast. Every action is logged.\n"
        "; v6.6.8: power_guard is part of the engine now -- ALWAYS ON.\n"
        "\n"
        "; CENTER PRESENCE (v6.1) -- RETIRED v8.4.23: the mask-copy-mask fan-out\n"
        ";     isolates ch3 for out2 alone (the first mask), the output is stereo\n"
        ";     L+R only (the second mask), and the upmix kill switch disables the\n"
        ";     cable endpoint's enhancements at the source -- there is no presence\n"
        ";     state left to gate and no fingerprint to run. The 'center_gate' and\n"
        ";     'center_upmix_guard' behaviors are gone with the machinery that\n"
        ";     mistook complex game noise for silence.\n"
        "\n"
        "; ROUTING GUARANTEE (zero duplication, by construction):\n"
        ";   out1 gets ch1 (FL) and ch2 (FR) plus gain_lfe * ch4 (LFE) folded\n"
        ";   onto both. FC, the discrete LFE slot AND the 5.1 side slots stay\n"
        ";   DRIVEN DIGITAL SILENCE (the sides ride the rears only, v8.4.6),\n"
        ";   so no layer (Windows engine, miniaudio\n"
        ";   converter, Speaker Fill) has any signal to upmix into a fake\n"
        ";   center -- the center belongs to out2 alone (v8.4.1: an EMPTY\n"
        ";   output_device2 folds it onto out1's FL/FR at gain_center\n"
        ";   instead), the rears AND the sides to out3 alone. out2 gets\n"
        ";   ONLY ch3 (center): every other input\n"
        ";   channel is EXPLICITLY MUTED in the out2 path -- out2 is not a\n"
        ";   clone of the program audio. out3's LEFT output gets ch7 (rear\n"
        ";   L) + ch5 (side L, the v8.4.6 fold) and its RIGHT output gets\n"
        ";   ch8 (rear R) + ch6 (side R), at gain_rl/gain_rr, every lane\n"
        ";   gated BY ITSELF (an all-zero lane mutes its own term; the mix\n"
        ";   skips only when all four of the leg's lanes are zero); an\n"
        ";   unconfigured rear leg is silent, never an error. The startup banner prints the route map on every launch.\n"
        ";\n"
        "; NOTE: EVERY output sums the keep-alive sine (BUILT IN, v8.4.5:\n"
        "; 20 Hz @ 0.1%%) on its driven slots, every frame, so no device EVER\n"
        "; sees digital silence -- and when a lane gate mutes a block, the\n"
        "; keep-alive is all that block carries. The out2 pump also runs\n"
        "; FIRST and at the higher priority (out2_first): the center leg gets\n"
        "; the freshest data and the most scheduling attention;\n"
        "; delay1_ms/delay2_ms then trim the alignment. v8.4.1: with out2\n"
        "; EMPTY the fold rides the always-driven mains -- which carry the\n"
        "; wobble themselves now (v8.4.5).\n"
        "\n"
        "; v7.0.4: gui_theme = the control window's color theme (0..7), saved\n"
        "; automatically whenever the THEME button cycles it. 0 = DARK CYAN,\n"
        "; the classic. Delete the line to fall back to the default.\n"
        "gui_theme = 0\n"
        "\n"
        "; v7.1.2: startup_engine = when the startup launch (--tray, the\n"
        "; sign-in path) starts TRAY-ONLY (v7.1.6: no window exists until\n"
        "; you click the tray icon), the engine starts BY ITSELF -- no\n"
        "; START press needed. off = the old behavior (the engine waits\n"
        "; for START).\n"
        "startup_engine = on\n"
        "\n"
        "; v7.1.20: gui_window_x / gui_window_y = where the control panel\n"
        "; last sat, rewritten automatically each time it hides (the values\n"
        "; below land in the file on the next save). -99999 = let Windows\n"
        "; place it; the position is always clamped back into a live\n"
        "; monitor's work area on open.\n"
        "gui_window_x = -99999\n"
        "gui_window_y = -99999\n");
    fclose(f);
}

// v8.2.0: clampMs is GONE with out1ms/out2ms -- the WASAPI period is an
// engine constant; nothing is left to clamp here.

// v6.6.0: the post-parse clamps, shared by loadIni AND the GUI's
// apply-from-controls path (so hand-typed values get the same guardrails
// and the same log lines whichever way they arrive).
static void cfgSanitize() {
    // v8.2.0: the out1ms/out2ms legacy fallback + clamps are GONE with the
    // keys (v9.0.1: kOutPeriodFrames is the constant request; nothing to
    // sanitize).
    if (g_cfg.delay1Ms < 0.0f)   g_cfg.delay1Ms = 0.0f;
    if (g_cfg.delay1Ms > 1000.0f) g_cfg.delay1Ms = 1000.0f;
    if (g_cfg.delay2Ms < 0.0f)   g_cfg.delay2Ms = 0.0f;
    if (g_cfg.delay2Ms > 1000.0f) g_cfg.delay2Ms = 1000.0f;
    // v8.4.0: the rear offsets ride the same clamps as the delays.
    if (g_cfg.offset3Ms < 0.0f)   g_cfg.offset3Ms = 0.0f;
    if (g_cfg.offset3Ms > 1000.0f) g_cfg.offset3Ms = 1000.0f;
    // v9.6.6: the latency knob rides the same clamps (the anchor math
    // clamps to the span-safe floor on top of this).
    if (g_cfg.latencyMs < 0.0f)    g_cfg.latencyMs = 0.0f;
    if (g_cfg.latencyMs > 200.0f)  g_cfg.latencyMs = 200.0f;
    // v8.3.0: the drift trio's clamps are GONE with the keys -- hardcoded
    // constants (5 ms / 5000 ms / 30 min); nothing left to sanitize.
    // v9.0.1: the backend normalization is GONE with the keys -- WASAPI is
    // the one transport; backendN lines load read-and-ignored.
}

// v7.0.4: the GUI theme persists across sessions -- loadIni (which runs long
// before the GUI exists) parks the parsed gui_theme here; guiMakeGdi applies it.
static int g_themeSaved = 0;

// v7.1.20: window-position persistence (gui_window_x / gui_window_y in the
// ini). Captured on every hide and at shutdown; spliced back by the normal
// ini save. -99999 = "let Windows place it" (virtual-screen coords can be
// negative, so the sentinel must be far outside that range).
static int g_guiWinX = -99999, g_guiWinY = -99999;

static bool loadIni(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        std::string s(line);
        size_t h = s.find_first_of("#;");
        if (h != std::string::npos) s = s.substr(0, h);
        size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        std::string key = lower(trim(s.substr(0, eq)));
        std::string val = trim(s.substr(eq + 1));
        // v6.6.8: ten switches are now part of the engine itself -- always on,
        // no ini override, no UI pill. Old inis that still carry the keys load
        // cleanly: the lines are read and deliberately ignored.
        // v8.2.0: out1ms/out2ms (and the legacy buffer_size alias) joined the
        // list -- the WASAPI device period is an engine constant (v9.0.1:
        // kOutPeriodFrames 128, the constant frame request).
        if (key == "out1ms"            ||    // v8.2.0: engine constant (v9.0.1: 128 fr)
            key == "out2ms"            ||    // v8.2.0: engine constant (v9.0.1: 128 fr)
            key == "buffer_size"       ||    // v8.2.0: the legacy outXms alias
            key == "capture_exclusive" || key == "exclusive" ||
                 key == "align_modes"       || key == "clock_sync" ||
                 key == "auto_resync"       || key == "drift_guard" ||
                 key == "power_guard"       || key == "yield_default" ||
                 key == "center_gate"       || key == "center_upmix_guard" ||
                 key == "drop_correct"      ||    // v7.8.4: integrated, read-and-ignored
                 key == "ring1_ms"         ||    // v8.1.0: ring system removed
                 key == "ring2_ms"         ||    // v8.1.0: ring system removed
                 key == "cap_ms"           ||    // v8.1.0: capture burst system removed
                 key == "volume_follow"    ||    // v8.3.0: hardcoded on
                 key == "drift_correct_ms" ||    // v8.3.0: hardcoded 5
                 key == "drift_interval_ms"||    // v8.3.0: hardcoded 5000
                 key == "deep_resync_min"  ||    // v8.3.0: hardcoded 30
                 key == "ks_period_frames" ||    // v8.4.5: the calm bite is BUILT IN
                 key == "ks_periods"       ||    // v8.4.5: BUILT IN (3 periods)
                 key == "backend1"         ||    // v9.0.1: WDM-KS removed -- WASAPI only
                 key == "backend2"         ||    // v9.0.1: WDM-KS removed -- WASAPI only
                 key == "background"        || key == "pin_outputs" ||
                 key == "lfe_fold") { }         // v8.4.0: the fold is built in
        else if (key == "input_device")   g_cfg.inputDevice = val;
        else if (key == "input_is_output")  g_cfg.inputIsOutput = !isOff(val);   // v9.5.1c: honored again (v9.4.0 semantics)
        else if (key == "packet_mode")     g_cfg.packetMode = !isOff(val);      // v9.5.0: per-packet trim servo + engine ASRC
        else if (key == "audio_clock") {   // v9.6.1: the cross-leg sync reference
            if      (val == "leg1" || val == "1") g_cfg.audioClock = 0;
            else if (val == "leg2" || val == "2") g_cfg.audioClock = 1;
            else if (val == "leg3" || val == "3") g_cfg.audioClock = 2;
            else if (isOff(val))                  g_cfg.audioClock = -1;
            else g_cfg.audioClock = 0;   // a bogus value: leg1, the default (the Realtek)
        }
        else if (key == "output_device1") g_cfg.outputDevice1 = val;
        else if (key == "output_device2") g_cfg.outputDevice2 = val;
        else if (key == "output_device3") g_cfg.outputDevice3 = val;   // v8.4.0 rear legs (v8.4.11: ONE device, both rears)
        else if (key == "output_device4") g_cfg.outputDevice4 = val;   // v9.1.4: the LFE fold target (was retired v8.4.11-9.1.3)
        // v8.4.11: output_device4 is RETIRED -- the key is read-and-ignored
        // (an unknown key falls through the loader untouched).
        else if (key == "gain_l")         g_cfg.gainL = (float)atof(val.c_str());
        else if (key == "gain_r")         g_cfg.gainR = (float)atof(val.c_str());
        else if (key == "gain_lfe")       g_cfg.gainLfe = (float)atof(val.c_str());
        else if (key == "gain_center")    g_cfg.gainCenter = (float)atof(val.c_str());
        else if (key == "gain_rl")        g_cfg.gainRl     = (float)atof(val.c_str()); // v8.4.0
        else if (key == "gain_rr")        g_cfg.gainRr     = (float)atof(val.c_str()); // v8.4.0
        else if (key == "gain_sl")        g_cfg.gainSl     = (float)atof(val.c_str()); // v8.5.0: the surround gains
        else if (key == "gain_sr")        g_cfg.gainSr     = (float)atof(val.c_str());
        else if (key == "center_eq")      g_cfg.centerEq     = !isOff(val);          // v6.5.18
        else if (key == "center_eq_freq") g_cfg.centerEqFreq = (float)atof(val.c_str());
        else if (key == "center_eq_gain") g_cfg.centerEqGain = (float)atof(val.c_str());
        else if (key == "center_eq_q")    g_cfg.centerEqQ    = (float)atof(val.c_str());
        // v8.5.1: the surround bass restore (the fold's phase trick, patched)
        else if (key == "surround_bass")      g_cfg.surroundBass     = !isOff(val);
        else if (key == "parallel_mix")       g_cfg.parallelMix      = !isOff(val);   // v9.3.0: the mix crew on/off
        else if (key == "surround_bass_freq") g_cfg.surroundBassFreq = (float)atof(val.c_str());
        else if (key == "surround_bass_gain") g_cfg.surroundBassGain = (float)atof(val.c_str());
        else if (key == "surround_bass_q")    g_cfg.surroundBassQ    = (float)atof(val.c_str());
        // v7.1.8: the five EQ save slots (eq_slotN_on / _freq / _gain / _q)
        else if (key.rfind("eq_slot", 0) == 0 && key.size() > 8 &&
                 key[7] >= '1' && key[7] <= '5') {
            const int n = key[7] - '1';
            const std::string t = key.substr(8);
            if      (t == "_on")   g_cfg.eqSlotOn[n] = !isOff(val);
            else if (t == "_freq") g_cfg.eqSlotF[n]  = (float)atof(val.c_str());
            else if (t == "_gain") g_cfg.eqSlotG[n]  = (float)atof(val.c_str());
            else if (t == "_q")    g_cfg.eqSlotQ[n]  = (float)atof(val.c_str());
        }
        else if (key == "delay1_ms")      g_cfg.delay1Ms = (float)atof(val.c_str());
        else if (key == "delay2_ms")      g_cfg.delay2Ms = (float)atof(val.c_str());
        else if (key == "latency_ms")     g_cfg.latencyMs = (float)atof(val.c_str()); // v9.6.6: the ring depth the servo holds above the delay prefill
        else if (key == "offset3_ms")     g_cfg.offset3Ms = (float)atof(val.c_str()); // v8.4.0 rears (v8.4.11: the one rear leg)
        // v8.4.11: offset4_ms is RETIRED -- read-and-ignored, like out1ms.
        else if (key == "out2_first")     g_cfg.out2First = true;   // v9.5.1: retired -- accepted, always center-first
        else if (key == "volume_endpoint") ;   // v9.5.1: retired -- volume follows input_device's own endpoint
        else if (key == "chimes")         g_cfg.chimes        = !isOff(val);   // v6.2
        else if (key == "chime_gain")     g_cfg.chimeGain     = (float)atof(val.c_str()); // v6.2
        else if (key == "gui_theme") {
            g_themeSaved = atoi(val.c_str());      // v7.0.4: theme persistence
            if (g_themeSaved < 0 || g_themeSaved > 10) g_themeSaved = 0;   // v7.1.8: 11 themes
        }
        else if (key == "startup_engine") g_cfg.startupEngine = !isOff(val);   // v7.1.2
        else if (key == "gui_window_x") g_guiWinX = atoi(val.c_str());   // v7.1.20
        else if (key == "gui_window_y") g_guiWinY = atoi(val.c_str());   // v7.1.20
    }
    fclose(f);
    cfgSanitize();
    return true;
}

// --------------------------------------------------------- enumeration ------
static void listDevices() {
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) {
        tlog( "[twinspeak] context init failed\n");
        return;
    }
    ma_device_info* pb = nullptr; ma_uint32 npb = 0;
    ma_device_info* cp = nullptr; ma_uint32 ncp = 0;
    if (ma_context_get_devices(&ctx, &pb, &npb, &cp, &ncp) != MA_SUCCESS) {
        tlog( "[twinspeak] enumeration failed\n");
        ma_context_uninit(&ctx);
        return;
    }
    tlog("[twinspeak] backend: %s\n\n", ma_get_backend_name(ctx.backend));
    tlog("PLAYBACK devices (%u):\n", npb);
    for (ma_uint32 i = 0; i < npb; ++i) {
        tlog("  [%u] %s%s\n", i, pb[i].name, pb[i].isDefault ? "   (default)" : "");
        for (ma_uint32 k = 0; k < pb[i].nativeDataFormatCount && k < 4; ++k)
            tlog("        native: %uch @ %u Hz, %s\n", pb[i].nativeDataFormats[k].channels,
                   pb[i].nativeDataFormats[k].sampleRate,
                   ma_get_format_name(pb[i].nativeDataFormats[k].format));
    }
    tlog("\nCAPTURE devices (%u):\n", ncp);
    for (ma_uint32 i = 0; i < ncp; ++i) {
        tlog("  [%u] %s%s\n", i, cp[i].name, cp[i].isDefault ? "   (default)" : "");
        for (ma_uint32 k = 0; k < cp[i].nativeDataFormatCount && k < 4; ++k)
            tlog("        native: %uch @ %u Hz, %s\n", cp[i].nativeDataFormats[k].channels,
                   cp[i].nativeDataFormats[k].sampleRate,
                   ma_get_format_name(cp[i].nativeDataFormats[k].format));
    }
    ma_context_uninit(&ctx);
}

static bool pickDevice(ma_context* ctx, ma_device_type type, const std::string& needle,
                       ma_device_id* outId, std::string* outName) {
    ma_device_info* pb = nullptr; ma_uint32 npb = 0;
    ma_device_info* cp = nullptr; ma_uint32 ncp = 0;
    if (ma_context_get_devices(ctx, &pb, &npb, &cp, &ncp) != MA_SUCCESS) return false;
    ma_device_info* arr = (type == ma_device_type_playback) ? pb : cp;
    ma_uint32      cnt  = (type == ma_device_type_playback) ? npb : ncp;
    int best = -1;
    for (ma_uint32 i = 0; i < cnt; ++i) {
        if (!containsCI(arr[i].name, needle)) continue;
        if (best < 0) best = (int)i;
        else if (arr[i].isDefault && !arr[best].isDefault) best = (int)i;
    }
    if (best < 0) return false;
    *outId = arr[best].id;
    *outName = arr[best].name;
    return true;
}

// v6.5.16: the CURRENT default render endpoint's friendly name, read
// directly (one endpoint, one property read, eConsole role). v6.5.14 walked
// EVERY render endpoint per health tick -- churn every enumerating process
// contended with. One name, one read. (wideToNarrow used to live in the
// WDM-KS enumeration block; v9.0.1 removed that whole section, so it lives
// here now -- right beside its remaining consumer.)
static std::string wideToNarrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
                                      nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static bool defaultRenderName(std::string* outName) {
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    IMMDevice* dev = nullptr;
    bool ok = false;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev) {
        IPropertyStore* ps = nullptr;
        if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
            PROPVARIANT var; PropVariantInit(&var);
            if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                var.vt == VT_LPWSTR && var.pwszVal) {
                *outName = wideToNarrow(var.pwszVal);
                ok = !outName->empty();
            }
            PropVariantClear(&var);
            ps->Release();
        }
        dev->Release();
    }
    en->Release();
    return ok;
}

// v6.5.16: how many FOREIGN audio sessions are ACTIVE on the render endpoint
// matching the needle? Consumed by the yield-release path: an app that
// played to this device while it WAS the default does not re-route the
// instant the default moves -- re-grabbing the DAC under a live stream
// produced the field-reported doubled audio and wedged miniaudio apps.
// The release path re-grabs only a QUIET device.
// Returns >= 0 foreign active sessions; -1 the probe failed (caller fails
// OPEN -- pre-v6.5.16 behavior, logged).
// v8.4.24 THE STREAM WINDOW (field-directed: "access all of the streams
// active right now that are coming from the input"): enumerate the audio
// sessions on the cable's PLAYBACK endpoint -- the apps whose streams
// audiodg is mixing into the cable this second. This is the visibility the
// phantom hunt needed: the mask faithfully delivers whatever the cable
// carries, and the cable's ch3 carries audiodg's stereo->8ch channel
// matrix for every stereo app stream (FC = (L+R)/2 -- the automatic L+R
// mono mix). The stream list names the sources, so an L+R ghost in ch3
// can be traced to the exact app that produced it. Pure visibility: the
// mask architecture needs no correction here -- it delivers what the
// cable carries, whatever that is.
static bool logCableStreams(const std::string& nameNeedle) {
    // v8.4.26: returns true when a matching endpoint was found and the
    // window logged -- the caller walks the same needle cascade the volume
    // pin uses (the first needle alone never matches the endpoint's real
    // name, and that silent miss cost the whole window).
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return false;
    bool logged = false;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                bool match = false;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                }
                if (match) {
                    IAudioSessionManager2* sm2 = nullptr;
                    if (SUCCEEDED(dev->Activate(kIID_IAudioSessionManager2, CLSCTX_ALL,
                                                nullptr, (void**)&sm2)) && sm2) {
                        IAudioSessionEnumerator* se = nullptr;
                        if (SUCCEEDED(sm2->GetSessionEnumerator(&se)) && se) {
                            int sn = 0;
                            if (SUCCEEDED(se->GetCount(&sn))) {
                                int active = 0;
                                for (int s = 0; s < sn; ++s) {
                                    IAudioSessionControl* sc = nullptr;
                                    if (FAILED(se->GetSession(s, &sc)) || !sc) continue;
                                    AudioSessionState st = AudioSessionStateInactive;
                                    sc->GetState(&st);
                                    if (st == AudioSessionStateActive) {
                                        ++active;
                                        DWORD pid = 0;
                                        IAudioSessionControl2* sc2 = nullptr;
                                        if (SUCCEEDED(sc->QueryInterface(kIID_IAudioSessionControl2,
                                                                         (void**)&sc2)) && sc2) {
                                            sc2->GetProcessId(&pid);
                                            sc2->Release();
                                        }
                                        tlog("[twinspeak] streams     : #%d pid %lu ACTIVE on the cable's playback side\n",
                                             s + 1, (unsigned long)pid);
                                    }
                                    sc->Release();
                                }
                                tlog("[twinspeak] streams     : %d active session(s) on the cable's playback side --\n"
                                     "                            these are the streams audiodg is mixing into the 8ch cable\n"
                                     "                            (a stereo-only list means the ch3 content is audiodg's\n"
                                     "                            FC = (L+R)/2 matrix, not center content)\n", active);
                                logged = true;
                            }
                            se->Release();
                        }
                        sm2->Release();
                    }
                    dev->Release();
                    break;   // the first needle match wins, like the volume pin
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
}

static int foreignActiveSessions(const std::string& nameNeedle) {
    const std::wstring wNeedle = narrowToWide(nameNeedle);
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIID_IMMDeviceEnumerator, (void**)&en)) || !en)
        return -1;
    int count = -1;
    IMMDeviceCollection* col = nullptr;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col)) && col) {
        count = 0;   // store walk works; from here zero means "no activity found"
        UINT n = 0;
        if (SUCCEEDED(col->GetCount(&n))) {
            for (UINT i = 0; i < n; ++i) {
                IMMDevice* dev = nullptr;
                if (FAILED(col->Item(i, &dev)) || !dev) continue;
                IPropertyStore* ps = nullptr;
                bool match = false;
                if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &ps)) && ps) {
                    PROPVARIANT var; PropVariantInit(&var);
                    if (SUCCEEDED(ps->GetValue(kPKEY_Device_FriendlyName, &var)) &&
                        var.vt == VT_LPWSTR && var.pwszVal)
                        match = wContainsCI(var.pwszVal, wNeedle);
                    PropVariantClear(&var);
                    ps->Release();
                }
                if (match) {
                    IAudioSessionManager2* sm2 = nullptr;
                    if (SUCCEEDED(dev->Activate(kIID_IAudioSessionManager2, CLSCTX_ALL,
                                                nullptr, (void**)&sm2)) && sm2) {
                        IAudioSessionEnumerator* se = nullptr;
                        if (SUCCEEDED(sm2->GetSessionEnumerator(&se)) && se) {
                            int sn = 0;
                            if (SUCCEEDED(se->GetCount(&sn))) {
                                for (int s = 0; s < sn; ++s) {
                                    IAudioSessionControl* sc = nullptr;
                                    if (SUCCEEDED(se->GetSession(s, &sc)) && sc) {
                                        AudioSessionState st = AudioSessionStateInactive;
                                        if (SUCCEEDED(sc->GetState(&st)) && st == AudioSessionStateActive)
                                            ++count;
                                        sc->Release();
                                    }
                                }
                            }
                            se->Release();
                        }
                        sm2->Release();
                    }
                    dev->Release();
                    break;   // first name match only -- the leg-opening rule
                }
                dev->Release();
            }
        }
        col->Release();
    }
    en->Release();
    return count;
}

// ---------------------------------------------------------- device init -----
// v9.0.1: the request is FRAMES now, not a millisecond hint -- the constant
// buffer size (kOutPeriodFrames x kOutPeriods) every leg asks for, so no
// driver's private rounding of "1 ms" can put two legs on different bites.
// miniaudio passes periodSizeInFrames straight to the backend descriptor;
// the exclusive path hands it (x periods) to IAudioClient::Initialize and
// lets the driver's own alignment pass keep the final word.
static bool initLegDevice(int idx, ma_context* ctx, const ma_device_id* id,
                          ma_uint32 periodFrames, bool wantExcl) {
    Leg& L = g_leg[idx];
    ma_device_config pc = ma_device_config_init(ma_device_type_playback);
    pc.sampleRate = kSampleRate;
    pc.periodSizeInFrames = periodFrames;
    pc.periods = kOutPeriods;
    pc.playback.pDeviceID = id;
    pc.playback.format = ma_format_f32;
    pc.playback.channels = (idx == 0) ? kOutCh1 : kOutCh2;   // legs 2..4 are all 2ch
    pc.playback.shareMode = wantExcl ? ma_share_mode_exclusive : ma_share_mode_shared;
    pc.dataCallback = (idx == 0) ? playCallback1 : (idx == 1) ? playCallback2
                   : (idx == 2) ? playCallback3 : playCallback4;
    pc.wasapi.usage = ma_wasapi_usage_pro_audio;
    ma_result r = ma_device_init(ctx, &pc, &L.dev);
    if (r != MA_SUCCESS) {
        tlog( "[twinspeak] leg%d: %s init failed: %s\n", idx + 1,
                wantExcl ? "EXCLUSIVE" : "shared", ma_result_description(r));
        return false;
    }
    // v9.5.0 PACKET MODE, THE NATIVE-RATE OPEN: the request is 48k, but a
    // device whose endpoint is set to another rate (44.1k, 96k...) would
    // silently insert miniaudio's own converter (a pitch change outside the
    // engine). Instead: re-open AT the negotiated rate and let the ENGINE's
    // packet-mode sampler do 48k -> deviceRate itself. A failed native open
    // falls back to the 48k device (the old path, warned in printLegDevice).
    // packet_mode = off: NO reopen -- off is the v9.4.0 discipline exactly
    // (a native-rate device with no engine resampler would play at the
    // wrong pitch; the v9.4.0 converter + v6.0 warning is the honest path).
    if (g_cfg.packetMode) {
        const ma_uint32 got = L.dev.playback.internalSampleRate
                            ? L.dev.playback.internalSampleRate : (ma_uint32)kSampleRate;
        if (got != (ma_uint32)kSampleRate) {
            ma_device_uninit(&L.dev);
            memset(&L.dev, 0, sizeof(L.dev));
            pc.sampleRate = got;
            r = ma_device_init(ctx, &pc, &L.dev);
            if (r != MA_SUCCESS) {
                pc.sampleRate = kSampleRate;
                r = ma_device_init(ctx, &pc, &L.dev);
                if (r != MA_SUCCESS) {
                    tlog( "[twinspeak] leg%d: native-rate (%u Hz) AND 48k re-init both failed: %s\n",
                            idx + 1, (unsigned)got, ma_result_description(r));
                    return false;
                }
                tlog( "[twinspeak] leg%d device    : native-rate open refused -- staying at 48k (miniaudio converts)\n",
                        idx + 1);
            }
        }
    }
    // v9.5.0: the packet-mode state resets on EVERY open/reopen -- the
    // nominal ratio follows the device just opened; the curve starts cold.
    L.pktRate     = L.dev.playback.internalSampleRate
                  ? L.dev.playback.internalSampleRate : (ma_uint32)kSampleRate;
    L.pktRatio    = (double)kSampleRate / (double)L.pktRate;   // v9.5.0b: source frames per device frame
    L.pktTrimPpm  = 0;
    L.pktHaveHist = false;
    L.pktPhase    = 0.0;
    L.pktEngaged  = 0;
    L.pktBypass   = 0;
    L.pktLastTrimLogMs = 0;
    L.pktBiasPpm  = 0.0;   // v9.5.4 servo v3: the integrator starts cold on every (re)open
    L.pktDepthEma2 = -1.0;   // v9.5.5 servo v5: the slow EMA reseeds on (re)open
    L.pktPiI      = 0.0;    // v9.5.5 servo v5: the PI integrator starts cold
    L.pktAppliedPpm = 0.0;  // v9.5.5 servo v5: the applied trim starts at zero
    // v9.6.2: the boundary estimator resets on EVERY (re)open -- a
    // fresh device's timeline is unknown until its first switch
    // publishes (legBoundaryNow returns not-live until then, and the
    // steer's freeze path decays any stale steer smoothly)
    L.ppSeqLockA = 0; L.ppSeqA = 0; L.ppUsA = 0;
    L.steerErrEma = 0.0;   // v9.6.2: the corrected-error EMA starts cold
    L.pktLastPerr = 0;     // v9.6.2: and the settle-gate/reset state
    L.pktSteerReset = false;
    L.pktSteerFr = 0;      // v9.6.2: the steer does not survive a reopen either
    L.isExclusive = wantExcl;
    L.id = *id;
    // v9.6.0 THE ANCHOR RECONCILIATION: recompute anchorFrames and the
    // EMA alphas from the REAL negotiated geometry (period x periods,
    // rate-converted to 48k source frames) on EVERY open and reopen --
    // the old code set the anchor once at boot (1.5 x the REQUEST) and a
    // reopen that landed shared, or a driver that doubled the buffer,
    // left the servo aiming at the old mode's anchor forever (a permanent
    // trim bend = a pitch error on a matched clock).
    legUpdateServoTuning(idx);
    return true;
}

// v8.4.13/v8.4.14 THE DEFERRED REOPEN LANDING (the v8.4.10 reopen backlog
// discard, moved to where it can actually stick). Field, v8.4.13: "Just
// heard a second ding which raised raw2 to 43." The ding is the reopen
// chime (armChime fires on every leg2 reopen); the 43 was the landing
// being UNDONE: the old dropReopenBacklog trimmed the ring to its anchor
// AT REOPEN TIME -- but the new device takes hundreds of ms to actually
// start consuming, and in that window the capture kept pushing and
// refilled the ring right back toward its cap. The first pop then saw
// ~160 ms of backlog: off jumped, and the servo spent the next ~25 s
// grinding it (the log's "2064 fr late" = the field's 43 ms, mid-grind).
// THE FIX: a reopen only MARKS the leg (relandPending, set by
// tryRestartLeg before the new device thread exists); the NEW device
// thread lands its own ring at its FIRST buffer switch -- the discard and
// the first pop are the same instant, nothing can refill in between, and
// the producer races are already covered by the tail's monotonic CAS (the
// capture callback's evictions share it).
// The landing target is the servo's own (v8.4.20: the reference is leg1
// again): r2' = r1' -- leg1's REAL BACKLOG (its depth minus its delay
// prefill -- v8.4.12: the original full-depth target leaked delay1_ms
// into the landing, the field's "raw2 sits at 62") plus this leg's own
// prefill, floored at the leg's device-buffer anchor so the restart's
// first fill cannot starve on a capture gap. The user's calibration lives
// in the delay prefills and needs no baseline to survive a reopen.
static void landReopenedRing(int idx) {
    Leg& L = g_leg[idx];
    const long long have = (long long)L.raw.count();
    // v9.6.1 THE AUDIO CLOCK: a reopened SLAVE lands on the configured
    // reference's real backlog (delay-neutral, exactly the metric the
    // sync paths use -- the user's delay prefills preserved). The
    // reference leg itself lands on its own anchor as always, and with
    // audio_clock = off every leg lands on its own anchor (nothing
    // follows anything).
    const int ref = audioClockRef();
    long long rRef = (ref >= 0 && idx != ref)
        ? ((long long)g_leg[ref].raw.count() - (long long)g_leg[ref].delayFrames)
        : 0;
    long long want = ((ref >= 0 && idx != ref)
                          ? (rRef + (long long)L.delayFrames)
                          : ((long long)L.delayFrames + (long long)L.anchorFrames));
    if (want < (long long)L.delayFrames + (long long)L.anchorFrames)
        want = (long long)L.delayFrames + (long long)L.anchorFrames;   // the starvation floor
    if (have > want)
        L.raw.discardOldest((size_t)(have - want));   // advances tail AND seqTail, ledger-true
    // v9.1.2 THE REOPEN COLD START: the gap between the disconnect and this
    // landing left the leg's own filter state holding PRE-GAP samples -- the
    // first mixed chunks would smear the stale bass through the surround-bass
    // biquad, the 0.51 ms comb lines and the virtual center's XTC/HRTF lines
    // (the field's "low-sounding crackling"). Flush the reopened leg's OWN
    // state here, on the SAME thread that mixes -- the first post-gap mix
    // starts cold: a hard cut at the gap, never a smear. (leg3 has no state;
    // the keep-alive's per-leg phase index survives by design -- continuous,
    // no click. Yields ride this same watchdog path and are covered.)
    if (idx == 0) {
        surroundBassFlushZ();
        rearCombFlushZ();
        centerVirtualFlushZ();
    } else if (idx == 1) {
        centerEqFlushZ();
    }
    // v9.6.0: the reopen FADE-IN arms here, on the same thread that will
    // spend it -- the landing's first mixed period ramps in from silence
    // (the hard cut at the gap never steps). Also resets the park edge
    // detector so a park/unpark cycle during the dead window is not
    // double-counted, and holds the ONE-SHOT hold reference (the first
    // period after the gap must not hold pre-gap audio if it starves).
    L.reopenFadeFr = kReopenFadeFr;
    L.holdValid    = false;
    L.parkFadeOut  = 0;
}

// ------------------------------------------------- v3.8 watchdog restarts --
// The "output shut off by itself" class: a device thread silently stops
// (endpoint invalidated, USB replug, driver reset). The health loop reopens
// the leg BY NAME (fresh endpoint id), previous share mode first, then
// shared; silent retries until the state changes or it succeeds.
// v9.0.1: the request is the constant frame bite (kOutPeriodFrames) -- the
// KS reopen branch is gone with the backend; every reopen lands on WASAPI.
static bool tryRestartLeg(int idx, ma_context* ctx, ma_uint32 periodFrames,
                          const char* why = "device thread silent > 5 s") {
    Leg& L = g_leg[idx];
    if (L.disabled) return false;   // v8.4.0: an empty rear leg never reopens
    static unsigned long long lastLog[4] = { 0, 0, 0, 0 };
    const unsigned long long now = GetTickCount64();
    L.lastReopenMs = now;   // v6.4: the drift warden pauses while a leg settles
    if (now - lastLog[idx] >= 10000) {
        tlog( "[twinspeak] leg%d WATCHDOG : %s -- reopening \"%s\"\n",
                idx + 1, why, L.name.c_str());
        lastLog[idx] = now;
    }
    const char* needle = legNeedle(idx);   // v8.4.0: one table for all four legs

    if (L.dev.pContext) ma_device_uninit(&L.dev);
    memset(&L.dev, 0, sizeof(L.dev));
    L.relandPending = true;   // v8.4.14: the NEW device thread lands the ring at its first switch
    ma_device_id id; std::string nm;
    if (!pickDevice(ctx, ma_device_type_playback, needle, &id, &nm)) return false;
    bool ok = initLegDevice(idx, ctx, &id, periodFrames, L.isExclusive);
    if (!ok && L.isExclusive) ok = initLegDevice(idx, ctx, &id, periodFrames, false);
    if (!ok) return false;
    if (ma_device_start(&L.dev) != MA_SUCCESS) return false;
    L.name = nm;
    hbOut(idx);
    g_driftRecalReq.store(true, std::memory_order_relaxed);   // v6.5.8: baseline re-arm
    // v4.0: a reopen can negotiate a different period (exclusive->shared
    // fallback); the ring floor and the v6.0 gated-drop line follow the
    // REAL period.
    g_periodFrames[idx] = L.dev.playback.internalPeriodSizeInFrames
                        ? (size_t)L.dev.playback.internalPeriodSizeInFrames
                        : g_periodFrames[idx];
    // v3.9: re-pin the endpoint volume right here, on the main thread that
    // owns the reopen (the watcher only enforces level/mute). The endpoint
    // id can change across a re-enumeration, so resolve it fresh.
    if (g_cfg.pinOutputs) {
        if (g_pin[idx].vol) { g_pin[idx].vol->Release(); g_pin[idx].vol = nullptr; }
        g_pin[idx].id = L.id.wasapi;
        if (L.id.wasapi[0]) {
            // v7.6.3: THE DEFAULT-DEVICE GUARD -- a reopen that lands on the
            // current default playback endpoint must not write 100% to it
            // (the slider belongs to the user; yield_default re-yields the
            // leg within a tick). The pin stays UNRESOLVED -- the watcher
            // enforces nothing on an endpoint we do not hold.
            if (isDefaultRenderEndpointId(L.id.wasapi)) {
                tlog( "[twinspeak] out%d: endpoint re-acquired after reopen -- IS the default playback device, volume left alone\n", idx + 1);
            } else {
                g_pin[idx].vol = endpointVolFromIdString(L.id.wasapi);
                if (g_pin[idx].vol) {
                    g_pin[idx].vol->SetMasterVolumeLevelScalar(1.0f, nullptr);
                    g_pin[idx].vol->SetMute(FALSE, nullptr);
                    tlog( "[twinspeak] out%d: endpoint re-acquired after reopen -- pinned 100%%\n", idx + 1);
                }
            }
        }
    }
    tlog( "[twinspeak] leg%d WATCHDOG : reopened \"%s\" (%s)\n",
            idx + 1, nm.c_str(), L.isExclusive ? "exclusive" : "shared");
    if (idx == 1) armChime(false);   // v6.2: signature blip -- the center leg is back
    return true;
}

static bool tryRestartCap(ma_context* ctx) {
    static unsigned long long lastLog = 0;
    const unsigned long long now = GetTickCount64();
    if (now - lastLog >= 10000) {
        tlog( "[twinspeak] capture WATCHDOG: device thread silent >5 s -- reopening \"%s\"\n",
                g_capNeedle.c_str());
        lastLog = now;
    }
    if (g_capDev.pContext) ma_device_uninit(&g_capDev);
    memset(&g_capDev, 0, sizeof(g_capDev));
    ma_device_id id; std::string nm;
    // v9.4.0: the restart path mirrors the main open exactly -- loopback
    // mode re-resolves the needle against RENDER endpoints and reopens the
    // source shared-only; capture mode is unchanged (exclusive then
    // shared). A watchdog reopen must never land in the other mode.
    if (!pickDevice(ctx, g_capLoopback ? ma_device_type_playback : ma_device_type_capture,
                    g_capNeedle, &id, &nm)) return false;
    ma_device_config cc = ma_device_config_init(g_capLoopback ? ma_device_type_loopback
                                                              : ma_device_type_capture);
    cc.sampleRate = kSampleRate;
    cc.periodSizeInMilliseconds = (ma_uint32)(g_capPeriodMsF + 0.5f);
    cc.periods = 2;
    cc.dataCallback = capCallback;
    cc.capture.pDeviceID = &id;
    cc.capture.format = ma_format_f32;
    cc.capture.channels = kInCh;
    cc.capture.shareMode = g_capLoopback ? ma_share_mode_shared
                                         : (g_capWantExcl ? ma_share_mode_exclusive
                                                          : ma_share_mode_shared);
    cc.wasapi.usage = ma_wasapi_usage_pro_audio;
    ma_result r = ma_device_init(ctx, &cc, &g_capDev);
    if (r != MA_SUCCESS && !g_capLoopback && g_capWantExcl) {
        cc.capture.shareMode = ma_share_mode_shared;
        r = ma_device_init(ctx, &cc, &g_capDev);
    }
    if (r != MA_SUCCESS) return false;
    g_capIsExcl = (cc.capture.shareMode == ma_share_mode_exclusive);
    if (ma_device_start(&g_capDev) != MA_SUCCESS) return false;
    g_hbCap.store(GetTickCount64(), std::memory_order_relaxed);
    g_driftRecalReq.store(true, std::memory_order_relaxed);   // v6.5.8: baseline re-arm
    tlog( "[twinspeak] capture WATCHDOG: reopened \"%s\" (%s)\n",
            nm.c_str(), g_capIsExcl ? "exclusive" : "shared");
    return true;
}

// ------------------------------------------------------- diagnostics --------
static void printLegDevice(int idx) {
    Leg& L = g_leg[idx];
    if (L.disabled) return;   // v8.4.0: the caller gates the print; belt to that
    const double burst = (double)g_capPeriodFrames * 1000.0 / (double)kSampleRate;
    const double ring  = (double)L.delayFrames * 1000.0 / (double)kSampleRate;
    // v7.8.2: a released leg (boot yield / default-device yield) holds no
    // device -- print the release state instead of a zeroed device line.
    if (L.yielded.load(std::memory_order_relaxed)) {
        tlog("[twinspeak] leg%d device     : RELEASED (yield) -- \"%s\" is not held by twinspeak right now;\n"
             "            the quiet re-grab opens it (exclusive first) once the Windows default has\n"
             "            moved away from it and no foreign session is active\n",
             idx + 1, L.name.c_str());
        return;
    }
    // (v9.0.1: the WDM-KS branch is gone with the backend -- every leg prints
    // its negotiated WASAPI period below.)
    const ma_device* d = &L.dev;
    const ma_uint32  pf = d->playback.internalPeriodSizeInFrames;
    const ma_uint32  sr = d->playback.internalSampleRate;
    const double     pms = (sr != 0 && pf != 0) ? (pf * 1000.0 / sr) : 0.0;
    const double     devms = pms * (double)d->playback.internalPeriods;
    tlog("[twinspeak] leg%d device     : %s, %uch @ %u Hz, period %u fr x%u (~%.2f ms) | ring %.1f ms%s | est path ~%.1f ms (ring + device + capture)\n",
           idx + 1, ma_get_format_name(d->playback.internalFormat),
           (unsigned)d->playback.internalChannels, (unsigned)sr,
           (unsigned)pf, (unsigned)d->playback.internalPeriods, devms, ring,
           L.delayFrames ? " (delay prefill)" : "",
           ring + devms + burst);
    // v5.0: with the strict split this is INFORMATION, not a warning. The FC
    // and discrete-LFE channels are DRIVEN DIGITAL SILENCE, so a stereo (or
    // any downmixed) endpoint has literally nothing to upmix -- the center
    // physically cannot appear on out1 no matter how the endpoint is set up.
    if (idx == 0 && d->playback.internalChannels != kOutCh1)
        tlog( "[twinspeak] leg1 info       : endpoint mix is %uch, not 6ch -- fine with the strict split:\n"
                        "            out1 drives FC/LFE AND the 5.1 rear slots as digital silence (the\n"
                        "            rears live on leg3), so no layer (engine, miniaudio converter,\n"
                        "            Speaker Fill) has anything to upmix into a fake center.\n",
                (unsigned)d->playback.internalChannels);
    // v6.0: a non-48k endpoint means miniaudio inserts a RESAMPLER on this
    // leg -- a pitch change, which twinspeak itself never does. Say it loud.
    if (sr != kSampleRate) {
        if (g_cfg.packetMode)
            tlog( "[twinspeak] leg%d packet    : endpoint runs at %u Hz -- the ENGINE resamples 48000->%u\n"
                            "                            (packet mode, Hermite 4-point; miniaudio's converter is bypassed)\n",
                    idx + 1, (unsigned)sr, (unsigned)sr);
        else
            tlog( "[twinspeak] leg%d WARNING   : endpoint runs at %u Hz -- miniaudio resamples 48000->%u on\n"
                            "            this leg (a pitch change; v6.0's own path is bit-exact and never\n"
                            "            resamples). Fix: set this device's default format to 24-bit\n"
                            "            48000 Hz in Windows sound settings, or packet_mode = on.\n",
                    idx + 1, (unsigned)sr, (unsigned)sr);
    }
}

// ============================================================ v6.6.0 GUI ====
// THE CONTROL WINDOW (no args; console modes unchanged behind flags).
// Hand-drawn black+cyan Win32 UI: SIX TABS covering every ini key; START/STOP
// runs the SAME engineMain in-process (the pane below is the live log);
// APPLY+RESTART saves + cycles in one click; SAVE splices values into the
// existing ini lines, preserving comments; CENTER EQ presets FLAT/DIALOGUE/
// BASS/WARMTH; device pickers from live enumeration (edit stays free-text).
// Edits/combos dark via DarkMode_Explorer, else WM_CTLCOLOR*; every
// button/toggle/tab is owner-drawn.
// ----------------------------------------------------------------------------
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode);

// ---- v7.0.0 THEMES: the palette is RUNTIME data -- eleven themes (v7.1.8
// adds DARK RED, DARK ORANGE, LIGHT RED), live-switched from the THEME
// button. applyTheme()
// copies the active record in + recreates the four brushes; painters read
// the globals fresh each frame, so a switch is one repaint, no restart.
struct GuiTheme {
    const char* name;
    COLORREF bg, panel, panel2, panelHi, line, text, dim;
    COLORREF accent, accentDk, onText, stop, log, logBg;
};
static const GuiTheme kThemes[11] = {
    //               bg                panel             panel2            panelHi           line              text              dim
    { "DARK CYAN",    RGB(  9, 10, 12), RGB( 16, 18, 21), RGB( 24, 27, 31), RGB( 31, 35, 40), RGB( 44, 49, 55), RGB(226,232,234), RGB(126,136,142),
      RGB(  0,229,238), RGB(  0,121,128), RGB(  4, 24, 26), RGB(255,105,115), RGB(150,222,214), RGB(  6,  7,  8) },
    { "DARK BLUE",    RGB(  8, 10, 17), RGB( 14, 17, 27), RGB( 21, 26, 40), RGB( 28, 34, 50), RGB( 41, 49, 74), RGB(222,230,244), RGB(122,133,158),
      RGB( 84,164,255), RGB( 32, 92,172), RGB(  4, 12, 26), RGB(255,105,115), RGB(150,192,236), RGB(  5,  6, 10) },
    { "DARK YELLOW",  RGB( 14, 13,  8), RGB( 21, 20, 13), RGB( 30, 28, 18), RGB( 38, 35, 23), RGB( 56, 52, 33), RGB(235,229,210), RGB(141,134,111),
      RGB(255,208, 64), RGB(158,124, 22), RGB( 27, 22,  4), RGB(255,105,115), RGB(226,200,122), RGB(  7,  6,  4) },
    { "DARK GREEN",   RGB(  8, 14, 10), RGB( 14, 22, 16), RGB( 21, 31, 23), RGB( 28, 39, 30), RGB( 41, 57, 45), RGB(223,237,227), RGB(123,141,129),
      RGB( 62,220,132), RGB( 26,132, 72), RGB(  4, 26, 14), RGB(255,105,115), RGB(151,221,182), RGB(  5,  9,  6) },
    { "LIGHT GREEN",  RGB(242,247,240), RGB(232,240,229), RGB(221,232,217), RGB(208,222,203), RGB(152,171,147), RGB( 27, 39, 29), RGB(101,118,101),
      RGB( 26,138, 58), RGB( 20,104, 44), RGB(244,251,243), RGB(199, 38, 52), RGB( 22, 92, 44), RGB(238,245,236) },
    { "LIGHT ORANGE", RGB(248,243,236), RGB(239,231,219), RGB(229,218,200), RGB(216,203,181), RGB(176,155,124), RGB( 46, 35, 20), RGB(132,116, 90),
      RGB(204,108, 18), RGB(158, 78,  8), RGB(252,247,240), RGB(190, 42, 38), RGB(142, 74, 10), RGB(244,238,228) },
    { "LIGHT GRAY",   RGB(243,244,246), RGB(233,236,238), RGB(222,226,229), RGB(209,213,217), RGB(150,158,165), RGB( 30, 34, 40), RGB(110,118,126),
      RGB( 66,104,158), RGB( 48, 78,120), RGB(249,250,251), RGB(195, 44, 55), RGB( 40, 68,105), RGB(238,240,242) },
    { "LIGHT CYAN",   RGB(237,245,247), RGB(225,238,242), RGB(213,229,235), RGB(198,219,227), RGB(130,164,174), RGB( 14, 39, 45), RGB( 84,114,121),
      RGB(  0,128,142), RGB(  0, 99,111), RGB(245,251,252), RGB(199, 44, 59), RGB(  0,104,118), RGB(231,241,244) },
    // v7.1.8: the three new palettes APPEND here -- saved gui_theme indices
    // 0..7 keep their themes, nothing shifts under an existing ini.
    { "DARK RED",     RGB( 14,  8,  8), RGB( 22, 13, 13), RGB( 31, 19, 19), RGB( 40, 25, 25), RGB( 60, 37, 37), RGB(235,225,225), RGB(145,124,124),
      RGB(255, 92, 92), RGB(164, 30, 30), RGB( 28,  6,  6), RGB(255,105,115), RGB(226,150,150), RGB(  8,  5,  5) },
    { "DARK ORANGE",  RGB( 14, 10,  6), RGB( 22, 16, 10), RGB( 31, 23, 15), RGB( 40, 30, 20), RGB( 60, 46, 30), RGB(236,229,216), RGB(146,132,110),
      RGB(255,150, 40), RGB(164, 86, 10), RGB( 28, 16,  4), RGB(255,105,115), RGB(230,190,140), RGB(  8,  6,  4) },
    { "LIGHT RED",    RGB(248,241,241), RGB(240,230,230), RGB(231,218,218), RGB(220,205,205), RGB(180,148,148), RGB( 48, 22, 22), RGB(136,104,104),
      RGB(202, 52, 52), RGB(156, 36, 36), RGB(250,244,244), RGB(199, 38, 52), RGB(140, 44, 48), RGB(244,238,238) },
};
static int g_theme = 0;   // active kThemes index

namespace guic {
    COLORREF cBg        = RGB(9, 10, 12);      // window base (seeded with DARK CYAN;
    COLORREF cPanel     = RGB(16, 18, 21);     // applyTheme() owns the values)
    COLORREF cPanel2    = RGB(24, 27, 31);
    COLORREF cPanelHi   = RGB(31, 35, 40);
    COLORREF cLine      = RGB(44, 49, 55);
    COLORREF cText      = RGB(226, 232, 234);
    COLORREF cDim       = RGB(126, 136, 142);
    COLORREF cAccent    = RGB(0, 229, 238);
    COLORREF cAccentDk  = RGB(0, 121, 128);
    COLORREF cOnText    = RGB(4, 24, 26);
    COLORREF cStop      = RGB(255, 105, 115);
    COLORREF cLog       = RGB(150, 222, 214);
    COLORREF cLogBg     = RGB(6, 7, 8);
}

// ---- control ids -----------------------------------------------------------
enum {
    IDC_TABSTRIP = 96,          // v7.0.4: the whole strip is ONE custom control
    IDC_TAB0 = 100,             // v7.0.4: retired (the strip owns the tabs) --
                                // the ids stay reserved; nothing creates them
    IDC_START = 200, IDC_APPLY = 201, IDC_SAVE = 202, IDC_STATUS = 203,
    IDC_LOG = 204,              // v9.1.5: RETIRED -- the pane is gone; the id stays reserved
    IDC_REFRESH = 205, IDC_THEME = 206, IDC_TICK = 207,
    IDC_SAVLOG = 208,           // v9.1.5: DOWNLOAD LOG FOR DIAGNOSIS (the save-file dialog)
    // page: configuration (v8.3.0: was devices -- the chime pills from the
    // late SETTINGS page live here; v8.4.2: the startup row is this page's
    // LAST row)
    IDC_INDEV = 300, IDC_OUT1, IDC_OUT2, IDC_VOLEP,   // v9.5.1: IDC_VOLEP retired
                                             // (volume = the cable input's own slider)
                                             // -- id reserved, nothing creates it
    IDC_GAIN_L, IDC_GAIN_R, IDC_GAIN_LFE, IDC_GAIN_CTR,
    IDC_TGL_LFEFOLD,            // v8.4.0: retired (the fold is built in) --
                                 // id reserved, nothing creates it
    // page: timing (v8.2.0: unified -- the transport rows live here too;
    // IDC_OUT1MS/IDC_OUT2MS retired like IDC_CAPMS/RING1/RING2 before them)
    IDC_OUT1MS, IDC_OUT2MS, IDC_CAPMS, IDC_RING1, IDC_RING2,
    IDC_DELAY1, IDC_DELAY2, IDC_TGL_OUT2FIRST,   // v7.0.0: IDC_TGL_PINOUT retired (integrated)
    IDC_KSPF, IDC_KSPD,         // v8.4.5: retired with the calm bite (BUILT
                                // IN) -- ids stay reserved, nothing creates
                                // them (v8.2.0-8.4.4: the rows lived on
                                // TIMING; v7.1.7: IDC_BE1/IDC_BE2 retired
                                // before them, the backend keys are ini-only)
    // v8.3.0: the SETTINGS page is GONE -- the chime pills live on page 0
    // (v8.4.2: the startup row is page 0's last row); the drift trio +
    // volume_follow ids are retired with their keys
    // (reserved here like IDC_OUT1MS before them, nothing creates them).
    IDC_TGL_STARTUP,            // v6.6.6: Run-key pill (v8.4.2: the last row on page 0)
    IDC_DCORR, IDC_DINTERVAL, IDC_DEEPRESYNC,   // v8.3.0: retired (hardcoded)
    IDC_TGL_VOLFOLLOW, IDC_TGL_CHIMES,          // v8.3.0: VOLFOLLOW retired; CHIMES on page 0
    IDC_CHIMGAIN,               // v8.3.0: lives on page 0 (v7.1.7: KAHZ/KAGAIN retired)
    // page: center eq
    IDC_TGL_EQ,
    IDC_SLOT1, IDC_SLOT2, IDC_SLOT3, IDC_SLOT4, IDC_SLOT5,   // v7.1.8: save slots
                                                             // (IDC_PRE_FLAT..IDC_PRE_WARM retired)
    IDC_EQSAVE,                 // v7.1.9: SAVE TO SLOT (writes the armed slot)
    IDC_SLD_FREQ, IDC_SLD_GAIN, IDC_SLD_Q,
    IDC_LBL_FREQ, IDC_LBL_GAIN, IDC_LBL_Q,
    // v8.4.0: the four-leg controls -- the rear device combos, the gain
    // quad's two new edits, the timing quad's two offset edits.
    IDC_OUT3, IDC_GAIN_RL, IDC_GAIN_RR, IDC_OFF3,   // v8.4.11: IDC_OUT4/IDC_OFF4 retired with leg4
    IDC_OUT4,                                       // v9.1.4: leg4 is BACK -- the LFE fold target combo
    IDC_GAIN_SL, IDC_GAIN_SR,                       // v8.5.0: the surround gains (the second quad)
    IDC_ACLOCK,                                      // v9.6.1: the audio clock -- the cross-leg sync reference
};

// ---- gui state -------------------------------------------------------------
static HWND      g_hwnd          = nullptr;
static HFONT     g_fUI = nullptr, g_fUIb = nullptr,
                 g_fSml = nullptr, g_fMono = nullptr;
// v7.8.0: g_fTitle is RETIRED with the custom caption -- the native title
// bar draws its own title with the system caption font; no per-window
// caption font API exists on any Windows.
static HBRUSH    g_brBg = nullptr, g_brPanel = nullptr, g_brPanel2 = nullptr,
                 g_brLog = nullptr;
static std::string g_guiIniPath;
static int       g_tab           = 0;
// v7.0.3: the tab fade-in. guiShowPage anchors the clock and arms the 16 ms
// WM_TIMER id 2; the frame's halo and the selected tab's face/border/label
// read their strength from guiTabFade() (ease-out cubic). 0 = settled -- every
// paint then reads full strength, exactly the pre-animation look.
static ULONGLONG g_tabAnimStart  = 0;
static bool      g_fadePeriod    = false;   // v7.0.5: timeBeginPeriod(1) refcount-of-one
static const int KTAB_FADE_MS    = 170;
static double guiTabFade() {
    if (!g_tabAnimStart) return 1.0;
    const ULONGLONG dt = GetTickCount64() - g_tabAnimStart;
    if (dt >= (ULONGLONG)KTAB_FADE_MS) return 1.0;
    const double t = (double)dt / (double)KTAB_FADE_MS;
    return 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
}
static COLORREF guiLerpRGB(COLORREF a, COLORREF b, double t) {
    return RGB(GetRValue(a) + (int)((GetRValue(b) - GetRValue(a)) * t),
               GetGValue(a) + (int)((GetGValue(b) - GetGValue(a)) * t),
               GetBValue(a) + (int)((GetBValue(b) - GetBValue(a)) * t));
}
static std::map<int, bool> g_tog;            // toggle button states
static int       g_eqSel         = -1;         // v7.1.10: THE selected slot -- apply, save
                                               // and the accent all read this ONE var
                                               // (v7.1.9's armed/match pair could light
                                               // TWO faces at once; one var, one accent)
static std::vector<HWND> g_pageHw[3];          // children per page (show/hide; v8.3.0: THREE pages)
static HANDLE    g_engThread     = nullptr;
static bool      g_applyRestart  = false;   // v7.1.20: APPLY+RESTART chains off WM_APP+2
static std::atomic<int>  g_engState{0};        // 0 stopped, 1 starting, 2 running, 3 stopping
static std::atomic<int>  g_engRC{0};
static std::string g_logRing;                  // pending log lines (g_logCS-locked)
// v9.1.5 THE PANE IS GONE: the log has no GUI surface -- the uncapped
// g_logRing above (v9.1.2's promise stands) is the WHOLE engine history,
// and the DOWNLOAD LOG FOR DIAGNOSIS button writes it wherever the user
// points. The health line keeps its own g_lastHealth slot (it feeds the
// status band, never the log).
static std::string g_lastHealth;               // latest "out1 ..." health line
// v6.6.1: tray + startup
static NOTIFYICONDATAA g_nid = {};
static ULONG_PTR g_gdipToken = 0;             // v6.6.5: GDI+ session token
static bool g_trayVisible = false;             // icon currently in the tray
static bool g_startTray   = false;             // --tray: begin hidden in the tray
static bool g_userShown   = false;             // v7.1.5: the USER opened the window
                                               // (tray dbl-click / menu / second
                                               // instance) -- startup shows and the
                                               // boot yield never set it
// v7.1.6 TRAY-FIRST: the invisible tray-owner window. A --tray (startup)
// launch builds NO control window at all -- this surrogate (same window
// class, never shown) carries the tray icon and the second-instance
// messages, so a boot pop is structurally impossible: there is no window
// to show. The real control panel is built on demand (guiCreateRealWindow)
// the first time the user clicks the icon, opens the tray menu, or a
// second instance asks for the window.
static HWND g_trayWnd = nullptr;
static UINT g_taskbarCreated = 0;              // explorer restart re-adds the icon

// v7.1.5 THE BOOT POP, round two: a plain (no --tray) duplicate. Windows'
// app-restart machinery and Startup-folder shortcuts replay the exe WITHOUT
// --tray, so the v7.1.5 "--tray duplicates exit silently" gate misses them:
// one wins the mutex race and shows its own window, or signals WM_APP+4 and
// pops the hidden primary. The tell: boot machinery fires right after the
// shell comes up. This asks the shell (tray window -> explorer process) how
// long ago IT started: within kBootWindowMs of shell start = the logon
// window. Not a perfect user/boot oracle, but the tray window itself is the
// thing "the taskbar completes initialization" waits for, so boot duplicates
// always land deep inside it.
static bool withinLogonWindow(unsigned long long msWindow) {
    HWND sh = FindWindowA("Shell_TrayWnd", nullptr);
    if (!sh) sh = FindWindowA("Progman", nullptr);
    if (!sh) return false;                     // shell not up yet: not boot context
    DWORD pid = 0;
    GetWindowThreadProcessId(sh, &pid);
    if (!pid) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    FILETIME ct, ex, kt, ut, now;
    const BOOL ok = GetProcessTimes(p, &ct, &ex, &kt, &ut);
    CloseHandle(p);
    if (!ok) return false;
    GetSystemTimeAsFileTime(&now);
    const ULONGLONG shellStart = (ULONGLONG)ct.dwLowDateTime
                               | ((ULONGLONG)ct.dwHighDateTime << 32);
    const ULONGLONG nowFt      = (ULONGLONG)now.dwLowDateTime
                               | ((ULONGLONG)now.dwHighDateTime << 32);
    if (nowFt <= shellStart) return false;
    const ULONGLONG shellAgeMs = (nowFt - shellStart) / 10000ULL;   // 100 ns -> ms
    return shellAgeMs < msWindow;
}
static constexpr unsigned long long kBootWindowMs = 120000;   // 2 min after the shell came up

// v6.6.1 forward decls (helpers defined below the page builder)
static void guiRepaint(HWND w, int id);
static void guiRepaintSlots(HWND w);
static void trayAdd();               // v7.5.1: no hint param -- the hide confirmation
                                     // lives in WM_CLOSE alone, every close
static void trayRemove();
static void guiRestoreWindow();      // v7.1.6: fwd -- the tray come-up
static void guiHideToTray(HWND w);   // v7.1.6: fwd -- the close-to-tray gesture
                                     // header's void(*)(HWND) show signature
static void trayUpdateTip(bool running);   // v7.1.20: the tip tracks the engine
static void trayBalloon(const char* text); // v7.2.12: fwd -- the tray path's voice (start refusals)
static bool guiCreateRealWindow();   // v7.1.6 tray-first: deferred build, on demand
// v6.6.1 tray context-menu commands
enum { IDM_TRAY_OPEN = 900, IDM_TRAY_START, IDM_TRAY_AUTORUN, IDM_TRAY_EXIT };

// v8.3.0: THREE tabs. The SETTINGS page is GONE -- its chime controls live
// on page 0 (v8.4.2: the startup row is page 0's last row)
// and the drift trio + volume_follow went with their keys (hardcoded from
// the fielded ini: 5 / 5000 / 30 / on). With nothing left to configure
// under the old label, page 0 says what it now is:
// CONFIGURATION | TIMING | CENTER EQ.
static const char* kTabNames[3] = {
    "CONFIGURATION", "TIMING", "CENTER EQ"
};

// v6.6.4: only a close button -- fixed-size layout, close already hides to the
// tray. v7.0.9: the caption itself is custom. v7.1.17 THE FRAME THAT CANNOT
// FLASH: WM_NCCALCSIZE returns the WHOLE window as client -- no NC pixel
// anywhere for any frame painter to draw into; the bar is the client's top
// 31 px, ours forever, structurally.
// v7.1.18 THE UNFOCUS FRAME, RETIRED AT THE SOURCE: field report -- on
// losing focus the window still grew a full Luna caption (blue gradient,
// icon + title text, glossy red close button) over the bar, PERSISTENT.
// The window had no NC area, WM_NCACTIVATE answered DefWindowProc with
// lParam -1, WM_NCPAINT/0x00AE/0x00AF were all swallowed -- and the themed
// frame painter still ran on deactivation (machines with customized visual
// styles take that path regardless of the -1 convention). The caption
// existed to be painted because the window still carried WS_CAPTION: any
// themed frame engine may paint it whenever it likes. So the style goes:
// no WS_CAPTION, no caption FOR ANYONE to draw -- the artifact becomes
// structurally impossible, same argument as v7.1.17's NC removal. The DWM
// shadow survives on WS_THICKFRAME (the canonical borderless recipe:
// WS_POPUP/WS_SYSMENU + WS_THICKFRAME + WM_NCCALCSIZE 0 = the standard
// Win10 drop shadow). WS_SYSMENU stays for Alt+Space and the HTCAPTION
// right-click sysmenu; the window is fixed-size, so resize edges are
// meaningless -- WM_NCHITTEST answers HTCLIENT below the bar.
// ---- v7.1.20 DPI SCALE ------------------------------------------------------
// The manifest makes the process System-DPI-aware; these translate the
// 96-dpi design pixels into real pixels exactly once per launch. Every
// window-geometry constant goes through S() (integers) / Sf() (floats);
// the named constants below are mutable and re-derived in guiInitDpi()
// -- call sites keep their literal, design-space meaning.
static UINT g_dpi96 = 96;
static int  S(int v)          { return MulDiv(v, (int)g_dpi96, 96); }
static float Sf(float v)      { return v * (float)g_dpi96 / 96.0f; }
// v7.1.20: the scaled geometry lives HERE (single definitions -- the old
// const definitions farther down the file are gone).
static int KCLI_W     = 880, KCLI_H      = 542;        // designed client size (v9.1.5: the pane is gone -- the hint band sits under the status band)
static int KPANEL_T   = 66,  KPANEL_B    = 402;        // page panel band
static int KLOG_BOTTOM= 516;                            // v9.1.5: the hint band's top (was the pane's bottom; v9.0.2: 770)
static int kTabW[3]   = { 283, 283, 283 };   // v8.3.0: three faces fill the strip (3*283+2*4 = 857)
static int kTabGap    = 4, KSTRIP_PAD = 5, KSTRIP_FACE_Y = 6;
// v7.8.0: the in-client caption band is RETIRED with the custom chrome --
// the client is pure content space (880x620 design px, y = 0 the first row
// under the NATIVE caption). The tab strip's GPU buffer keeps its own
// g_stripW/g_stripH -- unrelated.
// guiInitDpi runs FIRST in guiMain -- before guiMakeGdi (fonts) and before
// any window exists. v7.5.3d: the manifest is PerMonitorV2 now and the
// WM_DPICHANGED hook re-runs the derivation at the new scale -- the
// "system-aware, fixed for the process lifetime" rule is retired.
static void guiApplyDpi() {
    KCLI_W     = S(880);
    KCLI_H     = S(542);
    KPANEL_T   = S(66);
    KPANEL_B   = S(402);
    KLOG_BOTTOM= S(516);
    kTabW[0] = kTabW[1] = kTabW[2] = S(283);
    kTabGap     = S(4);
    KSTRIP_PAD  = S(5);
    KSTRIP_FACE_Y = S(6);
}
static void guiInitDpi() {
    HDC sdc = GetDC(nullptr);
    if (sdc) {
        const int d = GetDeviceCaps(sdc, LOGPIXELSX);
        if (d > 0) g_dpi96 = (UINT)d;
        ReleaseDC(nullptr, sdc);
    }
    guiApplyDpi();
}

// v7.6.12 THE NATIVE RESTART -- the field: "I would just start over and not
// rely on a custom window (if at all), and try to draw something just below
// the titlebar buttons." The window is a PLAIN NATIVE WS_OVERLAPPEDWINDOW:
// the caption, the icon, the three caption buttons, their hover states, the
// red close, the snap layouts, the maximize, the resize edges, the shadow,
// the activation fades and the DPI story are all WINDOWS' OWN -- pixel-
// perfect by definition at every scale, with nothing left to chase. The
// v7.1.24 main.c recipe (WS_THICKFRAME | WS_SYSMENU without WS_CAPTION +
// the WM_NCCALCSIZE insets + the in-client bar) is retired whole.
// v7.8.0 finishes it: the one-file window header that carried the ledger
// is retired too -- tsTrackChild / tsRelayoutChildren (this file) are the
// one piece of plumbing kept.

// v7.6.12: the frame-inset calculator is retired with the custom NC
// geometry -- AdjustWindowRectEx answers the creation size for the full
// native frame, and no WM_WINDOWPOSCHANGING pin or GETMINMAXINFO clamp
// hangs off hand-computed insets anymore.

// v7.6.12: THE BAR MACHINERY IS RETIRED WHOLE. The memory bar buffer
// (guiBarBufEnsure), the glass-sheet state and its byte patch, the
// activation force latches, guiRenderBar and guiPaintBar all go: the
// native caption paints itself, and nothing in this file answers for it
// anymore. ("I would just start over and not rely on a custom window (if
// at all), and try to draw something just below the titlebar buttons.")

static Gdiplus::Color GCol(COLORREF c, BYTE a = 255);   // fwd (defined below)

// ---- fonts / brushes -------------------------------------------------------
static void applyTheme(int i);   // v7.0.0: forward decl (defined right below guiMakeGdi)
// v7.5.3d: re-runnable -- the WM_DPICHANGED hook re-creates the four fonts
// at the new scale (the old ones die first).
static void guiMakeFonts() {
    if (g_fUI)   { DeleteObject(g_fUI);   g_fUI   = nullptr; }
    if (g_fUIb)  { DeleteObject(g_fUIb);  g_fUIb  = nullptr; }
    if (g_fSml)  { DeleteObject(g_fSml);  g_fSml  = nullptr; }
    if (g_fMono) { DeleteObject(g_fMono); g_fMono = nullptr; }
    g_fUI   = CreateFontA(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fUIb  = CreateFontA(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fSml  = CreateFontA(-S(11), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    g_fMono = CreateFontA(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          FIXED_PITCH | FF_MODERN, "Consolas");
    // v7.8.0: the NONCLIENTMETRICS caption font is retired with the custom
    // caption -- the native title bar owns its own title text.
}

static void guiMakeGdi() {
    // v7.1.8: the Marlett close-glyph font is RETIRED -- the bar's X is the
    // modern thin caption shape, two antialiased GDI+ pen strokes (see
    // guiRenderBar). (The Times New Roman header font is retired with the
    // in-window header text it served.)
    // v7.1.20: the pixel heights scale with the DPI (S of the design px).
    guiMakeFonts();
    applyTheme(g_themeSaved);   // v7.0.0: the theme owns the brushes now; v7.0.4: the ini's gui_theme wins (default 0 = DARK CYAN)
}

// v7.6.12: guiOnDpiChanged is retired -- the WM_DPICHANGED case in
// guiWndProc does the whole standard dance now (suggested rect, scale,
// fonts, ledger re-seat). The strip's GPU-state release is still needed
// there:
static void guiStripGpuRelease();   // v7.0.7 (defined with the tab strip)

// (v7.0.6's DWM dark-mode caption helper is retired with the DWM caption
// itself -- v7.0.9 paints the bar from the live guic:: colors instead.)
static void guiApplyDwmMode();   // v7.7.5: THE DIAL -- defined with the frame section

// v7.8.0: the native caption takes its dark/light look from the immersive
// dark-mode attribute (guiApplyDwmMode below re-dials it from the theme on
// every switch); DWMWA_CAPTION_COLOR/DWMWA_TEXT_COLOR stay untouched -- on
// Windows 10 they fail silently and no per-window caption font API exists
// on any Windows. The client face reads guic:: live, so a theme switch
// needs no re-seed call at all -- the RDW below repaints it like any other
// client pixel.

// v7.0.0: live theme switch -- commit colors + brushes, then ONE synchronous
// repaint of the whole tree, bar included, so nothing can show old colors.
static void applyTheme(int i) {
    g_theme = i % 11;   // v7.1.8: eleven themes
    const GuiTheme& t = kThemes[g_theme];
    guic::cBg = t.bg;           guic::cPanel   = t.panel;   guic::cPanel2 = t.panel2;
    guic::cPanelHi = t.panelHi; guic::cLine    = t.line;    guic::cText   = t.text;
    guic::cDim = t.dim;         guic::cAccent  = t.accent;  guic::cAccentDk = t.accentDk;
    guic::cOnText = t.onText;   guic::cStop    = t.stop;    guic::cLog    = t.log;
    guic::cLogBg = t.logBg;
    #define TSREBR(b, c) do { if (b) DeleteObject(b); (b) = CreateSolidBrush(c); } while (0)
    TSREBR(g_brBg,     guic::cBg);
    TSREBR(g_brPanel,  guic::cPanel);
    TSREBR(g_brPanel2, guic::cPanel2);
    TSREBR(g_brLog,    guic::cLogBg);
    #undef TSREBR
    // v7.7.5 THE DIAL (v7.8.0: still the law): the theme changed, and with
    // it the titlebar's mode -- the theme background's HSL lightness re-picks
    // the immersive dark-mode attribute right here, in the same transaction
    // as the colors and the brushes, so the NATIVE caption follows the theme
    // (dark themes -> dark titlebar + white ink, light themes -> the
    // reverse).
    guiApplyDwmMode();
    if (g_hwnd) {
        SetWindowTextA(GetDlgItem(g_hwnd, IDC_THEME), t.name);
        // v7.8.0: no bar to recolor synchronously -- the native caption
        // renders its own active/inactive states, and the RDW_FRAME flag
        // below repaints it against the freshly dialed mode.
        RedrawWindow(g_hwnd, nullptr, nullptr,
                     RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
        // v7.0.9: the tabbar's new colors must be ON SCREEN before the click
        // handler returns. The RDW_ALLCHILDREN pass above repaints the strip
        // in theory, but three field reports in a row say the tabbar lands
        // late on real hardware -- so the strip now gets an EXPLICIT
        // invalidate + UpdateWindow: a synchronous WM_PAINT that runs the
        // GPU pass and its Present right here, with the new guic:: colors
        // already copied. No dependency on paint ordering, RDW flags or DWM
        // catching up.
        if (HWND ts = GetDlgItem(g_hwnd, IDC_TABSTRIP)) {
            InvalidateRect(ts, nullptr, FALSE);
            UpdateWindow(ts);
        }
    }
}

// ---- v6.6.5 CONDENSED GEOMETRY: the whole frame is tighter -- client 880x620
// (was 1000x750), 34px row pitch (was 38), slimmer bars everywhere.
static const int COLA_X = 24, COLB_X = 460, LBL_W = 160, CTL_W = 200;
// (KCLI_W/KCLI_H/KLOG_BOTTOM/KPANEL_T/KPANEL_B are defined -- and scaled --
// in the v7.1.20 DPI block above.)
static const int KHDR_Y = 94, KROW0 = 120;   // page header / first row / pitch

// ---- small drawing helpers (v6.6.5: GDI+ -- everything the eye sees is AA) --
static Gdiplus::Color GCol(COLORREF c, BYTE a) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

// v7.8.0: GBand (the band's 254-alpha clamp) is retired with the caption
// band -- no extend sheet exists anymore, every client fill rides the
// normal opaque path.

// rounded-rect path out of four arcs -- the AA replacement for guiRoundRect
static Gdiplus::GraphicsPath* guiRoundPathInset(const Gdiplus::Rect& rin, int rad, int inset) {
    // v6.6.7: the path is inset 1px inside the item rect -- a stroke ON the
    // boundary loses its outer half to the control DC clip; inset, the full
    // stroke shows and its AA blends against our own dark erase.
    const Gdiplus::Rect r(rin.X + inset, rin.Y + inset,
                          rin.Width - 2 * inset, rin.Height - 2 * inset);
    Gdiplus::GraphicsPath* p = new Gdiplus::GraphicsPath();
    const int d = rad * 2;
    p->AddArc(r.X, r.Y, d, d, 180, 90);
    p->AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p->AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p->AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p->CloseFigure();
    return p;
}
static Gdiplus::GraphicsPath* guiRoundPath(const Gdiplus::Rect& rin, int rad) {
    return guiRoundPathInset(rin, rad, 1);
}

static std::wstring guiWide(const char* s) {
    std::wstring w;
    if (s && *s) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
        if (n > 1) {
            w.resize(n - 1);
            MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
        }
    }
    return w;
}

// antialiased single-line text; align: 0 center, 1 left, 2 right
static void guiAAString(Gdiplus::Graphics& g, HDC dc, const RECT& rc, const char* txt,
                        COLORREF col, HFONT f, int align) {
    const std::wstring wt = guiWide(txt);
    if (wt.empty()) return;
    Gdiplus::Font gf(dc, f);
    Gdiplus::StringFormat sf;
    sf.SetAlignment(align == 1 ? Gdiplus::StringAlignmentNear :
                    align == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentCenter);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoFitBlackBox);
    sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::SolidBrush br(GCol(col));
    const Gdiplus::RectF rf((Gdiplus::REAL)rc.left, (Gdiplus::REAL)rc.top,
                            (Gdiplus::REAL)(rc.right - rc.left), (Gdiplus::REAL)(rc.bottom - rc.top));
    g.DrawString(wt.c_str(), (INT)wt.size(), &gf, rf, &sf, &br);
}

// ---- v6.6.5: the TidyVision watermark (GDI+) --------------------------------
// Bottom-right, Arial Bold, antialiased, filled with a TRUE vertical linear
// gradient brush (top orange -> bottom cyan). Drawn inside WM_PAINT, so it
// never flickers. Replaces the v6.6.3/4 clip-path + pattern-brush build.
static void guiWatermark(Gdiplus::Graphics& g) {
    static const char*  kWM = "Property of TidyVision - Copyright 2026-beyond";
    static const std::wstring wt = guiWide(kWM);
    if (wt.empty() || !g_hwnd) return;
    RECT crc = { 0, 0, 880, 620 };
    GetClientRect(g_hwnd, &crc);
    // v7.8.0: plain client space -- no caption band to subtract; the
    // watermark centers in the strip between the log pane and the client
    // bottom edge.
    Gdiplus::FontFamily ff(L"Arial");
    Gdiplus::Font f(&ff, (Gdiplus::REAL)S(13), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::StringFormat sf;
    sf.SetAlignment(Gdiplus::StringAlignmentNear);
    sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                      Gdiplus::StringFormatFlagsNoFitBlackBox);
    // v7.1.5 THE CACHED MEASURE: MeasureString ran on EVERY frame render --
    // every hover, every focus ring, every status tick paid a GDI+ layout
    // pass for text that never changes, and that cost landed between mouse
    // moves (the field: "mouse inputs too spaced out in time"). The window
    // is fixed-size; measure ONCE, reuse forever.
    static Gdiplus::RectF mrCached(0, 0, 0, 0);
    static bool measured = false;
    if (!measured) {
        const Gdiplus::RectF lay(0, 0, (Gdiplus::REAL)crc.right, (Gdiplus::REAL)crc.bottom);
        g.MeasureString(wt.c_str(), (INT)wt.size(), &f, lay, &sf, &mrCached);
        measured = true;
    }
    const Gdiplus::RectF& mr = mrCached;
    if (mr.Width <= 0) return;
    // centered in the strip below the log pane; right edge 14px off the client edge
    const Gdiplus::REAL x = (Gdiplus::REAL)(crc.right - S(14)) - mr.Width;
    const Gdiplus::REAL y = (Gdiplus::REAL)KLOG_BOTTOM
                          + ((Gdiplus::REAL)(crc.bottom - KLOG_BOTTOM) - mr.Height) / 2.0f;
    const Gdiplus::RectF tr(x, y, mr.Width, mr.Height);
    Gdiplus::LinearGradientBrush lb(tr, GCol(RGB(255, 138, 42)),
                                    GCol(RGB(0, 229, 238)), Gdiplus::LinearGradientModeVertical);
    g.DrawString(wt.c_str(), (INT)wt.size(), &f, tr, &sf, &lb);
}

// ---- control factories -----------------------------------------------------

static void regPage(HWND h) { g_pageHw[g_tab].push_back(h); }

// DarkMode_Explorer when the OS has it (1809+); controls without it fall
// back to the WM_CTLCOLOR* handlers below -- both land on the same palette.
static void guiDarkCtl(HWND h) {
    typedef HRESULT (WINAPI *SWTFN)(HWND, LPCWSTR, LPCWSTR);
    static SWTFN f = nullptr;
    if (!f) { HMODULE ux = LoadLibraryA("uxtheme.dll"); if (ux) f = (SWTFN)GetProcAddress(ux, "SetWindowTheme"); }
    if (f) f(h, L"DarkMode_Explorer", nullptr);
}

// ---- v9.1.5: the log pane's flicker buffer is RETIRED with the pane -------
// (v7.1.5's subclassed memory-blit painter lived and died with the EDIT
// control; the log is the ring now, saved on demand.)

// ---- v7.8.0: the DPI child ledger (local) ------------------------------------
// Children register here in DESIGN px; on WM_DPICHANGED tsRelayoutChildren()
// re-positions every tracked child at the new scale, re-seats its font (a
// pointer into the host's HFONT slot -- guiMakeFonts re-creates the font
// first) and runs its per-child fixup (combobox item heights). With the
// native caption owning the titlebar, the ledger's coordinates are plain
// client space -- y = 0 is the first content row below the native frame.
struct TsKid {
    HWND    h;
    int     x, y, w, ht;        // design px, client space
    HFONT*  font;               // the host's font slot, re-sent after a move
    int     comboItemH;         // > 0: CB_SETITEMHEIGHT(-1) after the move
};
static std::vector<TsKid> g_kids;
static void tsTrackChild(HWND h, int x, int y, int w, int ht,
                         HFONT* font = nullptr, int comboItemH = 0) {
    for (auto& k : g_kids)
        if (k.h == h) { k.x = x; k.y = y; k.w = w; k.ht = ht;
                        k.font = font; k.comboItemH = comboItemH; return; }
    g_kids.push_back({ h, x, y, w, ht, font, comboItemH });
}
static void tsRelayoutChildren() {
    for (auto& k : g_kids) {
        if (!k.h || !IsWindow(k.h)) continue;
        SetWindowPos(k.h, nullptr,
                     S(k.x), S(k.y), S(k.w), S(k.ht),
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (k.font && *k.font) SendMessageW(k.h, WM_SETFONT, (WPARAM)*k.font, TRUE);
        if (k.comboItemH > 0) {
            SendMessageW(k.h, CB_SETITEMHEIGHT, (WPARAM)-1, (LPARAM)S(k.comboItemH));
            InvalidateRect(k.h, nullptr, FALSE);
        }
    }
}

static HWND mkLabel(HWND w, int id, int x, int y, int cw, const char* txt, HFONT f, int ch = 20) {
    // v7.1.20: design px in, real px out (DPI scale).
    // v7.8.0: plain client space -- the native caption owns the titlebar,
    // so y = 0 is the first content row (no strip lead).
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);
    HWND h = CreateWindowExA(0, "STATIC", txt, WS_CHILD | WS_VISIBLE,
                             x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)(f ? f : g_fUI), TRUE);
    tsTrackChild(h, dx, dy, dw2, dh, (f == g_fUIb) ? &g_fUIb : &g_fUI);
    regPage(h);
    return h;
}

static HWND mkEdit(HWND w, int id, int x, int y, int cw, int ch, const char* val) {
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);   // v7.1.20: DPI scale
    HWND h = CreateWindowExA(0, "EDIT", val,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
        x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    guiDarkCtl(h);
    tsTrackChild(h, dx, dy, dw2, dh, &g_fUI);
    regPage(h);
    return h;
}

static HWND mkBtn(HWND w, int id, int x, int y, int cw, int ch, const char* txt) {
    // NOTE: deliberately NOT regPage()d here -- the tab strip and the
    // START/APPLY/SAVE bar live on every page. Page-bound buttons (toggles,
    // presets, REFRESH) are registered by their builders (v6.6.2).
    const int dx = x, dy = y, dw2 = cw, dh = ch;
    x = S(x); y = S(y); cw = S(cw); ch = S(ch);   // v7.1.20: DPI scale
    HWND h = CreateWindowExA(0, "BUTTON", txt,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        x, y, cw, ch, w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUIb, TRUE);
    tsTrackChild(h, dx, dy, dw2, dh, &g_fUIb);
    return h;
}

static HWND mkCombo(HWND w, int id, int x, int y, bool listOnly) {
    const int dx = x, dy = y;
    x = S(x); y = S(y);   // v7.1.20: DPI scale
    HWND h = CreateWindowExA(0, "COMBOBOX", nullptr,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_AUTOHSCROLL |
        (listOnly ? CBS_DROPDOWNLIST : CBS_DROPDOWN),
        x, y, S(CTL_W), S(220), w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    SendMessageA(h, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SendMessageA(h, CB_SETITEMHEIGHT, (WPARAM)-1, S(16));
    guiDarkCtl(h);
    tsTrackChild(h, dx, dy, CTL_W, 220, &g_fUI, 16);
    regPage(h);
    return h;
}

// ---- v6.6.8: the EQ sliders are owner-drawn ---------------------------------
// Stock TRACKBAR_CLASSA flashed white before the dark chrome landed even
// under DarkMode_Explorer. Ours never erases (WM_ERASEBKGND -> 1) and paints
// groove + thumb GDI+ opaque: no white frame can exist. Drag reports through
// the SAME WM_HSCROLL, so parent handling did not change.
struct Sld { int lo, hi, pos; bool drag; };
static std::map<HWND, Sld> g_sld;

static int sldGetPos(HWND h) {
    const auto it = g_sld.find(h);
    return it != g_sld.end() ? it->second.pos : 0;
}
static void sldSetPos(HWND h, int p, bool redraw) {
    const auto it = g_sld.find(h);
    if (it == g_sld.end()) return;
    if (p < it->second.lo) p = it->second.lo;
    if (p > it->second.hi) p = it->second.hi;
    it->second.pos = p;
    if (redraw) InvalidateRect(h, nullptr, FALSE);
}

static void sldPaint(HWND h) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    FillRect(dc, &rc, g_brPanel);          // exact opaque pixels FIRST (v6.6.7 rule)
    const Sld& s = g_sld[h];
    const int x0 = 10, x1 = rc.right - 10;
    const int cy = (rc.top + rc.bottom) / 2;
    const float t  = (s.hi > s.lo) ? (float)(s.pos - s.lo) / (float)(s.hi - s.lo) : 0.0f;
    const int   tx = x0 + (int)(t * (x1 - x0) + 0.5f);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    {   // groove: full travel, then the traveled part in accent
        Gdiplus::GraphicsPath* p = guiRoundPath(Gdiplus::Rect(x0, cy - 3, x1 - x0, 6), 3);
        Gdiplus::SolidBrush gb(GCol(guic::cLine));
        g.FillPath(&gb, p);
        delete p;
        if (tx > x0) {
            Gdiplus::GraphicsPath* f = guiRoundPath(Gdiplus::Rect(x0, cy - 3, tx - x0, 6), 3);
            Gdiplus::SolidBrush fb(GCol(guic::cAccentDk));
            g.FillPath(&fb, f);
            delete f;
        }
    }
    {   // thumb: rounded grip, accent border while dragging
        Gdiplus::GraphicsPath* p = guiRoundPath(Gdiplus::Rect(tx - 7, cy - 11, 14, 22), 6);
        Gdiplus::SolidBrush fb(GCol(s.drag ? guic::cPanelHi : guic::cPanel2));
        Gdiplus::Pen        pb(GCol(s.drag ? guic::cAccent : guic::cLine), 1.0f);
        g.FillPath(&fb, p);
        g.DrawPath(&pb, p);
        delete p;
    }
    if (GetFocus() == h) {   // v7.1.4: the keyboard focus cue -- dashed accent ring
        Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
        fp.SetDashStyle(Gdiplus::DashStyleDash);
        g.DrawRectangle(&fp, Gdiplus::Rect(4, 3, rc.right - rc.left - 8, rc.bottom - rc.top - 6));
    }
    EndPaint(h, &ps);
}

static void sldUpdateFromX(HWND h, Sld& s, LPARAM lp) {
    RECT rc;
    GetClientRect(h, &rc);
    const int x0 = 10, x1 = rc.right - 10;
    int x = (short)LOWORD(lp);
    if (x < x0) x = x0;
    if (x > x1) x = x1;
    s.pos = s.lo + (int)((float)(x - x0) * (float)(s.hi - s.lo) / (float)(x1 - x0) + 0.5f);
    InvalidateRect(h, nullptr, FALSE);
}

static LRESULT CALLBACK sldProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Sld& s = g_sld[h];
    switch (m) {
    case WM_ERASEBKGND:
        return 1;                      // the white flash cannot exist here
    case WM_LBUTTONDOWN:
        SetCapture(h);
        SetFocus(h);                   // v7.1.4: a click gives the slider keyboard focus
        s.drag = true;
        sldUpdateFromX(h, s, lp);
        SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        return 0;
    case WM_MOUSEMOVE:
        if (s.drag && GetCapture() == h) {
            sldUpdateFromX(h, s, lp);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        }
        return 0;
    case WM_CAPTURECHANGED:
        s.drag = false;
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (s.drag) {
            s.drag = false;
            ReleaseCapture();
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, s.pos), (LPARAM)h);
        }
        return 0;
    case WM_PAINT:
        sldPaint(h);
        return 0;
    // v7.1.4 KEYBOARD: the slider is a first-class tab stop. Arrows adjust
    // the value (DLGC_WANTARROWS keeps them away from IsDialogMessage's
    // focus logic); focus paints the dashed ring in sldPaint.
    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN: {
        int step = (s.hi > s.lo) ? (s.hi - s.lo) / 50 : 1;
        if (step < 1) step = 1;
        int np = s.pos;
        if      (wp == VK_LEFT || wp == VK_DOWN) np = s.pos - step;
        else if (wp == VK_RIGHT || wp == VK_UP)  np = s.pos + step;
        else break;
        if (np < s.lo) np = s.lo;
        if (np > s.hi) np = s.hi;
        if (np != s.pos) {
            s.pos = np;
            InvalidateRect(h, nullptr, FALSE);
            SendMessageA(GetParent(h), WM_HSCROLL, MAKEWPARAM(SB_THUMBTRACK, s.pos), (LPARAM)h);
        }
        return 0; }
    }
    return DefWindowProcA(h, m, wp, lp);
}

static HWND mkSlider(HWND w, int id, int x, int y, int cw, int lo, int hi) {
    const int dx = x, dy = y, dw2 = cw;
    x = S(x); y = S(y); cw = S(cw);   // v7.1.20: DPI scale
    static bool sldClass = false;      // registered once
    if (!sldClass) {
        WNDCLASSA wc = {};
        wc.lpfnWndProc   = sldProc;
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "ts_slider";
        RegisterClassA(&wc);
        sldClass = true;
    }
    HWND h = CreateWindowExA(0, "ts_slider", "", WS_CHILD | WS_VISIBLE | WS_TABSTOP,   // v7.1.4: a tab stop
                             x, y, cw, S(28), w, (HMENU)(INT_PTR)id, nullptr, nullptr);
    tsTrackChild(h, dx, dy, dw2, 28);   // the dpi ledger (no font)
    g_sld[h] = { lo, hi, lo, false };
    InvalidateRect(h, nullptr, FALSE);   // paint with the REAL range once set
    regPage(h);
    return h;
}

// one ini row: label + edit box
static void row(HWND w, int colX, int y, const char* label, int id, const char* val) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    mkEdit(w, id, colX + LBL_W + 6, y, CTL_W, 22, val);
}

// one ini row: label + ON/OFF pill
static void tglRow(HWND w, int colX, int y, const char* label, int id, bool on) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    HWND b = mkBtn(w, id, colX + LBL_W + 6, y, 60, 22, "");
    regPage(b);                        // v6.6.2: the pill lives on THIS page
    g_tog[id] = on;
}

static void header(HWND w, int colX, int y, const char* txt) {
    static int hdrId = 600;
    mkLabel(w, hdrId++, colX, y, 400, txt, g_fUIb);
}

static void note(HWND w, int colX, int y, const char* txt, int lines) {
    mkLabel(w, 0, colX, y, 406, txt, g_fSml, lines * 15 + 4);   // the helper scales
}

// ---- EQ slider mapping (freq and Q on log scales, gain linear) ------------
static int freqToPos(float f) {
    if (f < 20.0f) f = 20.0f; if (f > 20000.0f) f = 20000.0f;
    return (int)(1000.0 * log((double)f / 20.0) / log(1000.0) + 0.5);
}
static float posToFreq(int p) { return (float)(20.0 * pow(1000.0, (double)p / 1000.0)); }
static int qToPos(float q) {
    if (q < 0.1f) q = 0.1f; if (q > 10.0f) q = 10.0f;
    return (int)(1000.0 * log((double)q / 0.1) / log(100.0) + 0.5);
}
static float posToQ(int p) { return (float)(0.1 * pow(100.0, (double)p / 1000.0)); }

// ---- v7.1.8 the EQ save slots ----------------------------------------------
// The four built-in presets (FLAT/DIALOGUE/BASS/WARMTH) are retired: the five
// buttons are USER slots now. Left-click applies a slot (empty slots say so);
// right-click (WM_CONTEXTMENU) saves the current sliders + the EQ pill into
// it and splices the ini immediately -- same save model as the theme button.
// Slot 1 ships reserved with the field's dialogue curve: 387 Hz, +3.5 dB,
// Q 0.30. freq <= 0 marks an empty slot.
static bool guiSaveIni();                 // fwd: defined below the ini section
static void guiRepaintSlots(HWND w);      // fwd: defined with the repaint helpers
static void guiSetStatus(HWND w, const char* s);   // fwd: defined in the frame section

static void guiUpdateEqLabels(HWND w) {
    char b[96];
    const int pf = sldGetPos(GetDlgItem(w, IDC_SLD_FREQ));
    const int pg = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN));
    const int pq = sldGetPos(GetDlgItem(w, IDC_SLD_Q));
    const float f = posToFreq(pf), g = pg * 0.5f, q = posToQ(pq);
    if (f >= 1000.0f) snprintf(b, sizeof(b), "PEAK FREQUENCY     %.2f kHz", f / 1000.0f);
    else              snprintf(b, sizeof(b), "PEAK FREQUENCY     %.0f Hz", f);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_FREQ), b);
    snprintf(b, sizeof(b), "BOOST     %+.1f dB", g);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_GAIN), b);
    snprintf(b, sizeof(b), "SHARPNESS (Q)     %.2f", q);
    SetWindowTextA(GetDlgItem(w, IDC_LBL_Q), b);
}

static void guiApplySlot(HWND w, int i) {
    g_eqSel = i;                      // v7.1.10: one var -- the click selects AND
                                      // arms the slot; the accent survives slider
                                      // tweaks so the SAVE target stays visible
    if (g_cfg.eqSlotF[i] <= 0.0f) {   // empty slot -- arm it, keep the sliders
        char b[128];
        snprintf(b, sizeof(b),
                 "slot %d is empty -- set the curve, then press SAVE TO SLOT",
                 i + 1);
        guiSetStatus(w, b);
        guiRepaintSlots(w);
        return;
    }
    g_tog[IDC_TGL_EQ] = g_cfg.eqSlotOn[i];
    sldSetPos(GetDlgItem(w, IDC_SLD_FREQ), freqToPos(g_cfg.eqSlotF[i]), TRUE);
    sldSetPos(GetDlgItem(w, IDC_SLD_GAIN), (int)(g_cfg.eqSlotG[i] * 2.0f), TRUE);
    sldSetPos(GetDlgItem(w, IDC_SLD_Q),    qToPos(g_cfg.eqSlotQ[i]), TRUE);
    guiUpdateEqLabels(w);
    guiRepaint(w, IDC_TGL_EQ);   // v6.6.1: pill + slots repaint themselves
    guiRepaintSlots(w);
}

// right-click a slot (or the SAVE TO SLOT button): the sliders' current
// curve + the EQ pill land in the slot and the ini is spliced at once
// (v7.1.8; same model as the theme click). v7.1.9: the button saves the
// ARMED slot -- clicking a slot arms it and survives slider tweaks.
static void guiSaveSlot(HWND w, int i) {
    g_cfg.eqSlotOn[i] = g_tog[IDC_TGL_EQ];
    g_cfg.eqSlotF[i]  = posToFreq(sldGetPos(GetDlgItem(w, IDC_SLD_FREQ)));
    g_cfg.eqSlotG[i]  = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN)) * 0.5f;
    g_cfg.eqSlotQ[i]  = posToQ(sldGetPos(GetDlgItem(w, IDC_SLD_Q)));
    // the live EQ mirrors what is on screen, so the saved ini stays coherent
    g_cfg.centerEq     = g_tog[IDC_TGL_EQ];
    g_cfg.centerEqFreq = g_cfg.eqSlotF[i];
    g_cfg.centerEqGain = g_cfg.eqSlotG[i];
    g_cfg.centerEqQ    = g_cfg.eqSlotQ[i];
    g_eqSel  = i;
    const bool ok = guiSaveIni();
    guiUpdateEqLabels(w);
    guiRepaint(w, IDC_TGL_EQ);
    guiRepaintSlots(w);
    char b[128];
    snprintf(b, sizeof(b),
             "%s to slot %d: %.0f Hz / %+.1f dB / Q %.2f",
             ok ? "saved" : "save FAILED", i + 1,
             g_cfg.eqSlotF[i], g_cfg.eqSlotG[i], g_cfg.eqSlotQ[i]);
    guiSetStatus(w, b);
}

// ---- live device enumeration for the pickers -------------------------------
static void guiEnumNames(std::vector<std::string>& pb, std::vector<std::string>& cp) {
    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) return;
    ma_device_info* p = nullptr; ma_uint32 np = 0;
    ma_device_info* c = nullptr; ma_uint32 nc = 0;
    if (ma_context_get_devices(&ctx, &p, &np, &c, &nc) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < np; ++i) pb.push_back(p[i].name);
        // v9.5.1d OUTPUTS-ONLY, PLAIN (field-directed: "only the
        // outputs on the cable input list, no more inputs"). The
        // capture-input picker lists RENDER endpoints only, PLAIN
        // names -- no capture fill, no " -- output" tag anywhere. The
        // workflow sources a render endpoint (VB VAC's "CABLE Input");
        // the engine stays dual-mode underneath (the key, the resolver),
        // but the picker offers what the field asked for: outputs only.
        for (ma_uint32 i = 0; i < np; ++i) cp.push_back(p[i].name);
    }
    ma_context_uninit(&ctx);
}

static void guiFillCombos(HWND w) {
    std::vector<std::string> pb, cp;
    guiEnumNames(pb, cp);
    const int ids[5] = { IDC_OUT1, IDC_OUT2, IDC_OUT3, IDC_OUT4, IDC_INDEV };  // 0..3 playback (v9.1.4: leg4's fold target); 4 capture
    for (int k = 0; k < 5; ++k) {
        HWND h = GetDlgItem(w, ids[k]);
        char cur[512]; GetWindowTextA(h, cur, sizeof(cur));
        SendMessageA(h, CB_RESETCONTENT, 0, 0);
        const std::vector<std::string>& v = (k < 4) ? pb : cp;   // v9.1.4: four playback combos
        for (size_t i = 0; i < v.size(); ++i)
            SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)v[i].c_str());
        if (cur[0]) SetWindowTextA(h, cur);
    }
}

// ---- ini values <-> gui ----------------------------------------------------
static std::string boolText(bool b) { return b ? "on" : "off"; }

static std::string cfgValueText(const std::string& key) {
    char b[512];
    if      (key == "delay1_ms")         { snprintf(b, 64, "%g", g_cfg.delay1Ms); return b; }
    if      (key == "delay2_ms")         { snprintf(b, 64, "%g", g_cfg.delay2Ms); return b; }
    if      (key == "latency_ms")        { snprintf(b, 64, "%g", g_cfg.latencyMs); return b; } // v9.6.6
    else if (key == "offset3_ms")        { snprintf(b, 64, "%g", g_cfg.offset3Ms); return b; }   // v8.4.0
    else if (key == "gain_l")            { snprintf(b, 64, "%g", g_cfg.gainL);     return b; }
    else if (key == "gain_r")            { snprintf(b, 64, "%g", g_cfg.gainR);     return b; }
    else if (key == "gain_lfe")          { snprintf(b, 64, "%g", g_cfg.gainLfe);   return b; }
    else if (key == "gain_center")       { snprintf(b, 64, "%g", g_cfg.gainCenter);return b; }
    else if (key == "gain_rl")           { snprintf(b, 64, "%g", g_cfg.gainRl);   return b; }   // v8.4.0
    else if (key == "gain_rr")           { snprintf(b, 64, "%g", g_cfg.gainRr);   return b; }   // v8.4.0
    else if (key == "gain_sl")           { snprintf(b, 64, "%g", g_cfg.gainSl);   return b; }   // v8.5.0
    else if (key == "gain_sr")           { snprintf(b, 64, "%g", g_cfg.gainSr);   return b; }
    else if (key == "chime_gain")        { snprintf(b, 64, "%g", g_cfg.chimeGain); return b; }
    else if (key == "center_eq_freq")    { snprintf(b, 64, "%g", g_cfg.centerEqFreq); return b; }
    else if (key == "center_eq_gain")    { snprintf(b, 64, "%g", g_cfg.centerEqGain); return b; }
    else if (key == "center_eq_q")       { snprintf(b, 64, "%g", g_cfg.centerEqQ); return b; }
    else if (key == "surround_bass")     return boolText(g_cfg.surroundBass);              // v8.5.1
    else if (key == "parallel_mix")      return boolText(g_cfg.parallelMix);              // v9.3.0: the mix crew
    else if (key == "surround_bass_freq"){ snprintf(b, 64, "%g", g_cfg.surroundBassFreq); return b; }
    else if (key == "surround_bass_gain"){ snprintf(b, 64, "%g", g_cfg.surroundBassGain); return b; }
    else if (key == "surround_bass_q")   { snprintf(b, 64, "%g", g_cfg.surroundBassQ); return b; }
    // v7.1.8: the five EQ save slots
    else if (key.rfind("eq_slot", 0) == 0 && key.size() > 8 &&
             key[7] >= '1' && key[7] <= '5') {
        const int n = key[7] - '1';
        const std::string t = key.substr(8);
        if      (t == "_on")   return boolText(g_cfg.eqSlotOn[n]);
        else if (t == "_freq") { snprintf(b, 64, "%g", g_cfg.eqSlotF[n]); return b; }
        else if (t == "_gain") { snprintf(b, 64, "%g", g_cfg.eqSlotG[n]); return b; }
        else if (t == "_q")    { snprintf(b, 64, "%g", g_cfg.eqSlotQ[n]); return b; }
    }
    else if (key == "center_eq")         return boolText(g_cfg.centerEq);
    else if (key == "out2_first")        return boolText(g_cfg.out2First);   // v9.5.1: always "on"
    else if (key == "chimes")            return boolText(g_cfg.chimes);
    else if (key == "input_device")      return g_cfg.inputDevice;
    else if (key == "input_is_output")   return boolText(g_cfg.inputIsOutput);   // v9.5.1c: the real value (v9.4.0)
    else if (key == "packet_mode")      return boolText(g_cfg.packetMode);      // v9.5.0
    else if (key == "audio_clock") {                                                        // v9.6.1
        switch (g_cfg.audioClock) {
            case -1: return "off";
            case 1:  return "leg2";
            case 2:  return "leg3";
            default: return "leg1";
        }
    }
    else if (key == "output_device1")    return g_cfg.outputDevice1;
    else if (key == "output_device2")    return g_cfg.outputDevice2;
    else if (key == "output_device3")    return g_cfg.outputDevice3;   // v8.4.0
    else if (key == "output_device4")    return g_cfg.outputDevice4;   // v9.1.4: leg4's fold target
    else if (key == "volume_endpoint")   return g_cfg.inputDevice;   // v9.5.1: retired -- the value follows input_device
    else if (key == "gui_theme")        { snprintf(b, 64, "%u", (unsigned)g_theme); return b; }
    else if (key == "startup_engine")   return boolText(g_cfg.startupEngine);   // v7.1.2
    else if (key == "gui_window_x")     { snprintf(b, 64, "%d", g_guiWinX); return b; }   // v7.1.20
    else if (key == "gui_window_y")     { snprintf(b, 64, "%d", g_guiWinY); return b; }   // v7.1.20
    return "";
}

// every key the window can write, in canonical order (for appending)
// v8.2.0: out1ms/out2ms are GONE from the list (engine constants now) -- a
// stale line in an old ini is copied verbatim by the save and ignored at
// load, exactly like cap_ms / ring1_ms / ring2_ms before them.
// v8.3.0: volume_follow + the drift trio are GONE with them (hardcoded
// constants); a stale line rides the same verbatim-copy path. v8.4.0:
// lfe_fold is GONE too (the fold is built in, always on). v8.4.5:
// ks_period_frames / ks_periods join them -- THE CALM BITE is built in.
// v9.0.1: backend1/backend2 join them -- WDM-KS is removed; a stale line
// rides the same verbatim-copy path.
static const char* kIniKeys[] = {
    "delay1_ms", "delay2_ms", "offset3_ms",                    // v8.4.0 rears (v8.4.11: offset4_ms retired)
    "latency_ms",                                              // v9.6.6: the packet ring's depth above the delay prefill
    "input_device", "input_is_output", "packet_mode",         // v9.5.0: per-packet trim + ASRC
    "audio_clock",                                            // v9.6.1: the cross-leg sync reference (leg1/leg2/leg3/off)
    "output_device1", "output_device2",
    "output_device3",                                          // v8.4.0 rears
    "output_device4",                                          // v9.1.4: leg4 -- the LFE fold to an existing leg
    "gain_l", "gain_r", "gain_rl", "gain_rr", "gain_sl", "gain_sr", "gain_lfe", "gain_center",
    "center_eq", "center_eq_freq", "center_eq_gain", "center_eq_q",
    "surround_bass", "surround_bass_freq", "surround_bass_gain", "surround_bass_q",   // v8.5.1
    "parallel_mix",                                                                // v9.3.0: the mix crew
    "eq_slot1_on", "eq_slot1_freq", "eq_slot1_gain", "eq_slot1_q",   // v7.1.8
    "eq_slot2_on", "eq_slot2_freq", "eq_slot2_gain", "eq_slot2_q",
    "eq_slot3_on", "eq_slot3_freq", "eq_slot3_gain", "eq_slot3_q",
    "eq_slot4_on", "eq_slot4_freq", "eq_slot4_gain", "eq_slot4_q",
    "eq_slot5_on", "eq_slot5_freq", "eq_slot5_gain", "eq_slot5_q",
    "chimes", "chime_gain",
    "gui_theme",                // v7.0.4: the GUI theme persists
    "startup_engine",           // v7.1.2: the startup launch auto-starts the engine
    "gui_window_x",             // v7.1.20: the panel's last position (-99999 = default)
    "gui_window_y",             // v7.1.20: captured on hide/shutdown, spliced on save
};

// v6.6.0: write twinspeak.ini WITHOUT destroying it. Every line that is not a
// known key (comments, blanks) is copied byte-for-byte; a known key keeps its
// line position and only the value after '=' is spliced. Keys missing from
// the file are appended at the end. A .bak of the previous file is kept.
static bool guiSaveIni() {
    std::vector<std::string> lines;
    if (FILE* f = fopen(g_guiIniPath.c_str(), "r")) {
        char l[2048];
        while (fgets(l, sizeof(l), f)) lines.push_back(l);
        fclose(f);
        CopyFileA(g_guiIniPath.c_str(), (g_guiIniPath + ".bak").c_str(), FALSE);
    }
    bool seen[sizeof(kIniKeys) / sizeof(kIniKeys[0])] = { false };
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& s = lines[i];
        std::string head = s;
        const size_t h = head.find_first_of("#;");
        if (h != std::string::npos) head = head.substr(0, h);
        const size_t eq = head.find('=');
        std::string key;
        bool isKey = false;
        size_t keyIdx = 0;
        if (eq != std::string::npos) {
            key = lower(trim(head.substr(0, eq)));
            for (size_t k = 0; k < sizeof(kIniKeys) / sizeof(kIniKeys[0]); ++k)
                if (key == kIniKeys[k]) { isKey = true; keyIdx = k; break; }
        }
        if (isKey) {
            // v6.6.9: splice EVERY known key line, empty value or not -- the
            // old "skip empty" rule leaked the stale value verbatim and
            // appended an empty duplicate. One key, one line, current.
            seen[keyIdx] = true;
            out += head.substr(0, eq + 1) + " " + cfgValueText(key) + "\r\n";
            continue;
        }
        out += s;                       // comments / blanks / unknowns: verbatim
    }
    bool appended = false;
    for (size_t k = 0; k < sizeof(kIniKeys) / sizeof(kIniKeys[0]); ++k) {
        if (seen[k]) continue;
        if (!appended) { out += "\r\n; added by the twinspeak control window\r\n"; appended = true; }
        out += std::string(kIniKeys[k]) + " = " + cfgValueText(kIniKeys[k]) + "\r\n";
    }
    FILE* f = fopen(g_guiIniPath.c_str(), "w");
    if (!f) return false;
    fputs(out.c_str(), f);
    fclose(f);
    return true;
}

// ---- controls -> g_cfg ------------------------------------------------------
static float editFloat(HWND w, int id, float def) {
    char b[64]; GetDlgItemTextA(w, id, b, sizeof(b));
    return b[0] ? (float)atof(b) : def;
}
static std::string editStr(HWND w, int id) {
    char b[512]; GetDlgItemTextA(w, id, b, sizeof(b));
    return b;
}

static void cfgFromControls(HWND w) {
    // v7.1.6 TRAY-FIRST: a tray-only start runs the engine straight from the
    // ini (g_cfg as loaded) -- no window, no controls exist yet. Every start
    // path that lands here without the control window simply keeps g_cfg;
    // when the window is built later, controlsFromCfg fills the controls
    // from the same g_cfg, so START in the window still edits what runs.
    if (!w || !GetDlgItem(w, IDC_INDEV)) return;
    // v9.5.1d PLAIN PICKER: the box's text IS the needle -- nothing to
    // strip, the key stays ON (the outputs-only workflow IS output-as-
    // source). A legacy " -- output" marker (a v9.5.0/1c ini or a
    // hand-pasted entry) is stripped and the key set ON so it keeps
    // resolving exactly as it did; the marker itself never comes back.
    {
        std::string in = editStr(w, IDC_INDEV);
        const std::string tag = " -- output";
        if (in.size() > tag.size() &&
            in.compare(in.size() - tag.size(), tag.size(), tag) == 0) {
            in.resize(in.size() - tag.size());
            while (!in.empty() && in.back() == ' ') in.pop_back();
        }
        if (!in.empty()) g_cfg.inputIsOutput = true;
        g_cfg.inputDevice = in;
    }
    g_cfg.outputDevice1  = editStr(w, IDC_OUT1);
    g_cfg.outputDevice2  = editStr(w, IDC_OUT2);
    g_cfg.outputDevice3  = editStr(w, IDC_OUT3);   // v8.4.0: empty = the leg stays silent (v8.4.11: ONE rear device)
    g_cfg.outputDevice4  = editStr(w, IDC_OUT4);   // v9.1.4: leg4's LFE fold target (empty = idle)
    g_cfg.gainL     = editFloat(w, IDC_GAIN_L,  1.0f);
    g_cfg.gainR     = editFloat(w, IDC_GAIN_R,  1.0f);
    g_cfg.gainRl    = editFloat(w, IDC_GAIN_RL, 1.0f);   // v8.4.0 gain quad
    g_cfg.gainRr    = editFloat(w, IDC_GAIN_RR, 1.0f);
    g_cfg.gainSl    = editFloat(w, IDC_GAIN_SL, 1.0f);   // v8.5.0: the surround gains
    g_cfg.gainSr    = editFloat(w, IDC_GAIN_SR, 1.0f);
    g_cfg.gainLfe   = editFloat(w, IDC_GAIN_LFE, 0.4f);
    g_cfg.gainCenter= editFloat(w, IDC_GAIN_CTR, 1.0f);
    // v8.4.0: lfeFold is INTEGRATED (always on) -- no control reads it.
    // v6.6.8: captureExclusive / exclusive / alignModes are integrated -- the
    // struct defaults (all on) are final; no control can change them.
    // v8.2.0: out1Ms/out2Ms have no controls -- the constant frame request is
    // the engine's.
    g_cfg.delay1Ms = editFloat(w, IDC_DELAY1, 0.0f);
    g_cfg.delay2Ms = editFloat(w, IDC_DELAY2, 0.0f);
    g_cfg.offset3Ms = editFloat(w, IDC_OFF3, 0.0f);   // v8.4.0 timing quad (v8.4.11: the one rear leg)
    // v9.6.1: the audio clock combo (0/1/2/3 = leg1/leg2/leg3/off; the
    // selection is still read from the list index -- the edit text is the
    // style match the field asked for, the VALUE is the picked entry)
    if (GetDlgItem(w, IDC_ACLOCK)) {
        const LRESULT sel = SendMessageA(GetDlgItem(w, IDC_ACLOCK), CB_GETCURSEL, 0, 0);
        g_cfg.audioClock = (sel == 3 || sel == CB_ERR) ? -1 : (int)sel;
    }
    // v9.5.1: out2_first is integrated (always center-first) -- nothing to read.
    // v7.0.0: pinOutputs is integrated -- always on; no control can change it.
    // v9.0.1: backend1/backend2 are gone with WDM-KS -- read-and-ignored.
    // v6.6.8: clockSync / driftGuard / powerGuard / yieldDefault integrated.
    // v8.3.0: the drift trio + volume_follow are hardcoded constants now
    // (5 / 5000 / 30 / on) -- no control reads them, nothing can flip them.
    // v6.6.8: centerGate / centerUpmixGuard / background integrated.
    g_cfg.chimes          = g_tog[IDC_TGL_CHIMES];
    g_cfg.chimeGain       = editFloat(w, IDC_CHIMGAIN, 0.4f);
    g_cfg.centerEq       = g_tog[IDC_TGL_EQ];
    g_cfg.centerEqFreq   = posToFreq(sldGetPos(GetDlgItem(w, IDC_SLD_FREQ)));
    g_cfg.centerEqGain   = sldGetPos(GetDlgItem(w, IDC_SLD_GAIN)) * 0.5f;
    g_cfg.centerEqQ      = posToQ(sldGetPos(GetDlgItem(w, IDC_SLD_Q)));
}

static void controlsFromCfg(HWND w) {
    char b[64];
    // v9.5.1d: the box shows the PLAIN name -- no tag anywhere (the
    // picker offers plain render names; the mode is the default).
    SetDlgItemTextA(w, IDC_INDEV, g_cfg.inputDevice.c_str());
    SetDlgItemTextA(w, IDC_OUT1,  g_cfg.outputDevice1.c_str());
    SetDlgItemTextA(w, IDC_OUT2,  g_cfg.outputDevice2.c_str());
    SetDlgItemTextA(w, IDC_OUT3,  g_cfg.outputDevice3.c_str());   // v8.4.0
    SetDlgItemTextA(w, IDC_OUT4,  g_cfg.outputDevice4.c_str());   // v9.1.4
    // v9.5.1: no IDC_VOLEP box exists to sync (volume_endpoint retired).
    snprintf(b, 64, "%g", g_cfg.gainL);      SetDlgItemTextA(w, IDC_GAIN_L, b);
    snprintf(b, 64, "%g", g_cfg.gainR);      SetDlgItemTextA(w, IDC_GAIN_R, b);
    snprintf(b, 64, "%g", g_cfg.gainRl);     SetDlgItemTextA(w, IDC_GAIN_RL, b);
    snprintf(b, 64, "%g", g_cfg.gainRr);     SetDlgItemTextA(w, IDC_GAIN_RR, b);
    snprintf(b, 64, "%g", g_cfg.gainSl);     SetDlgItemTextA(w, IDC_GAIN_SL, b);
    snprintf(b, 64, "%g", g_cfg.gainSr);     SetDlgItemTextA(w, IDC_GAIN_SR, b);
    snprintf(b, 64, "%g", g_cfg.gainLfe);    SetDlgItemTextA(w, IDC_GAIN_LFE, b);
    snprintf(b, 64, "%g", g_cfg.gainCenter); SetDlgItemTextA(w, IDC_GAIN_CTR, b);
    // v8.4.0: no LFEFOLD pill to sync -- the fold is built in (always on).
    snprintf(b, 64, "%g", g_cfg.delay1Ms); SetDlgItemTextA(w, IDC_DELAY1, b);
    snprintf(b, 64, "%g", g_cfg.delay2Ms); SetDlgItemTextA(w, IDC_DELAY2, b);
    snprintf(b, 64, "%g", g_cfg.offset3Ms); SetDlgItemTextA(w, IDC_OFF3, b);   // v8.4.0
    if (GetDlgItem(w, IDC_ACLOCK))   // v9.6.1: the audio clock combo
        SendMessageA(GetDlgItem(w, IDC_ACLOCK), CB_SETCURSEL,
                     (WPARAM)(g_cfg.audioClock < 0 ? 3 : (g_cfg.audioClock > 2 ? 0 : g_cfg.audioClock)), 0);
    // v9.5.1: no IDC_TGL_OUT2FIRST pill exists to sync (out2_first retired).
    // v9.0.1: backend1/backend2 are gone with WDM-KS -- nothing to sync.
    // v8.3.0: the drift trio + volume_follow have no controls to sync.
    g_tog[IDC_TGL_CHIMES]     = g_cfg.chimes;
    snprintf(b, 64, "%g", g_cfg.chimeGain);      SetDlgItemTextA(w, IDC_CHIMGAIN, b);
    g_tog[IDC_TGL_EQ] = g_cfg.centerEq;
    sldSetPos(GetDlgItem(w, IDC_SLD_FREQ), freqToPos(g_cfg.centerEqFreq), FALSE);
    sldSetPos(GetDlgItem(w, IDC_SLD_GAIN), (int)(g_cfg.centerEqGain * 2.0f), FALSE);
    sldSetPos(GetDlgItem(w, IDC_SLD_Q),    qToPos(g_cfg.centerEqQ), FALSE);
    g_eqSel = -1;    // custom unless the values match a saved slot exactly
    for (int i = 0; i < 5; ++i) {
        if (g_cfg.eqSlotF[i] > 0.0f &&
            g_cfg.centerEq     == g_cfg.eqSlotOn[i] &&
            fabsf(g_cfg.centerEqFreq - g_cfg.eqSlotF[i]) < 1.0f &&
            fabsf(g_cfg.centerEqGain - g_cfg.eqSlotG[i]) < 0.26f &&
            fabsf(g_cfg.centerEqQ    - g_cfg.eqSlotQ[i]) < 0.02f) { g_eqSel = i; break; }
    }
    guiUpdateEqLabels(w);
    InvalidateRect(w, nullptr, TRUE);
}

// ---- engine control ---------------------------------------------------------
static void guiLogSink(const char* s) {
    std::string line(s);
    if (line.compare(0, 5, "raw1 ") == 0) {          // the live health line:
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' '))
            line.pop_back();
        // v7.2.12: g_lastHealth is written HERE (an engine thread) and read
        // by the 250 ms tick (the GUI thread) -- a plain std::string handed
        // across threads without the lock is a torn-read / heap-corruption
        // crash waiting for one unlucky interleaving. It rides g_logCS like
        // the log ring one block below always has.
        EnterCriticalSection(&g_logCS);
        g_lastHealth = line;                          // status bar, not the pane
        LeaveCriticalSection(&g_logCS);
        return;
    }
    for (size_t i = 0; i < line.size(); ++i)
        if (line[i] == '\r') line[i] = '\n';          // console \r-overwrite -> lines
    EnterCriticalSection(&g_logCS);
    g_logRing += line;                            // v9.1.2: the 64 KB trim is retired -- nothing is lost
    LeaveCriticalSection(&g_logCS);
}

// v7.1.5 FLICKER-FREE STATUS: the engine/health line paints INSIDE the frame
// buffer (guiPaintFrame) -- the STATIC child is hidden and only STORES the
// string. Every writer goes through here so the frame's status band is
// invalidated in the same breath; the next WM_PAINT lands it as one blit.
static void guiSetStatus(HWND w, const char* s) {
    SetDlgItemTextA(g_hwnd ? g_hwnd : w, IDC_STATUS, s);
    // v7.1.20: MUST mirror guiPaintFrame's scaled status band exactly.
    // v9.0.2: the band is 3 rows (54px) -- one '\n'-split string.
    const RECT sr = { S(14), S(458), S(866), S(512) };
    InvalidateRect(g_hwnd ? g_hwnd : w, &sr, FALSE);
}

static DWORD WINAPI guiEngineThread(LPVOID) {
    tlog("[twinspeak] gui           : ---- engine start (%s) ----\n", g_guiIniPath.c_str());
    const int rc = engineMain(g_guiIniPath, false, false, true);
    g_engRC.store(rc);
    g_engState.store(0);
    PostMessageA(g_hwnd, WM_APP + 2, 0, 0);           // refresh the START button
    return 0;
}

static void guiStartEngine(HWND w) {
    if (g_engState.load() != 0) return;
    cfgFromControls(w);
    cfgSanitize();
    // v8.4.1: output_device2 is OPTIONAL now -- an EMPTY center leg never
    // opens and the center folds onto leg1's FL/FR (g_centerFold); the
    // rear legs were already so. Only the capture and the mains are hard.
    if (g_cfg.inputDevice.empty() || g_cfg.outputDevice1.empty()) {
        guiSetStatus(g_hwnd, "set input_device / output_device1 first (legs 2/3/4 may stay EMPTY)");
        // v7.2.12: tray-only start (no panel yet) has no status line -- the
        // refusal used to vanish into a hidden STATIC and "Start engine"
        // from the tray menu looked like a silent dead click. The balloon
        // is the tray path's only voice.
        if (g_trayVisible && (!g_hwnd || g_hwnd == g_trayWnd))
            trayBalloon("Cannot start: set input_device / output_device1 in\n"
                        "twinspeak.ini first (output_device2/3/4 may stay EMPTY).");
        return;
    }
    if (!guiSaveIni())
        tlog("[twinspeak] gui           : could not write the ini -- running with the in-window values\n");
    g_engState.store(1);
    guiRepaint(g_hwnd, IDC_START);   // v6.6.1: the button owns its own pixels
    trayUpdateTip(true);             // v7.1.20: the tray tip tracks the engine
    g_engThread = CreateThread(nullptr, 0, guiEngineThread, nullptr, 0, nullptr);
}

// v7.1.20 THE FREEZE FIX: guiStopEngine used to sit in WaitForSingleObject
// (10 s timeout) ON THE UI THREAD -- the window went dead for the whole
// stop (no repaint, no move, ghost "not responding", and a duplicate's
// SendMessageTimeout aborted against the frozen queue). The stop is now
// ASYNCHRONOUS: flag + repaint here; the engine thread lands WM_APP+2 when
// it finishes, which reaps the handle and runs a chained APPLY+RESTART.
// The 250 ms timer reaps as a backup. Only the shutdown path joins
// synchronously (guiStopEngineJoin).
static void guiStopEngine() {
    const int st = g_engState.load();
    if (st == 0 || st == 3) return;
    g_engState.store(3);
    if (g_hwnd) guiRepaint(g_hwnd, IDC_START);
    g_run.store(false);
    trayUpdateTip(false);
}
// shutdown-only (message loop already exited / process going away): a block
// here costs nothing the user can see.
static void guiStopEngineJoin() {
    if (g_engState.load() != 0) { g_engState.store(3); g_run.store(false); }
    if (g_engThread) {
        WaitForSingleObject(g_engThread, 10000);
        CloseHandle(g_engThread);
        g_engThread = nullptr;
    }
    g_engState.store(0);
    if (g_hwnd) guiRepaint(g_hwnd, IDC_START);
}

// ---- page building ----------------------------------------------------------
static bool startupEnabled();   // v6.6.6: forward decl -- the startup pill reads it at build time
// v7.0.0: uniform tab width -- v7.1.7: five faces span the same strip
// (5 x 160 px + 4 x 4 px gaps = 816 px, the 818 px layout's twin).
// v7.1.8: the faces widened to 168; v7.1.9 trimmed to 164; v7.1.10 lands
// on the field's sweet spot: +6 px (166). 5 x 166 + 4 x 4 gaps + 5 px
// left pad ends at 851 inside the 866 px strip -- halo fits, no overflow.
// (kTabW / kTabGap are defined -- and scaled -- in the v7.1.20 DPI block.)

static void comboRow(HWND w, int colX, int y, const char* label, int id,
                     bool listOnly, const char* cur) {
    mkLabel(w, 0, colX, y + 2, LBL_W, label, g_fUI);
    HWND h = mkCombo(w, id, colX + LBL_W + 6, y, listOnly);
    if (cur && cur[0]) SetWindowTextA(h, cur);
}

// v8.4.0 THE QUAD: a compact group -- a short small-font label OVER a
// narrow 92 px edit (100 px pitch, across the column). The gain quad
// (gain_l/gain_r/gain_rl/gain_rr) and the timing row (delay1_ms/delay2_ms/
// offset3_ms -- v8.4.11: offset4_ms retired with leg4) use it; the wide
// single-key rows keep the classic label+edit layout (the field's ask:
// shorter-width values, grouped).
static void quadRow(HWND w, int colX, int y, int cnt, const char* const lbl[],
                    const int id[], const char* const val[]) {
    for (int k = 0; k < cnt; ++k) {
        const int x = colX + k * 100;
        mkLabel(w, 0, x, y, 92, lbl[k], g_fSml, 14);
        mkEdit(w, id[k], x, y + 16, 92, 22, val[k]);
    }
}

static void guiBuildPages(HWND w) {
    // ============ page 0: CONFIGURATION (v8.3.0: was DEVICES; the startup +
    // chime rows from the late SETTINGS page live here too) ============
    g_tab = 0;
    header(w, COLA_X, KHDR_Y, "CONFIGURATION");
    comboRow(w, COLA_X, KROW0, "capture input", IDC_INDEV, false, g_cfg.inputDevice.c_str());
    comboRow(w, COLA_X, 154, "output leg1 (mains)", IDC_OUT1, false, g_cfg.outputDevice1.c_str());
    comboRow(w, COLA_X, 188, "output leg2 (center)", IDC_OUT2, false, g_cfg.outputDevice2.c_str());
    comboRow(w, COLA_X, 222, "output leg3 (rears)", IDC_OUT3, false, g_cfg.outputDevice3.c_str());
    // v9.1.4 LEG4: the LFE fold target -- pick a device ALREADY playing on
    // another leg and that leg's outputs gain the LFE channel. The left
    // column reflows: leg4 256, volume_endpoint 290, REFRESH 318, note 352.
    comboRow(w, COLA_X, 256, "output leg4 (LFE fold)", IDC_OUT4, false, g_cfg.outputDevice4.c_str());
    // v9.5.1: the volume_endpoint row is RETIRED -- volume is the cable
    // input's own slider (input_device), no separate endpoint key. The
    // column pulls up: REFRESH 290, note 324.
    HWND b = mkBtn(w, IDC_REFRESH, COLA_X, 290, 150, 26, "REFRESH DEVICES");
    regPage(b);                        // v6.6.2: page 0 only
    note(w, COLA_X, 324,
         "We recommend you wait 10 seconds before doing the tick test to prepare the audio buffer preload for accurate latency compensation measurements between each audio device.", 3);
    header(w, COLB_X, KHDR_Y, "GAIN");
    // v8.4.0 THE GAIN QUAD: gain_l/gain_r/gain_rl/gain_rr as four short
    // narrow edits in one group (the field's ask), gain_lfe just below,
    // gain_center under it -- the wide rows that stay single-key.
    {
        char bL[32], bR[32], bRL[32], bRR[32];
        snprintf(bL,  32, "%g", g_cfg.gainL);
        snprintf(bR,  32, "%g", g_cfg.gainR);
        snprintf(bRL, 32, "%g", g_cfg.gainRl);
        snprintf(bRR, 32, "%g", g_cfg.gainRr);
        const char* lbl[4]  = { "gain_l", "gain_r", "gain_rl", "gain_rr" };
        const int   ids[4]  = { IDC_GAIN_L, IDC_GAIN_R, IDC_GAIN_RL, IDC_GAIN_RR };
        const char* vals[4] = { bL, bR, bRL, bRR };
        quadRow(w, COLB_X, 118, 4, lbl, ids, vals);
    }
    // v8.5.0 THE SECOND QUAD: the remaining gains compacted below the
    // first -- gain_lfe / gain_center / gain_sl / gain_sr (the surround
    // volumes, new keys).
    {
        char bLfe[32], bCtr[32], bSL[32], bSR[32];
        snprintf(bLfe, 32, "%g", g_cfg.gainLfe);
        snprintf(bCtr, 32, "%g", g_cfg.gainCenter);
        snprintf(bSL,  32, "%g", g_cfg.gainSl);
        snprintf(bSR,  32, "%g", g_cfg.gainSr);
        const char* lbl[4]  = { "gain_lfe", "gain_center", "gain_sl", "gain_sr" };
        const int   ids[4]  = { IDC_GAIN_LFE, IDC_GAIN_CTR, IDC_GAIN_SL, IDC_GAIN_SR };
        const char* vals[4] = { bLfe, bCtr, bSL, bSR };
        quadRow(w, COLB_X, 156, 4, lbl, ids, vals);
    }
    // v6.6.8: capture_exclusive / exclusive / align_modes pills are gone --
    // the share-mode design is part of the engine now (always on).
    // v8.3.0: THE SETTINGS PAGE IS GONE -- its three survivors moved HERE.
    // v8.4.0: the lfe_fold pill joined the retired (the fold is BUILT IN,
    // always on; the gain_lfe row above still scales it); the gain quad
    // took the top of the column. v8.4.2: "launch at Windows startup" is
    // the column's LAST row -- a plain tglRow (label left, the ON/OFF pill
    // at the right), exactly every other row's shape, only REORDERED to
    // the bottom (v8.4.1's separately styled bottom-bar pill is gone).
    // The column ends at 308, v8.4.0's proven last-slot geometry.
    tglRow(w, COLB_X, 240, "enable_chime", IDC_TGL_CHIMES, g_cfg.chimes);
    row(w, COLB_X, 274, "chime_gain", IDC_CHIMGAIN, []{ char b[32]; snprintf(b,32,"%g",g_cfg.chimeGain); return std::string(b); }().c_str());
    tglRow(w, COLB_X, 308, "launch at Windows startup", IDC_TGL_STARTUP, startupEnabled());
    // v9.1.2 THE PAGE-0 NOTE: right below the startup row, the field's own
    // text (summarized by request) -- what an empty leg2/leg3 does, and
    // what the mains must be for each simulation.
    note(w, COLB_X, 336,
         "empty leg2 = simulated center: mains must be a stereo pair (2.1 with the\n"
         "sub if you have one); the center plays via HRTF + XTC.\n"
         "empty leg3 = simulated surround + rears: the rears fold with a 0.51 ms comb,\n"
         "the surround with frequency-boosted L/R phase inversion, wider than L/R alone.", 4);

    // ============ page 1: TIMING ==============================================
    // v8.4.5: the transport rows are GONE -- the bite is BUILT IN (v9.0.1:
    // the constant 128 fr x 3 request; no knob, one timing truth for every
    // first-run user). The page keeps the delay quad + out2_first, and the
    // note tells the built-in story. (v8.2.0 had unified the old TRANSPORT
    // page's rows into this page's left column; v8.4.5 retires them
    // whole, the out1ms/out2ms pattern.)
    g_tab = 1;
    // v8.4.7: the page moved from the right column to the LEFT
    // (field-directed) -- the rows themselves are unchanged.
    header(w, COLA_X, KHDR_Y, "TIMING");
    // v8.4.0 THE TIMING QUAD; v8.4.11 THE TRIPLE: delay1_ms/delay2_ms/
    // offset3_ms as short narrow edits in one group (the gain quad's twin)
    // -- every per-leg delay knob in one row (offset4_ms retired with the
    // one-rear-leg merge).
    {
        char b1[32], b2[32], b3[32];
        snprintf(b1, 32, "%g", g_cfg.delay1Ms);
        snprintf(b2, 32, "%g", g_cfg.delay2Ms);
        snprintf(b3, 32, "%g", g_cfg.offset3Ms);
        const char* lbl[3]  = { "delay1_ms", "delay2_ms", "offset3_ms" };
        const int   ids[3]  = { IDC_DELAY1, IDC_DELAY2, IDC_OFF3 };
        const char* vals[3] = { b1, b2, b3 };
        quadRow(w, COLA_X, 118, 3, lbl, ids, vals);
    }
    // v9.5.1: the out2_first pill is RETIRED -- the center-first order is
    // integrated; the timing note pulls up to its slot.
    // v7.0.0: the pin_outputs pill is gone -- output pinning is part of the
    // engine now (always on): both endpoint volumes are pinned 100% / unmuted,
    // except a leg that IS the current default playback device (v7.6.3 --
    // its slider stays the user's; yield_default releases the DAC anyway).
    // v8.2.0: the transport description (shortened) rides below the timing
    // one; v8.4.0: the quad pushed it down and the offsets joined the text.
    // v8.4.8: the two paragraphs after the first are GONE (field-directed:
    // "remove the two whole paragraphs after the first one from the timing
    // tab, because it's overflowing") -- the KS-bite and slow-sync stories
    // stay told by the boot banner and the ini.
    note(w, COLA_X, 170,
         "delay1/delay2 push one leg later, bit for bit -- put the delay on the\n"
         "EARLY leg. offset3_ms is the same knob for the rear leg (leg3 = the\n"
         "rears on ONE device; an empty rear device = no rear output). The\n"
         "banner prints every est path; 'drift' already includes your delay\n"
         "(it IS the alignment, not a fault).\n", 5);
    // v9.6.1 THE AUDIO CLOCK: the cross-leg sync reference, a dropdown on
    // the TIMING page (it IS the timing truth -- which leg every other
    // leg aligns to). leg1 default (the Realtek, the field's proven
    // master), leg2, leg3, or off. The row sits right below the timing
    // note, the page's left column.
    {
        // v9.6.3: the same EDITABLE combo style as the leg1-4 device rows
        // (field-directed: match the dropdown selector styles) -- the old
        // CBS_DROPDOWNLIST rendered differently. The pick list stays the
        // four fixed entries; CB_SETCURSEL selects one, exactly as before.
        HWND h = mkCombo(w, IDC_ACLOCK, COLA_X + LBL_W + 6, 264, false);
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg1 (mains)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg2 (center)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"leg3 (rears)");
        SendMessageA(h, CB_ADDSTRING, 0, (LPARAM)"off (independent)");
        SendMessageA(h, CB_SETCURSEL,
                     (WPARAM)(g_cfg.audioClock < 0 ? 3 : (g_cfg.audioClock > 2 ? 0 : g_cfg.audioClock)), 0);
        mkLabel(w, 0, COLA_X, 266, LBL_W, "audio_clock", g_fUI);
    }
    note(w, COLA_X, 292,
         "audio_clock is the leg every OTHER leg syncs to -- the reference the\n"
         "delays are measured against (leg1 = the Realtek, the proven master).\n"
         "Each leg's own delay_ms is compensated inside the sync, so your\n"
         "alignment offsets are preserved, never ground away. off = every leg\n"
         "independent (the reference carries nothing).\n", 5);

    // v8.3.0: THE SETTINGS PAGE IS GONE -- nothing on it survived as a
    // setting: the drift trio + volume_follow are hardcoded constants, and
    // the startup + chime controls live on page 0 (CONFIGURATION) now.

    // ============ page 2: CENTER EQ (v8.3.0: was page 3) ============
    // v7.1.15/16 THE TIGHTENED STACK: the sliders rise to a 52 px pitch
    // (labels 196/248/300, tracks 214/266/318), SAVE TO SLOT lands BELOW
    // them (354..380, the sliders' own 400 px width) with its one-line
    // note right under it -- the whole stack ends at the panel edge, the
    // action row at 414 keeps its clearance, nothing overlaps. The right
    // column's description moved up to the panel top and got a rect sized
    // for its wrapped line count, so it never cuts off mid-sentence.
    g_tab = 2;
    tglRow(w, COLA_X, 114, "center EQ (out2 only)", IDC_TGL_EQ, g_cfg.centerEq);
    // v7.1.8: the four built-in presets are GONE -- five user save slots,
    // uniform like they were: 5 x 76 px faces + 4 x 5 px gaps span the
    // sliders' 400 px exactly. Left-click applies AND arms; the SAVE TO
    // SLOT button below the sliders writes the armed slot (v7.1.9).
    for (int i = 0; i < 5; ++i) {
        char nm[16];
        snprintf(nm, sizeof(nm), "SLOT %d", i + 1);
        regPage(mkBtn(w, IDC_SLOT1 + i, COLA_X + i * 81, 148, 76, 26, nm));
    }
    mkLabel(w, IDC_LBL_FREQ, COLA_X, 196, 400, "PEAK FREQUENCY", g_fUIb, 16);
    mkSlider(w, IDC_SLD_FREQ, COLA_X, 214, 400, 0, 1000);
    mkLabel(w, IDC_LBL_GAIN, COLA_X, 248, 400, "BOOST", g_fUIb, 16);
    mkSlider(w, IDC_SLD_GAIN, COLA_X, 266, 400, -24, 24);
    mkLabel(w, IDC_LBL_Q, COLA_X, 300, 400, "SHARPNESS (Q)", g_fUIb, 16);
    mkSlider(w, IDC_SLD_Q, COLA_X, 318, 400, 0, 1000);
    HWND sv = mkBtn(w, IDC_EQSAVE, COLA_X, 354, 400, 26, "SAVE TO SLOT");
    regPage(sv);                       // page 2 only (v8.3.0)
    note(w, COLA_X, 383,
         "makes sure this slot's current modifications persist across sessions.", 1);
    note(w, COLB_X, 74,
         "One peaking band on ch3, applied inside the engine's out2 mix path --\n"
         "out2 ONLY. The mains (out1) are never touched.\n\n"
         "A KS/WaveRT leg bypasses the Windows audio engine, so system-wide\n"
         "EQs (Equalizer APO and friends) can never see this stream. The\n"
         "boost lives here instead.\n\n"
         "SLOTS: left-click applies a slot and ARMS it -- the face stays\n"
         "accented while you tweak. Adjust the sliders, press SAVE TO SLOT\n"
         "and the curve + the EQ pill land in the armed slot (ini updated\n"
         "at once). Right-click a slot saves straight into it. Slot 1\n"
         "ships with 387 Hz / +3.5 dB / Q 0.30. The pill above is the off\n"
         "switch -- EQ off = the bit-exact path.\n\n"
         "The boost stacks with gain_center; the mix clamps at full scale,\n"
         "so loud center peaks may clip first -- lower gain_center if they\n"
         "do. Keep-alive and chime are NOT equalized (UI cues, not dialogue).", 20);
}

// ---- v7.0.4: the tab strip is ONE custom control ----------------------------
// Six owner-drawn BUTTONs lost the glow to system clipping for three versions
// (child DC clips at the tab rect, frame's WS_CLIPCHILDREN clips the other
// way). One control owns the whole strip: the halo is drawn around the
// selected face IN the strip's own double-buffered surface -- unclippable by
// construction, hugging the border, burning outward. The fade repaints only
// this one small control; the frame is never invalidated for a tab change.
static void guiShowPage(HWND w, int p);     // fwd: defined below

// rounded-rect path with NO 1 px inset (guiRoundPath is the face variant);
// the halo bands ride on exact offset curves of the face rect.
static Gdiplus::GraphicsPath* guiRoundPathRaw(const Gdiplus::RectF& r, float rad) {
    Gdiplus::GraphicsPath* p = new Gdiplus::GraphicsPath();
    const float d = rad * 2.0f;
    p->AddArc(r.X, r.Y, d, d, 180, 90);
    p->AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p->AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p->AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p->CloseFigure();
    return p;
}

// strip-local geometry: the strip sits at (9, 28), each face 5 px in from the
// left edge of its slot and 6 px down -- so a 5 px halo fits inside the
// control on every side. Faces keep the exact positions (and the 23 px height
// with its 3 px bottom notch) the old buttons had.
static const int KSTRIP_X = 9, KSTRIP_Y = 28, KSTRIP_W = 866, KSTRIP_H = 36;   // design px -- S() at the creation site
// (KSTRIP_PAD / KSTRIP_FACE_Y are defined -- and scaled -- in the DPI block.)

// ---- v7.0.7: TRUE GPU -- Direct3D 11 + DXGI swap chain + Direct2D 1.1 ------
// The strip renders for real: D3D11 device (hardware first, WARP for RDP/VM),
// D2D 1.1 device context for halo/faces/borders, DirectWrite glyphs ON the
// GPU, presented through a BITBLT-model swap chain -- v7.0.6's flip model on
// a CHILD window fought GDI for the same HWND's pixels (flicker, stale theme
// colors, CPU burn). Bitblt = defined GDI interop, one GPU blit at Present.
// The whole stack unavailable -> the v7.0.4 GDI+ pass verbatim. IIDs spelled
// out literally -- no __uuidof, every toolchain links identically.
static ID2D1Factory1*        g_d2dFactory = nullptr;  // lazily created, once
static ID3D11Device*         g_d3d11      = nullptr;
static IDXGISwapChain1*      g_swap       = nullptr;
static ID2D1Device*          g_d2dDev     = nullptr;
static ID2D1DeviceContext*   g_dctx       = nullptr;
static ID2D1Bitmap1*         g_target     = nullptr;
static IDWriteFactory*       g_dwf        = nullptr;
static IDWriteTextFormat*    g_dwfTab     = nullptr;
static ID2D1SolidColorBrush* g_d2dBr      = nullptr;  // v7.0.7: ONE cached brush
static HDC                   g_stripDc    = nullptr;  // GDI+ fallback buffer
static HBITMAP               g_stripBm    = nullptr;
static HBITMAP               g_stripBmOld = nullptr;
static int                   g_stripW = 0, g_stripH = 0;
static bool                  g_gpuDead = false, g_gpuLogged = false;
static bool                  g_gpuPainted = false;    // v7.0.7: first-present flag
static std::wstring          g_tabWide[3];            // v7.0.7: labels widened once (v8.3.0: three)
// v7.0.7: the swap chain is the BITBLT model (DXGI_SWAP_EFFECT_DISCARD), not
// flip: a flip chain on a CHILD window keeps a persistent front buffer at
// DWM while GDI draws into the same HWND's redirection surface -- the two
// outvote each other (stale colors + flicker) and Presents block on vsync.
// Bitblt has DEFINED GDI interop, no persistent front buffer, and still
// rasterizes 100% on the GPU.
static const IID kTSIID_ID2D1Factory1 =
    { 0xbb12d362, 0xdaee, 0x4b9a, { 0xaa, 0x1d, 0x14, 0xba, 0x40, 0x1c, 0xfa, 0x1f } };
static const IID kTSIID_IDXGIDevice =
    { 0x54ec77fa, 0x1377, 0x44e6, { 0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c } };
static const IID kTSIID_IDXGIFactory2 =
    { 0x50c83a1c, 0xe072, 0x4c48, { 0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36, 0x46, 0xe2 } };
static const IID kTSIID_IDXGISurface =
    { 0xcaf1c7ad, 0xeb31, 0x4269, { 0x92, 0xc5, 0xe4, 0xf4, 0x5b, 0xad, 0x81, 0x55 } };
static const IID kTSIID_IDWriteFactory =
    { 0xac338524, 0x30fa, 0x4a5e, { 0x9a, 0x6c, 0x8c, 0xc0, 0x38, 0xf3, 0x58, 0x5b } };

static D2D1_COLOR_F D2Col(COLORREF c, BYTE a) {
    return D2D1::ColorF(GetRValue(c) / 255.0f, GetGValue(c) / 255.0f,
                        GetBValue(c) / 255.0f, a / 255.0f);
}

// the GDI+ fallback buffer: one 32bpp top-down DIB, rebuilt only when the
// strip's client size actually changes (it is 830x36 for the app's lifetime).
static bool guiStripBufEnsure(HWND w, int nw, int nh) {
    if (g_stripDc && nw == g_stripW && nh == g_stripH) return true;
    if (g_stripBmOld) {
        SelectObject(g_stripDc, g_stripBmOld);
        DeleteObject(g_stripBm);
        g_stripBm = nullptr; g_stripBmOld = nullptr;
    }
    if (g_stripDc) { DeleteDC(g_stripDc); g_stripDc = nullptr; }
    BITMAPV5HEADER bi = {};
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = nw;
    bi.bV5Height      = -nh;                 // top-down
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;        // BGRA -- premultiplied-friendly
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;
    void* bits = nullptr;
    HDC wdc = GetDC(w);
    g_stripBm = CreateDIBSection(wdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(w, wdc);
    if (!g_stripBm) return false;
    g_stripDc = CreateCompatibleDC(nullptr);
    if (!g_stripDc) { DeleteObject(g_stripBm); g_stripBm = nullptr; return false; }
    g_stripBmOld = (HBITMAP)SelectObject(g_stripDc, g_stripBm);
    g_stripW = nw; g_stripH = nh;
    return true;
}

// the GPU stack, built once: D3D11 -> DXGI device/adapter/factory -> D2D 1.1
// device context -> bitblt swap chain -> backbuffer target -> cached brush
// -> DirectWrite tab format. Any failure tears it down, marks g_gpuDead and
// hands the strip to the GDI+ pass for good.
static void guiStripGpuRelease() {
    if (g_target) { g_target->Release(); g_target = nullptr; }
    if (g_dctx)   { g_dctx->Release();   g_dctx   = nullptr; }
    if (g_d2dBr)  { g_d2dBr->Release();  g_d2dBr  = nullptr; }  // v7.0.7
    if (g_swap)   { g_swap->Release();   g_swap   = nullptr; }
    if (g_dwfTab) { g_dwfTab->Release(); g_dwfTab = nullptr; }
    if (g_d2dDev) { g_d2dDev->Release(); g_d2dDev = nullptr; }
    if (g_d3d11)  { g_d3d11->Release();  g_d3d11  = nullptr; }
}

static bool guiStripGpuEnsure(HWND w, int cw, int ch) {
    if (g_gpuDead) return false;
    if (g_dctx) return true;
    if (!g_d2dFactory) {
        D2D1_FACTORY_OPTIONS fo = {};
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                     kTSIID_ID2D1Factory1, &fo,
                                     (void**)&g_d2dFactory))) {
            g_d2dFactory = nullptr;
            g_gpuDead = true;
            return false;
        }
    }
    UINT dfl = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    const D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1,
                                      D3D_FEATURE_LEVEL_11_0,
                                      D3D_FEATURE_LEVEL_10_1 };
    D3D_FEATURE_LEVEL flGot = D3D_FEATURE_LEVEL_9_1;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, dfl,
                                   fls, 3, D3D11_SDK_VERSION,
                                   &g_d3d11, &flGot, nullptr);
    bool warp = false;
    if (FAILED(hr)) {                    // no hardware D3D (VM / RDP session)
        warp = true;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, dfl,
                               fls, 3, D3D11_SDK_VERSION,
                               &g_d3d11, &flGot, nullptr);
    }
    if (FAILED(hr)) { guiStripGpuRelease(); g_gpuDead = true; return false; }
    IDXGIDevice*  xd = nullptr;
    IDXGIAdapter* xa = nullptr;
    IDXGIFactory2* xf = nullptr;
    bool ok = SUCCEEDED(g_d3d11->QueryInterface(kTSIID_IDXGIDevice, (void**)&xd)) &&
              xd && SUCCEEDED(xd->GetAdapter(&xa)) && xa &&
              SUCCEEDED(xa->GetParent(kTSIID_IDXGIFactory2, (void**)&xf)) && xf &&
              SUCCEEDED(g_d2dFactory->CreateDevice(xd, &g_d2dDev)) &&
              SUCCEEDED(g_d2dDev->CreateDeviceContext(
                  D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_dctx));
    if (ok) {   // v7.0.7: the flip variable is gone -- bitblt model only
        g_dctx->SetDpi(96.0f, 96.0f);    // DIPs == pixels: the geometry is authored in px
        g_dctx->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);  // v7.0.7: explicit AA
        // v7.1.2: the fallback text renders grayscale (was ALIASED v7.1.0 /
        // CLEARTYPE v7.0.6) -- same smooth family as the label layer.
        g_dctx->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        // v7.0.7: bitblt model, ONE buffer, Present(0,0) -- see the g_tabWide
        // block: flip on a child window fought GDI for the HWND's pixels.
        DXGI_SWAP_CHAIN_DESC1 sd = {};
        sd.Width      = (UINT)cw;
        sd.Height     = (UINT)ch;
        sd.Format     = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage    = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount    = 1;
        sd.SwapEffect     = DXGI_SWAP_EFFECT_DISCARD;
        hr = xf->CreateSwapChainForHwnd(g_d3d11, w, &sd, nullptr, nullptr, &g_swap);
        ok = SUCCEEDED(hr) && g_swap != nullptr;
    }
    if (ok && !g_d2dBr) {                // v7.0.7: ONE brush, SetColor per draw
        ok = SUCCEEDED(g_dctx->CreateSolidColorBrush(
                D2D1::ColorF(0, 0, 0, 0), &g_d2dBr)) && g_d2dBr != nullptr;
    }
    if (ok) {                            // backbuffer -> D2D target bitmap
        IDXGISurface* s = nullptr;
        if (SUCCEEDED(g_swap->GetBuffer(0, kTSIID_IDXGISurface, (void**)&s)) && s) {
            const D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                  D2D1_ALPHA_MODE_PREMULTIPLIED));
            ok = SUCCEEDED(g_dctx->CreateBitmapFromDxgiSurface(s, &bp, &g_target));
            s->Release();
            if (ok) g_dctx->SetTarget(g_target);
        } else ok = false;
    }
    if (ok && !g_dwfTab) {               // DirectWrite: Segoe UI Semibold in
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,   // GDI px semantics
                                          kTSIID_IDWriteFactory, (IUnknown**)&g_dwf))) {
            HDC sdc = GetDC(nullptr);
            const int dpi = GetDeviceCaps(sdc, LOGPIXELSY);
            ReleaseDC(nullptr, sdc);
            // v7.1.20: the render target draws DIPs == pixels (SetDpi 96
            // above), so the 13 design px must arrive as PHYSICAL px:
            // 13 * dpi/96. (The old 96/dpi form was a no-op under the
            // DPI-unaware build -- dpi was always 96 -- and would have
            // SHRUNK the labels under the manifest's awareness.)
            const float px = 13.0f * (float)(dpi > 0 ? dpi : 96) / 96.0f;
            ok = SUCCEEDED(g_dwf->CreateTextFormat(
                    L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                    px, L"", &g_dwfTab));
            if (ok) {
                g_dwfTab->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
                g_dwfTab->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                g_dwfTab->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                const DWRITE_TRIMMING tr = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
                IDWriteInlineObject* sign = nullptr;
                if (SUCCEEDED(g_dwf->CreateEllipsisTrimmingSign(g_dwfTab, &sign)) && sign) {
                    g_dwfTab->SetTrimming(&tr, sign);
                    sign->Release();
                } else {
                    g_dwfTab->SetTrimming(&tr, nullptr);
                }
            }
        } else ok = false;
    }
    if (xa) xa->Release();
    if (xf) xf->Release();
    if (xd) xd->Release();
    if (!ok) { guiStripGpuRelease(); g_gpuDead = true; return false; }
    if (!g_gpuLogged) {
        g_gpuLogged = true;
        tlog("[twinspeak] gui           : tab strip on GPU -- Direct2D 1.1 / DXGI swap chain (bitblt model%s)\n",
             warp ? ", WARP adapter" : "");
    }
    return true;
}

// ---- v7.1.2: the strip's LABEL LAYER -- smooth like the buttons ------------
// The six labels are rasterized by the same code path as WM_DRAWITEM's
// buttons (guiAAString on GDI+), with TextRenderingHintAntiAliasGridFit --
// smooth, hinted, grayscale-antialiased glyphs (the buttons render with the
// system default, which is the same smooth family). The layer is transparent
// ARGB: grayscale AA writes proper per-pixel alpha, so it composites cleanly
// over the GPU geometry -- ClearType could not (it needs an opaque
// background). The GPU pass uploads the layer as a premultiplied D2D bitmap
// (no GDI touches the swap-chain HWND); the GDI+ legacy pass draws the same
// strings with the same hint directly. Colors: inactive = cText (the resting
// button color -- cDim washed out on the dark themes), active ramps
// cText -> cAccent with the fade.
static Gdiplus::Bitmap*   g_lblBmp = nullptr;
static Gdiplus::Graphics* g_lblG   = nullptr;
static int                g_lblW = 0, g_lblH = 0;
static void guiStripLabelsRelease() {
    delete g_lblG;  g_lblG  = nullptr;
    delete g_lblBmp; g_lblBmp = nullptr;
    g_lblW = 0; g_lblH = 0;
}
static Gdiplus::Bitmap* guiStripLabelLayer(int cw, int ch, double fs, HDC dc) {
    if (!g_lblBmp || g_lblW != cw || g_lblH != ch) {
        guiStripLabelsRelease();
        g_lblBmp = new Gdiplus::Bitmap(cw, ch, PixelFormat32bppARGB);
        if (g_lblBmp) g_lblG = new Gdiplus::Graphics(g_lblBmp);
        if (!g_lblBmp || !g_lblG) { guiStripLabelsRelease(); return nullptr; }
        g_lblW = cw; g_lblH = ch;
    }
    g_lblG->SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    g_lblG->Clear(Gdiplus::Color(0, 0, 0, 0));
    for (int i = 0, fx = KSTRIP_PAD; i < 3; fx += kTabW[i] + kTabGap, ++i) {
        const bool act = (i == g_tab);
        const RECT trc = { fx, KSTRIP_FACE_Y - 1, fx + kTabW[i], KSTRIP_FACE_Y + S(25) };
        guiAAString(*g_lblG, dc, trc, kTabNames[i],
                    act ? guiLerpRGB(guic::cText, guic::cAccent, fs) : guic::cText,
                    g_fUIb, 0);
    }
    return g_lblBmp;
}

static LRESULT CALLBACK tabStripProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;                       // the buffer covers every pixel opaquely
    case WM_LBUTTONUP: {
        const int x = (int)(short)LOWORD(lp);
        for (int i = 0, fx = KSTRIP_PAD; i < 3; fx += kTabW[i] + kTabGap, ++i)
            if (x >= fx && x < fx + kTabW[i]) {
                if (i != g_tab) guiShowPage(GetParent(w), i);
                return 0;
            }
        return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT rc; GetClientRect(w, &rc);
        const int cw = rc.right, ch = rc.bottom;
        if (cw <= 0 || ch <= 0) { EndPaint(w, &ps); return 0; }
        const double fs = guiTabFade();
        // v7.0.7 GPU PASS: everything on the swap chain's backbuffer --
        // geometry + DirectWrite glyphs, presented by Present(), never copied
        // by GDI. Once the GPU stack owns the window, nothing else draws to
        // it (the flip-era GDI mixing was the flicker); one one-time fill
        // covers the pre-first-present frame only.
        bool gpu = guiStripGpuEnsure(w, cw, ch);
        if (gpu && !g_gpuPainted) {
            FillRect(dc, &rc, g_brBg);   // exactly once: cover the pre-present frame
            g_gpuPainted = true;
        }
        if (gpu) {
            #define TSBRCOL(col, a) do { \
                g_d2dBr->SetColor(D2Col((col), (BYTE)(a))); } while (0)
            g_dctx->BeginDraw();
            g_dctx->Clear(D2Col(guic::cBg, 255));
            {   // THE HALO: three nested bands burning OUTWARD from the
                // selected tab's face (identical geometry to the GDI+ pass).
                int fxs = KSTRIP_PAD;
                for (int i = 0; i < g_tab; ++i) fxs += kTabW[i] + kTabGap;
                const float fx = (float)fxs, fy = (float)KSTRIP_FACE_Y;
                const float fw = (float)kTabW[g_tab], fh = Sf(23.0f);
                const float mid[3] = { 1.35f, 2.90f, 4.40f };  // band centers
                const float wd [3] = { 1.70f, 1.40f, 1.60f };  // band widths
                const BYTE  al [3] = { 80, 44, 22 };           // band strengths
                for (int k = 0; k < 3; ++k) {
                    const float s = Sf(mid[k]);
                    const D2D1_ROUNDED_RECT rr = {
                        D2D1_RECT_F{ fx - s, fy - s, fx + fw + s, fy + fh + s },
                        Sf(6.0f) + s, Sf(6.0f) + s };
                    TSBRCOL(guic::cAccent, al[k] * fs);
                    g_dctx->DrawRoundedRectangle(rr, g_d2dBr, Sf(wd[k]));
                }
            }
            for (int i = 0, ix = KSTRIP_PAD; i < 3; ix += kTabW[i] + kTabGap, ++i) {
                const bool act = (i == g_tab);
                // the face rect is the 1 px inset rounded rect (guiRoundPath
                // convention) -- the centered stroke stays fully inside.
                const D2D1_ROUNDED_RECT rr = {
                    D2D1_RECT_F{ (float)ix + 1.0f, (float)KSTRIP_FACE_Y + 1.0f,
                                 (float)ix + kTabW[i] - 1.0f,
                                 (float)KSTRIP_FACE_Y + Sf(22.0f) }, Sf(6.0f), Sf(6.0f) };
                if (act) {
                    TSBRCOL(guic::cPanelHi, 255 * fs);
                    g_dctx->FillRoundedRectangle(rr, g_d2dBr);
                }
                TSBRCOL(guic::cLine, 255);
                g_dctx->DrawRoundedRectangle(rr, g_d2dBr, 1.0f);
                if (act) {
                    TSBRCOL(guic::cAccent, 255 * fs);
                    g_dctx->DrawRoundedRectangle(rr, g_d2dBr, 1.0f);
                }
            }
            // v7.1.2 THE LABELS ARE SMOOTH: rasterized by the WM_DRAWITEM
            // code path (guiAAString on GDI+, AntiAliasGridFit) into a
            // transparent ARGB layer, uploaded as a premultiplied D2D bitmap
            // and blended over the GPU geometry -- grayscale AA carries
            // per-pixel alpha, so the glyphs composite cleanly and read as
            // soft as the buttons. Colors: inactive labels read cText (the
            // resting button color -- cDim washed out on the dark themes);
            // the active label ramps cText -> cAccent with the fade.
            bool labelsDrawn = false;
            if (Gdiplus::Bitmap* lb = guiStripLabelLayer(cw, ch, fs, dc)) {
                Gdiplus::BitmapData bd;
                const Gdiplus::Rect lr(0, 0, cw, ch);
                if (lb->LockBits(&lr, Gdiplus::ImageLockModeRead,
                                 PixelFormat32bppPARGB, &bd) == Gdiplus::Ok) {
                    const D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(
                        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,
                                          D2D1_ALPHA_MODE_PREMULTIPLIED));
                    ID2D1Bitmap* bm = nullptr;
                    if (SUCCEEDED(g_dctx->CreateBitmap(
                            D2D1::SizeU((UINT32)cw, (UINT32)ch),
                            bd.Scan0, (UINT32)bd.Stride, &bp, &bm)) && bm) {
                        g_dctx->DrawBitmap(bm,
                            D2D1::RectF(0.0f, 0.0f, (float)cw, (float)ch));
                        bm->Release();
                        labelsDrawn = true;
                    }
                    lb->UnlockBits(&bd);
                }
            }
            if (!labelsDrawn) {   // layer/upload failed: native text fallback
                for (int i = 0, fx = KSTRIP_PAD; i < 3; fx += kTabW[i] + kTabGap, ++i) {
                    const bool act = (i == g_tab);
                    if (g_tabWide[i].empty()) g_tabWide[i] = guiWide(kTabNames[i]);
                    TSBRCOL(act ? guiLerpRGB(guic::cText, guic::cAccent, fs)
                                : guic::cText, 255);
                    const D2D1_RECT_F tr = {
                        (float)fx, (float)KSTRIP_FACE_Y - 1.0f,
                        (float)(fx + kTabW[i]), (float)KSTRIP_FACE_Y + Sf(25.0f) };
                    g_dctx->DrawText(g_tabWide[i].c_str(),
                                     (UINT32)g_tabWide[i].size(), g_dwfTab, tr, g_d2dBr);
                }
            }
            #undef TSBRCOL
            const HRESULT ehr = g_dctx->EndDraw(nullptr, nullptr);
            if (SUCCEEDED(ehr)) {
                // v7.0.7: Present(0, 0) -- no vsync wait; Present(1,0) stalled
                // every synchronous RedrawWindow for up to a frame inside the
                // message handler. DWM composes at its own rate regardless.
                g_swap->Present(0, 0);
            } else {
                // device lost: tear the stack down; this frame falls through
                // to the GDI+ pass so the strip never shows garbage, and the
                // next paint rebuilds the GPU stack.
                gpu = false;
                guiStripGpuRelease();
            }
        }
        if (!gpu) {   // v6.6.5/7.0.4 LEGACY PASS: identical pixels, software
            if (!guiStripBufEnsure(w, cw, ch)) { EndPaint(w, &ps); return 0; }
            HDC buf = g_stripDc;
            FillRect(buf, &rc, g_brBg);
            Gdiplus::Graphics g(buf);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            // v7.1.2: tab labels smooth here too -- the GPU pass's label
            // layer and this hint render the same antialiased glyphs.
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            const double fs2 = fs;
            int fxs = KSTRIP_PAD;
            for (int i = 0; i < g_tab; ++i) fxs += kTabW[i] + kTabGap;
            const Gdiplus::RectF fr((Gdiplus::REAL)fxs,
                                    (Gdiplus::REAL)KSTRIP_FACE_Y,
                                    (Gdiplus::REAL)kTabW[g_tab], Sf(23.0f));
            const float mid[3] = { 1.35f, 2.90f, 4.40f };
            const float wd [3] = { 1.70f, 1.40f, 1.60f };
            const BYTE  al [3] = { 80, 44, 22 };
            for (int k = 0; k < 3; ++k) {
                const float s = Sf(mid[k]);
                const Gdiplus::RectF e(fr.X - s, fr.Y - s,
                                       fr.Width + 2.0f * s, fr.Height + 2.0f * s);
                Gdiplus::GraphicsPath* bp = guiRoundPathRaw(e, Sf(6.0f) + s);
                Gdiplus::Pen gp(GCol(guic::cAccent, (BYTE)(al[k] * fs2)), Sf(wd[k]));
                g.DrawPath(&gp, bp);
                delete bp;
            }
            for (int i = 0, fx = KSTRIP_PAD; i < 3; fx += kTabW[i] + kTabGap, ++i) {
                const bool act = (i == g_tab);
                const Gdiplus::Rect fr2(fx, KSTRIP_FACE_Y, kTabW[i], S(23));
                Gdiplus::GraphicsPath* p = guiRoundPath(fr2, S(6));
                if (act) {
                    Gdiplus::SolidBrush fb(GCol(guic::cPanelHi, (BYTE)(255 * fs2)));
                    g.FillPath(&fb, p);
                }
                Gdiplus::Pen pb(GCol(guic::cLine), 1.0f);
                g.DrawPath(&pb, p);
                if (act) {
                    Gdiplus::Pen ab(GCol(guic::cAccent, (BYTE)(255 * fs2)), 1.0f);
                    g.DrawPath(&ab, p);
                }
                delete p;
                const RECT trc = { fx, KSTRIP_FACE_Y - 1, fx + kTabW[i], KSTRIP_FACE_Y + S(25) };
                // v7.1.2: cText base -- same color math as the label layer
                guiAAString(g, buf, trc, kTabNames[i],
                            act ? guiLerpRGB(guic::cText, guic::cAccent, fs) : guic::cText,
                            g_fUIb, 0);
            }
            BitBlt(dc, 0, 0, cw, ch, buf, 0, 0, SRCCOPY);
        }
        EndPaint(w, &ps);
        return 0; }
    }
    return DefWindowProcA(w, msg, wp, lp);
}

static void guiMakeTabStrip(HWND w) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSA wc = {};
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = tabStripProc;
        wc.hInstance     = GetModuleHandleA(nullptr);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "TidyTabStrip4";
        RegisterClassA(&wc);
        reg = true;
    }
    // v7.1.20: the design-px strip constants scale at the creation site.
    // v7.8.0: plain client space -- the tab strip sits at its design y under
    // the native caption (no strip lead).
    HWND ts = CreateWindowExA(0, "TidyTabStrip4", nullptr, WS_CHILD | WS_VISIBLE,
                    S(KSTRIP_X), S(KSTRIP_Y), S(KSTRIP_W), S(KSTRIP_H), w,
                    (HMENU)(INT_PTR)IDC_TABSTRIP, nullptr, nullptr);
    tsTrackChild(ts, KSTRIP_X, KSTRIP_Y, KSTRIP_W, KSTRIP_H);   // the dpi ledger
}

static void guiBuildControls(HWND w) {
    // bottom bar -- always visible (v6.6.5: slimmer, tighter)
    mkBtn(w, IDC_START, 14, 414, 140, 36, "");
    mkBtn(w, IDC_APPLY, 162, 414, 150, 36, "APPLY + RESTART");
    mkBtn(w, IDC_SAVE, 320, 414, 120, 36, "SAVE INI");
    // v7.0.0: the two new bottom-bar buttons -- the 120 bpm sync tick and the
    // theme cycler (label = the ACTIVE theme, kThemes[g_theme].name).
    mkBtn(w, IDC_TICK, 448, 414, 150, 36, "120 BPM TICK TEST");
    mkBtn(w, IDC_THEME, 606, 414, 150, 36, kThemes[g_theme].name);
    // v9.1.5: the diagnosis log's save dialog -- the ring IS the log now,
    // and this button writes it wherever the user points (it sits in the
    // freed band under the status text, opposite the keyboard hints)
    mkBtn(w, IDC_SAVLOG, 560, 516, 306, 26, "DOWNLOAD LOG FOR DIAGNOSIS");
    // v8.4.2: the bottom-bar startup pill is GONE -- "launch at Windows
    // startup" is a plain tglRow again, the LAST row of page 0's right
    // column (same label + pill style as every other row; only its ORDER
    // changed). The bar keeps its five controls; nothing else moved.
    // v7.1.5 FLICKER-FREE STATUS: the STATIC is HIDDEN -- it only stores the
    // string; guiPaintFrame draws the band inside the frame buffer (one blit,
    // no erase-then-draw flicker four times a second). Writers go through
    // guiSetStatus, which invalidates the status band of the frame.
    // v7.1.20: the direct creations scale too (the factories do it for the
    // rest).
    // v9.0.2: THE THREE-LINE STATUS BAR. The band is three 18px rows (54px):
    // row 1 the engine state ("engine started"), rows 2-3 the health fields
    // split 4+4 -- the old single line appended all ten and clipped past
    // ~106 mono chars. A '\n' in the stored string starts the next row
    // (guiPaintFrame splits on it); the hidden STATIC never shows it.
    HWND st = CreateWindowExA(0, "STATIC", "engine stopped", WS_CHILD,
                              S(14), S(458), S(852), S(54),
                              w, (HMENU)(INT_PTR)IDC_STATUS, nullptr, nullptr);
    SendMessageA(st, WM_SETFONT, (WPARAM)g_fMono, TRUE);
    tsTrackChild(st, 14, 458, 852, 54, &g_fMono);   // the dpi ledger
    // v6.6.6: no WS_EX_CLIENTEDGE -- the etched 3D edge rendered in light
    // classic colors was the "ghost bordered box"; WM_PAINT draws the frame.
    // v9.1.5: THE PANE IS GONE -- the EDIT control, its font ledger, its
    // dark subclass and its flicker buffer are retired whole. The status
    // band above is the only text surface; the log is the ring, one button
    // away (IDC_SAVLOG in the hint band below).
    // tab strip -- v7.0.4: ONE custom control (see tabStripProc above). The
    // six BUTTONs, their regions and the frame-painted halo are all retired.
    guiMakeTabStrip(w);
    guiBuildPages(w);
}

static void guiShowPage(HWND w, int p) {
    // v7.0.9: FLUSH EVERY PENDING RENDER FIRST (field directive: "make sure
    // every render updates before the atomic repaint"). Any window still
    // holding an invalidated region paints NOW, under the OLD page -- nothing
    // stale can land during or after the switch.
    UpdateWindow(w);
    // v7.0.6: the page switch is ATOMIC. The old hide-then-show let exposed
    // parent rects hit the screen between the two passes -- one blank frame.
    // WM_SETREDRAW freezes the frame through both; ONE synchronous
    // RedrawWindow then shows the finished page immediately, no fade on the
    // content (the tabs keep theirs -- that is the wanted animation).
    SendMessageA(w, WM_SETREDRAW, FALSE, 0);   // v7.0.6: freeze (no MFC SetRedraw in Win32)
    for (int i = 0; i < 3; ++i)
        for (size_t k = 0; k < g_pageHw[i].size(); ++k)
            ShowWindow(g_pageHw[i][k], i == p ? SW_SHOW : SW_HIDE);
    SendMessageA(w, WM_SETREDRAW, TRUE, 0);
    g_tab = p;
    // v7.0.8: the fade anchor is stamped BEFORE the atomic repaint. The
    // reverse order made the synchronous pass read a STALE anchor (full
    // glow), the next tick fs ~ 0, then the ramp back: full -> off -> fade-in
    // on every click. Anchor first = the paint is already fs ~ 0 and the
    // glow climbs monotonically.
    g_tabAnimStart = GetTickCount64();
    // v7.7.8 THE TAB-SWITCH FLICKER (the field: "on tab menu change, the
    // uDWM window flickers on redraw, which is not cool"). The RDW_ERASE
    // here -- plus the erase WM_SETREDRAW(TRUE) queues -- ran WM_ERASEBKGND
    // over the WHOLE client before the buffered paint: one flat theme-color
    // intermediate frame the DWM sampled on every click (the v7.0.9 note's
    // "nothing to flicker" stopped holding when v7.6.13's never-black belt
    // brought the erase back). The frame never changes on a tab switch --
    // only the page children do -- so the erase is pure loss now: RDW_NOERASE
    // suppresses the pending erase flags, the synchronous pass re-renders
    // the buffered face and lands it as ONE blit, and the intermediate state
    // is the PREVIOUS frame -- no flat flash, no blank beat. The belt stays
    // armed on every other repaint path (theme changes, resizes, DPI).
    RedrawWindow(w, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_NOERASE);
    // v7.0.4/v7.0.5: only the strip animates. timeBeginPeriod(1) for the
    // life of the animation -- a bare 16 ms WM_TIMER lands on the ~15.6 ms
    // tick and the eased ramp quantizes into visible steps. One begin per
    // run, released exactly once (WM_TIMER id 2).
    if (!g_fadePeriod) { timeBeginPeriod(1); g_fadePeriod = true; }
    SetTimer(w, 2, 16, nullptr);
    if (HWND ts = GetDlgItem(w, IDC_TABSTRIP)) InvalidateRect(ts, nullptr, TRUE);
}

// ---- v6.6.1: repaint helpers -----------------------------------------------
// Owner-drawn children own their pixels: invalidating the frame never
// repaints them (the "only updates when I minimize" bug). Every visual state
// change invalidates the exact child it changed.
static void guiRepaint(HWND w, int id) {
    if (HWND h = GetDlgItem(w, id)) InvalidateRect(h, nullptr, TRUE);
}
static void guiRepaintSlots(HWND w) {
    for (int i = 0; i < 5; ++i) guiRepaint(w, IDC_SLOT1 + i);
}

// ---- v7.0.6: the button render buffer (THE 1PX CLIP FIX) --------------------
// One shared memory surface, grown to the largest button seen, with one
// spare column/row -- the gutter absorbs the border stroke's outer AA half a
// DC-sized surface clipped away -- and the finished face lands as ONE opaque
// blit cropped to the item rect.
static HDC     g_btnDc    = nullptr;
static HBITMAP g_btnBm    = nullptr, g_btnBmOld = nullptr;
static int     g_btnW = 0, g_btnH = 0;
static HDC guiBtnBufEnsure(int w, int h) {
    if (g_btnDc && w + 1 <= g_btnW && h + 1 <= g_btnH) return g_btnDc;
    if (g_btnBmOld) {
        SelectObject(g_btnDc, g_btnBmOld);
        DeleteObject(g_btnBm);
        g_btnBm = nullptr; g_btnBmOld = nullptr;
    }
    if (g_btnDc) { DeleteDC(g_btnDc); g_btnDc = nullptr; }
    HDC sdc = GetDC(nullptr);
    g_btnDc = CreateCompatibleDC(sdc);
    g_btnBm = CreateCompatibleBitmap(sdc, w + 1, h + 1);   // the +1: the AA gutter
    ReleaseDC(nullptr, sdc);
    if (!g_btnDc || !g_btnBm) {
        if (g_btnDc) { DeleteDC(g_btnDc); g_btnDc = nullptr; }
        if (g_btnBm) { DeleteObject(g_btnBm); g_btnBm = nullptr; }
        return nullptr;
    }
    g_btnBmOld = (HBITMAP)SelectObject(g_btnDc, g_btnBm);
    g_btnW = w + 1; g_btnH = h + 1;
    return g_btnDc;
}

// ---- v6.6.1: "Run at Windows startup" (HKCU Run key, no shell:startup hack)
static const char* kRunKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const char* kRunVal = "twinspeak";

static bool startupEnabled() {
    HKEY k;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return false;
    const LONG r = RegQueryValueExA(k, kRunVal, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static void startupSet(bool on) {
    HKEY k;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (on) {
        char exe[MAX_PATH];
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string cmd = std::string("\"") + exe + "\" --tray";
        RegSetValueExA(k, kRunVal, 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)cmd.size() + 1);
    } else {
        RegDeleteValueA(k, kRunVal);
    }
    RegCloseKey(k);
}

// ---- v6.6.1: the tray icon --------------------------------------------------
// v7.1.20: the tip reflects the engine state (updated on start/stop only --
// no polling), a failed NIM_ADD retries every 2 s on timer id 3 (the
// tray-only sign-in launch can beat the shell and must recover), and the
// icon handle is LR_SHARED so re-adds after an explorer restart leak
// nothing.
static void trayUpdateTip(bool running) {
    if (!g_trayVisible) return;
    g_nid.uFlags = NIF_TIP;
    lstrcpynA(g_nid.szTip, running ? "TidyVision TwinSpeak -- engine running"
                                   : "TidyVision TwinSpeak -- engine stopped",
              (int)sizeof(g_nid.szTip));
    Shell_NotifyIconA(NIM_MODIFY, &g_nid);
}
static void trayRemove() {
    if (!g_trayVisible) return;
    Shell_NotifyIconA(NIM_DELETE, &g_nid);
    g_trayVisible = false;
}
static void trayAdd() {
    if (!g_hwnd || g_trayVisible) return;
    // v7.2.12: a re-add (explorer restart) keeps the ORIGINAL owner window.
    // The old code re-pointed the icon at the current g_hwnd every time, so
    // a TaskbarCreated re-add after the panel was built silently moved the
    // callback from the tray surrogate to the panel -- harmless while both
    // live, but it breaks the owner-only TaskbarCreated guard below and it
    // is a surprise nobody asked for. First add: the current window.
    const HWND owner = g_nid.hWnd ? g_nid.hWnd : g_hwnd;
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize           = sizeof(g_nid);
    g_nid.hWnd             = owner;
    g_nid.uID              = 1;
    g_nid.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_APP + 3;
    // v7.2.12: the tray wants the SMALL icon. LR_DEFAULTSIZE loaded the
    // 32 px shell icon and the notification area down-scaled it to the
    // tray's small size on every draw -- the soft-looking icon next to
    // every other tray icon. SM_CXSMICON/SM_CYSMICON is the size the tray
    // actually renders (16 px @ 96 dpi, DPI-scaled), the same pair the
    // window class loads for hIconSm.
    g_nid.hIcon = (HICON)LoadImageA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(1),
                                    IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                    GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (!g_nid.hIcon) g_nid.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    lstrcpynA(g_nid.szTip, "TidyVision TwinSpeak", (int)sizeof(g_nid.szTip));
    g_trayVisible = Shell_NotifyIconA(NIM_ADD, &g_nid) != FALSE;
    if (!g_trayVisible) {
        // v7.1.20: the shell was not ready (a sign-in launch can beat the
        // taskbar). Retry on the owner window until it lands; TaskbarCreated
        // covers the explorer-restart case on top.
        SetTimer(g_hwnd, 3, 2000, nullptr);
        return;
    }
    // v7.2.12: kill the retry wherever it was armed -- the failed add may
    // have armed timer 3 on the SURROGATE while this success runs after the
    // panel took g_hwnd over (an orphan 2 s no-op timer otherwise).
    KillTimer(owner, 3);
    if (g_hwnd != owner) KillTimer(g_hwnd, 3);
    // v7.2.12: the tip must match the engine the moment the icon lands. A
    // sign-in add that needed the retry timer landed AFTER guiStartEngine's
    // trayUpdateTip -- which was swallowed (the icon did not exist yet) --
    // and the tip then stayed the generic one for the whole session.
    trayUpdateTip(g_engState.load() != 0);
    // v7.5.1: the v7.1.20 "explain the first 3 closes" balloon block that
    // lived here is GONE. It was dead code from the day it shipped (trayAdd
    // early-returns while the icon is already up -- always, in the normal
    // close-to-tray flow), and the one balloon twinspeak answers a close
    // with now lives in WM_CLOSE, text the field chose, every close.
}
// v7.1.6: a balloon with caller-supplied text. The start refusals speak
// through it, and since v7.5.1 so does the close-to-tray confirmation --
// "TwinSpeak is now in system tray.", fired AFTER the hide so the shell
// never sees a notification whose owner window is mid-vanish.
static void trayBalloon(const char* text) {
    if (!g_trayVisible) return;
    g_nid.uFlags       = NIF_INFO;
    lstrcpynA(g_nid.szInfoTitle, "TidyVision TwinSpeak", (int)sizeof(g_nid.szInfoTitle));
    lstrcpynA(g_nid.szInfo, text, (int)sizeof(g_nid.szInfo));
    g_nid.dwInfoFlags = NIIF_INFO;
    Shell_NotifyIconA(NIM_MODIFY, &g_nid);
}

// ---- v7.1.20: window-level helpers ------------------------------------------
// UIPI: an elevated twinspeak must still receive explorer's TaskbarCreated
// broadcast and the second-instance messages, or the tray icon is lost on
// an explorer restart and duplicate launches fall to the MessageBox.
static void tsAllowUiMessages(HWND w) {
    if (!w) return;
    // local types: header-independent (old/mingw SDKs may not declare them)
    typedef struct TS_CFS { DWORD cbSize; DWORD ExtStatus; } TS_CFS;
    typedef BOOL (WINAPI *TS_CWMFE)(HWND, UINT, DWORD, TS_CFS*);
    #ifndef MSGFLT_ALLOW
    #define MSGFLT_ALLOW 1
    #endif
    const TS_CWMFE f = (TS_CWMFE)(void*)GetProcAddress(
        GetModuleHandleA("user32.dll"), "ChangeWindowMessageFilterEx");
    if (!f) return;                       // pre-Win7: no UIPI, nothing to do
    f(w, g_taskbarCreated, MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 4,       MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 5,       MSGFLT_ALLOW, (TS_CFS*)nullptr);
    f(w, WM_APP + 6,       MSGFLT_ALLOW, (TS_CFS*)nullptr);   // v7.2.1: --exit clean stop
}
// A real, keyboard-reachable quit: "Exit twinspeak" joins the system menu
// (Alt+Space, or right-click the bar) next to Close -- the only quit was
// buried in the tray menu.
static void tsAddSysExit(HWND w) {
    HMENU sm = GetSystemMenu(w, FALSE);
    if (!sm) return;
    AppendMenuA(sm, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(sm, MF_STRING, IDM_TRAY_EXIT, "Exit twinspeak (stops the engine)");
}
// Clamp an open window back into the nearest monitor's work area -- the bar
// stays reachable after a monitor unplug, a resolution drop, or a restored
// position from a since-disconnected display.
static void guiClampToWorkArea(HWND w) {
    if (!w || !IsWindow(w)) return;
    RECT wr; if (!GetWindowRect(w, &wr)) return;
    HMONITOR mon = MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi; mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoA(mon, &mi)) return;
    int x = wr.left, y = wr.top;
    const int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    if (y + wh > mi.rcWork.bottom) y = mi.rcWork.bottom - wh;
    if (y < mi.rcWork.top) y = mi.rcWork.top;      // taller than the work area: pin the bar
    if (x + ww > mi.rcWork.right) x = mi.rcWork.right - ww;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (x != wr.left || y != wr.top)
        SetWindowPos(w, nullptr, x, y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
// Window-position persistence: captured on every hide / shutdown, spliced
// into the ini by the normal save (gui_window_x / gui_window_y).
// (g_guiWinX / g_guiWinY are defined above loadIni -- v7.1.20.)
static void guiCaptureWindowPos(HWND w) {
    // v7.1.20: only the real panel -- never the hidden tray surrogate (a
    // taskkill WM_CLOSE broadcast would otherwise capture its dummy rect).
    if (!w || !IsWindow(w) || w == g_trayWnd || w != g_hwnd) return;
    RECT wr; if (!GetWindowRect(w, &wr)) return;
    g_guiWinX = wr.left;    // full int: virtual-screen coords can be negative
    g_guiWinY = wr.top;
}
// ---- v7.1.6 TRAY-FIRST: the deferred control window -------------------------
// A --tray (startup) launch builds NOTHING but the invisible tray owner; the
// real panel is constructed HERE, on demand: the first tray double-click,
// "Open twinspeak" in the tray menu, or a second instance's "come up".
// The same sequence the boot path used to run at sign-in runs exactly once,
// in the same order, so the finished UI still paints before it is ever
// shown (the v6.6.5 white-flash trick is preserved: create hidden, render
// the whole tree into the redirection surface, show after).
// The panel is a NORMAL top-level window: while tray-only nothing is shown
// so nothing takes a taskbar slot; the moment the panel opens it gets its
// taskbar button (and Alt-Tab entry) so it can be seen and reached like any
// window; closing hides it and the button goes away -- the tray icon remains.
static bool guiCreateRealWindow() {
    if (g_hwnd && g_hwnd != g_trayWnd) return true;   // already built
    HINSTANCE hi = GetModuleHandleA(nullptr);
    // v7.8.0 THE PLAIN NATIVE FRAME, FINISHED. The window is a stock
    // WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN: the caption, the icon, the
    // title, the three caption buttons (WS_SYSMENU gates the group -- it is
    // BACK on the style, so the native min/max/close return), the Alt+Space
    // system menu, Alt+F4, the snap layouts, the resize edges, the shadow
    // and the DPI story are all Windows' own, pixel-perfect by definition at
    // every scale. No WM_NCCALCSIZE insets, no WM_NCHITTEST bands, no DWM
    // extend, no painted band -- everything the v7.6.x/v7.7.x line grew to
    // fake the frame is retired. The outer size comes from AdjustWindowRectEx
    // around the designed 880x620 client, exactly what a plain app does.
    // v9.0.1 THE FIXED WINDOW (field-directed: "Also make the window
    // unresizable too."). WS_THICKFRAME and WS_MAXIMIZEBOX are OFF the style:
    // the frame is the classic fixed-size dialog -- thin border, caption,
    // minimize + close buttons, no resize edges, no maximize button, no
    // caption-double-click maximize, no snap (drag-to-edge and Win+arrows
    // resize, so they are gone with the edges). The rest of the v7.8.0 plain
    // native frame story stands: the system owns the caption, the icon, the
    // buttons, the shadow and the DPI story. The outer size still comes from
    // AdjustWindowRectEx around the designed 880x542 client (v9.1.5: the
    // status band's third row), and
    // WM_GETMINMAXINFO pins min==max track to that size at the CURRENT DPI
    // (see guiWndProc) -- WM_DPICHANGED re-derives the scale first and sizes
    // the window itself, so a monitor change still lands the right frame.
    // v7.1.26 THE WINDOW IS UNICODE, END TO END: CreateWindowExW +
    // DefWindowProcW -- the title is the full brand the taskbar, Alt-Tab
    // and Task Manager's app entry read.
    DWORD kstyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU
                   | WS_MINIMIZEBOX | WS_CLIPCHILDREN;   // v9.0.1: fixed size
    RECT krc = { 0, 0, KCLI_W, KCLI_H };
    AdjustWindowRectEx(&krc, kstyle, FALSE, 0);
    const int kww = krc.right - krc.left;
    const int kwh = krc.bottom - krc.top;
    g_hwnd = CreateWindowExW(0, L"twinspeak.control",
                             L"TidyVision TwinSpeak",     // v7.2.1: the brand the taskbar,
                                                          // Alt-Tab and Task Manager read
                             kstyle,
                             CW_USEDEFAULT, CW_USEDEFAULT, kww, kwh,
                             nullptr, nullptr, hi, nullptr);
    if (!g_hwnd) return false;
    {   // v7.8.0: the ONLY DWM touches left on the plain frame -- the square
        // corners (DWMWCP_DONOTROUND, the v7.1.23 standing order; a no-op on
        // Windows 10, where the frame is flat by default) and the immersive
        // dark-mode dial (guiApplyDwmMode re-reads the theme and programs
        // DWMWA_USE_IMMERSIVE_DARK_MODE with the 19 fallback; applyTheme
        // parked the mode pre-creation, this call lands it on the live
        // window). The NC rendering policy pin and the glass-sheet extend
        // ({0,0,32,0}) are retired with the custom chrome -- the default
        // frame owns its own pixels now. (dwmapi.h is not included -- the
        // house spelled-out typedefs.)
        typedef HRESULT (WINAPI *TS_DWMSA)(HWND, DWORD, LPCVOID, DWORD);
        const TS_DWMSA dwmSet = (TS_DWMSA)GetProcAddress(
            LoadLibraryA("dwmapi.dll"), "DwmSetWindowAttribute");
        if (dwmSet) {
            const int corner = 1;   // DWMWCP_DONOTROUND -- square corners
            dwmSet(g_hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */,
                   &corner, sizeof(corner));
        }
        guiApplyDwmMode();
    }
    // v7.1.20: keyboard-reachable quit in the system menu + UIPI openings.
    tsAddSysExit(g_hwnd);
    tsAllowUiMessages(g_hwnd);
    // v7.1.20: restore the last captured position (spliced into the ini by
    // the normal save); guiClampToWorkArea at show time catches monitors
    // that have gone away since.
    if (g_guiWinX != -99999 && g_guiWinY != -99999)
        SetWindowPos(g_hwnd, nullptr, g_guiWinX, g_guiWinY, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    guiBuildControls(g_hwnd);
    controlsFromCfg(g_hwnd);
    guiShowPage(g_hwnd, 0);
    guiFillCombos(g_hwnd);
    // v6.6.5 WHITE-FLASH FIX: render the ENTIRE tree into the (still hidden)
    // redirection surface now, so the first frame DWM composites is the
    // finished UI; SW_SHOWNA then costs no extra activate/erase cycle.
    RedrawWindow(g_hwnd, nullptr, nullptr,
                 RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
    SetTimer(g_hwnd, 1, 250, nullptr);

    // v9.1.5: no drain -- the ring IS the log now, saved on demand
    // (IDC_SAVLOG); the health line feeds the status band through
    // g_lastHealth on its own.
    tlog("[twinspeak] gui           : control window up -- ini at %s\n", g_guiIniPath.c_str());
    return true;
}

// ---- v7.1.7 was: the taskbar slot, managed explicitly. RETIRED v7.1.26. -----
// The panel used to register itself through ITaskbarList::AddTab on every
// show (a v7.1.7 workaround for a button that lagged behind a no-activate
// show) and DeleteTab on every hide. On Win11's labeled taskbar that
// registration is WORSE than redundant: the shell files the button as a
// TAB, and tabs render as minimal-width items -- icon + first letter of
// the title -- which is exactly the one-letter stub the field kept seeing
// through v7.1.23's process AUMID and v7.1.25's per-window AUMID. A normal
// visible top-level window gets its NATIVE button when shown (full size,
// full label, native active highlight) and loses it when hidden, with zero
// registration from us. The whole hand-rolled ITaskbarList vtable goes with
// it; the per-window System.AppUserModel.ID (v7.1.25) went with v7.4.9.

// ---- v7.1.25 was: the taskbar label, claimed at the WINDOW level. RETIRED
// ---- v7.4.9. --------------------------------------------------------------
// The panel carried a per-window System.AppUserModel.ID through
// SHGetPropertyStoreForWindow + IPropertyStore::SetValue (shell32 exports,
// resolved dynamically -- the house trick). v7.4.9 retires it whole, and the
// panel is a fully VANILLA window again. Why:
//   * It never fixed what it was added for. Its own birth note (v7.1.25)
//     says the one-letter stub "the field kept seeing" survived the
//     process AUMID (v7.1.23) AND this property; the stub actually died
//     with v7.1.26's end-to-end Unicode conversion (an ANSI title read of
//     a UTF-16 title stops at the first byte -- "T").
//   * It was the ONE thing that made this window not-a-normal-window. On
//     Win11's labeled taskbar an AUMID-carrying window's button belongs to
//     the AUMID group's lifecycle rather than the plain window path -- and
//     this app runs the exact setup the labeled taskbar is documented to
//     mishandle: TWO processes (the sign-in --tray twin and the plain
//     launch) sharing one AUMID. v7.4.7/v7.4.8 exercised the show, the
//     foreground and the style channels and the button still stayed
//     unborn; a vanilla window rides the default path instead -- visible
//     top-level window -> NATIVE button on show/activation, the path every
//     normal Win32 app uses and the path the user's own unfocus/refocus
//     was already successfully forcing.
//   * The process AUMID (v7.1.23, guiMain) stays: grouping, jumplist and
//     the balloon notifications hang off it, and the taskbar label reads
//     the window TITLE ("TidyVision TwinSpeak") like any normal window.

// ---- v7.4.9: THE NAME-CHANGE CHANNEL ---------------------------------------
// The fourth and last birth channel, and the one that cannot be filtered by
// the paths above: EVENT_OBJECT_NAMECHANGE. A title write on a visible
// top-level window makes the taskbar re-read the window and birth the
// NATIVE button if it is still missing -- the standard remedy for a button
// that never appeared. The flip is invisible: the trailing space renders
// identically, and the bar paints its own title bytes anyway.
static int g_tbNag = 0;   // v7.4.9: pending re-announces, one per 250 ms tick
static int g_tbCycle = 0; // v7.4.10: ticks until the second activation replays
                          // (the unfocus + refocus replay -- see
                          // tsReplayActivation below; armed at every first
                          // show, spent in WM_TIMER)
static bool g_tbForce = false; // v7.4.11: the armed replay TAKES the
                               // foreground first (set by the
                               // show-from-hidden arm -- the tray path,
                               // where the foreground belongs to the tray
                               // after the click and a guard-only replay
                               // would never run; cleared when spent)

static void tsAnnounceToTaskbar(HWND w) {
    if (!w || !IsWindow(w)) return;
    wchar_t title[128];
    const int n = GetWindowTextW(w, title, 126);
    if (n <= 0) return;
    wchar_t bumped[128];
    wcscpy(bumped, title);
    wcscat(bumped, L" ");
    SetWindowTextW(w, bumped);   // fires EVENT_OBJECT_NAMECHANGE
    SetWindowTextW(w, title);    // fires it again, restores the exact title
}

// ---- v7.4.8: THE BUTTON AUDIT ------------------------------------------------
// The taskbar button is the shell's own birth: a visible top-level window
// gets one. But the birth rides the shell's event channels, and the field
// machine has now missed it on BOTH: the show event (v7.1.7's "a button
// that lagged behind a no-activate show" -- v7.4.7 made the first show
// activating and the button STILL stayed unborn), and the foreground event
// (the launch activation can be suppressed by the foreground lock, so no
// foreground event fires for the window at all -- the user's own unfocus +
// refocus cycle is the first real foreground event the shell sees, which is
// exactly when the button finally appeared). The audit makes the birth
// independent of both channels, after every first show:
//   1. If the window did not actually win the foreground, take it with the
//      thread-input attach dance (the classic SetForegroundWindow unlock:
//      attach to the foreground thread's input queue, call, detach -- the
//      foreground lock denies a plain call from a process whose launch
//      grant has gone stale).
//   2. Assert WS_EX_APPWINDOW once. A button-worthiness style change is a
//      THIRD channel that depends on neither the show event nor the
//      foreground event -- win32k announces the style change, the taskbar
//      re-evaluates the window and births the NATIVE button (full size,
//      full label). This is a style bit, NOT ITaskbarList::AddTab -- AddTab
//      is what Win11 files as a TAB and renders as a one-letter stub (the
//      v7.1.26 trap). For a normal top-level window the bit is what the
//      default styles already produce, so it changes nothing visually; it
//      only guarantees the button can never stay unborn.
//   3. (v7.4.9) Re-announce the window title (the name-change channel) and
//      arm the 250 ms nag budget -- see tsAnnounceToTaskbar below.
static void tsEnsureTaskbarButton(HWND w) {
    if (!w || !IsWindow(w)) return;
    if (GetForegroundWindow() != w) {
        const DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const DWORD myTid = GetCurrentThreadId();
        const BOOL attached = (fgTid && fgTid != myTid)
                              ? AttachThreadInput(myTid, fgTid, TRUE) : FALSE;
        SetForegroundWindow(w);
        SetFocus(w);
        if (attached) AttachThreadInput(myTid, fgTid, FALSE);
    }
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (!(ex & WS_EX_APPWINDOW)) {
        SetWindowLongPtrW(w, GWL_EXSTYLE, ex | WS_EX_APPWINDOW);
        SetWindowPos(w, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE |
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
    // v7.4.9: the name-change channel -- the birth channel that depends on
    // neither the show, nor the foreground, nor the style event. Fired here
    // once immediately and then once per 250 ms tick for ~3 s (the nag
    // budget), which covers the sign-in race: a panel shown while the
    // taskbar is still starting misses EVERY birth event, and the
    // re-announce is the first channel it processes once it listens.
    // Announce-only: no foreground stealing, no style churn, invisible (the
    // bar paints its own title; the flip is one trailing space apart).
    tsAnnounceToTaskbar(w);
    g_tbNag = 12;
}

// ---- v7.4.10: THE SECOND ACTIVATION -----------------------------------------
// The one birth trigger the field machine has NEVER missed is the user's
// own unfocus + refocus cycle: the panel loses the foreground, the panel
// regains it -- a SECOND activation of an ALREADY-VISIBLE window. Every
// channel the audit exercised (show v7.4.7, foreground v7.4.8, style
// v7.4.8, name-change v7.4.9) fires at or right after the FIRST
// activation; this is the one re-evaluation that happens after, and it
// is the one that always works there. No version ever replayed it: the
// fresh start shows-and-activates in one transaction and tsEnsureTask
// BarButton skips its dance when the window IS foreground, so after the
// first activation nothing ever happens again. This replays the pair
// programmatically: a 1x1 off-screen proxy takes the foreground for one
// instant and hands it straight back. Proxy rules: WS_EX_TOOLWINDOW (no
// taskbar entry, no Alt-Tab entry), 1x1 at -32000,-32000 (off every
// monitor), the pre-registered "static" class (nothing to register).
// The guard is the point: run ONLY while the panel still owns the
// foreground. If the user already clicked away, either they came back
// (their refocus was the real replay) or they are elsewhere (we never
// steal focus -- their next refocus births the button as it always has).
// The blip itself is one activation round trip inside our own process:
// the bar repaints active -> inactive -> active through its buffered
// paths and the fade presenter re-presents -- nothing else moves.
// v7.4.11: the tray come-up arms the replay FORCED (g_tbForce). The click
// granted the foreground to the tray, this process has no grant of its
// own, and the restore's foreground calls can lose that race -- the
// plain replay would exit at the guard every time and the button would
// wait for a manual unfocus + refocus. Forced, the replay takes the
// foreground with the attach dance first (the user asked for this
// window), then runs the blip unchanged. The plain-start arm stays
// unforced -- v7.4.10 as shipped.
static void tsReplayActivation(HWND panel, bool force) {
    if (!panel || !IsWindow(panel) || !IsWindowVisible(panel)
        || IsIconic(panel) || g_hwnd != panel) return;
    if (GetForegroundWindow() != panel) {
        if (!force) return;
        // v7.4.11: the forced replay does not stand down here -- it TAKES
        // the foreground first, with the v7.4.8 attach dance. The click on
        // the tray icon granted the foreground to the tray (Explorer);
        // this process, running hidden since sign-in, has no grant of its
        // own, so the activating show, the plain SetForegroundWindow and
        // even the audit's dance in guiRestoreWindow can all lose that
        // race -- 500 ms later the panel is still not foreground, the
        // plain replay exits at this guard and the button waits for the
        // user's own unfocus + refocus. The user clicked the icon to OPEN
        // this window: taking the foreground is the request, not a theft.
        // Denied twice, stand down quietly (the next real refocus births
        // the button as it always has).
        const DWORD fgTid = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const DWORD myTid = GetCurrentThreadId();
        const BOOL attached = (fgTid && fgTid != myTid)
                              ? AttachThreadInput(myTid, fgTid, TRUE) : FALSE;
        SetForegroundWindow(panel);
        SetFocus(panel);
        if (attached) AttachThreadInput(myTid, fgTid, FALSE);
        if (GetForegroundWindow() != panel) return;
    }
    const HWND proxy = CreateWindowExW(WS_EX_TOOLWINDOW, L"static", L"",
                                       WS_POPUP, -32000, -32000, 1, 1,
                                       nullptr, nullptr,
                                       GetModuleHandleA(nullptr), nullptr);
    if (!proxy) return;
    ShowWindow(proxy, SW_SHOWNOACTIVATE);   // visible so it can take focus;
                                            // off-screen 1x1 toolwindow
    SetForegroundWindow(proxy);             // the unfocus half
    Sleep(40);                              // two DISTINCT foreground events
    SetForegroundWindow(panel);             // the refocus half -- the ride
    SetFocus(panel);
    DestroyWindow(proxy);
}

static void guiRestoreWindow() {
    // v7.1.6 TRAY-FIRST: the first ask BUILDS the panel (tray double-click,
    // tray menu, second instance); every later ask just shows it.
    if (!guiCreateRealWindow()) return;
    g_userShown = true;   // v7.1.5: a user asked for the window -- boot yields stop
    const bool wasHidden = !IsWindowVisible(g_hwnd);   // v7.4.10: show-from-hidden?
    ShowWindow(g_hwnd, IsIconic(g_hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_hwnd);
    tsEnsureTaskbarButton(g_hwnd);   // v7.4.8: the audit -- birth the button if the shell missed it
    // v7.4.10: the second activation, armed (~500 ms out) for every
    // show-from-hidden (tray click, tray menu, second-instance come-up).
    // A re-show on an already-visible window (the no-op focus refresh)
    // does not re-arm: the shell re-evaluated nothing.
    // v7.4.11: the arm is FORCED -- the tray owns the foreground after
    // the click and this process holds no grant; the plain replay would
    // exit at its guard every time (see tsReplayActivation).
    if (wasHidden) {
        g_tbCycle = 2; g_tbForce = true;
        // v7.6.13: the first-frame belt rides every show-from-hidden too
        // (same reasoning as the plain-launch show in guiMain).
        InvalidateRect(g_hwnd, nullptr, TRUE);
        UpdateWindow(g_hwnd);
    }
    // v7.1.26: no ITaskbarList::AddTab anymore -- the native button arrives
    // with the show, full-size and fully labeled (see the taskbar note above).
    guiClampToWorkArea(g_hwnd);              // v7.1.20: survive dead monitors
    // v7.4.4 THE SHADOW REBUILD. Close-to-tray hides with SW_HIDE, which
    // retires the window's DWM visual -- the drop shadow goes with it.
    // SW_SHOW resurrects the window from the frame metadata cached at the
    // last frame change WITHOUT recomputing the NC geometry, and the shadow
    // is rebuilt at the stale bounds: detached from the real rect (the
    // tray-reopen ghost the field screenshotted). The WM_CREATE nudge
    // (v7.1.24, RAD main.c) is exactly the missing recompute -- one
    // SWP_FRAMECHANGED makes win32k re-run WM_NCCALCSIZE and DWM rebuild
    // the frame + shadow against the live rect. NOACTIVATE: the
    // SetForegroundWindow above just ran; the nudge must not start a second
    // activation flip behind it. Geometry only -- the glass sheet, the
    // recipe rows and every painted byte are untouched.
    SetWindowPos(
      g_hwnd, NULL,
      0, 0, 0, 0,
      SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
      SWP_NOACTIVATE
    );
    // v7.6.12: the sheet re-commit (v7.4.5) is retired with the sheet --
    // the native frame owns the shadow, and the SWP_FRAMECHANGED nudge
    // above is all the shadow rebuild a plain window ever needs.
    SetTimer(g_hwnd, 1, 250, nullptr);       // v7.1.20: the tick slept while hidden
}

// v7.5.0: the close-to-tray gesture, extracted from WM_CLOSE so the
// tray paths share one function: position captured for the ini, the 250 ms
// tick put to sleep, the icon ensured, the window hidden. The engine keeps
// running -- real exit stays in the tray menu and the system menu's "Exit
// twinspeak" (v7.8.0: with WS_SYSMENU back on the style, that system menu
// is Alt+Space reachable again, the native way).
// v7.5.0 (field): the NOTIFICATION is NOT part of the gesture -- an
// API-driven hide is SILENT. v7.5.1: WM_CLOSE's confirmation answers the
// close AFTER this gesture returns (the balloon must not race the vanish --
// a NIF_INFO modify dispatched while the owner window is mid-SW_HIDE can be
// dropped by the shell), and the old trayAdd(true) hint is gone with the
// v7.1.20 first-three-closes cap: the icon ensure here is silent.
static void guiHideToTray(HWND w) {
    guiCaptureWindowPos(w);
    KillTimer(w, 1);
    // v7.1.26: no DeleteTab -- hiding a window removes its native
    // taskbar button by itself.
    trayAdd();       // ensure the icon: the window must stay reachable
                     // (and the rare icon-was-missing re-add) -- SILENT
    ShowWindow(w, SW_HIDE);
}

// ---- v7.0.9: the frame render buffer (THE WATERMARK-FLICKER FIX)  -----------
// The frame face is rendered into this memory surface and lands on the screen
// as ONE blit -- no erase pass, no partial updates, nothing for DWM to sample
// mid-build. (Same technique as the button buffer below.)
// v7.7.9 -> v7.8.0: the buffer stays a 32bpp TOP-DOWN DIB SECTION
// (alpha-capable, every byte addressable). The alpha storage was bought for
// the retired extend band; it stays because a DIB is also the safer surface
// class generally -- GDI+'s blend path keeps its writes and BitBlt lands
// them verbatim.
static HDC     g_frmDc = nullptr;
static HBITMAP g_frmBm = nullptr, g_frmBmOld = nullptr;
static int     g_frmW = 0, g_frmH = 0;
static void*   g_frmBits = nullptr;          // v7.7.9: the DIB's bytes
static void guiFrameBufRelease() {
    if (g_frmBmOld) { SelectObject(g_frmDc, g_frmBmOld); g_frmBmOld = nullptr; }
    if (g_frmBm)    { DeleteObject(g_frmBm);             g_frmBm    = nullptr; }
    if (g_frmDc)    { DeleteDC(g_frmDc);                 g_frmDc    = nullptr; }
    g_frmBits = nullptr;                        // v7.7.9
    g_frmW = 0; g_frmH = 0;
}
static bool guiFrameBufEnsure(int w, int h) {
    if (g_frmDc && w == g_frmW && h == g_frmH) return true;
    guiFrameBufRelease();
    HDC sdc = GetDC(nullptr);
    g_frmDc = CreateCompatibleDC(sdc);
    BITMAPV5HEADER bi = {};                     // v7.7.9: the g_stripBm recipe
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = w;
    bi.bV5Height      = -h;                     // top-down
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;           // BGRA -- alpha byte lands
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;
    g_frmBm = CreateDIBSection(sdc, (BITMAPINFO*)&bi, DIB_RGB_COLORS,
                               &g_frmBits, nullptr, 0);
    ReleaseDC(nullptr, sdc);
    if (!g_frmDc || !g_frmBm) { guiFrameBufRelease(); return false; }
    g_frmBmOld = (HBITMAP)SelectObject(g_frmDc, g_frmBm);
    g_frmW = w; g_frmH = h;
    return true;
}
// v7.5.3a: long ini paths used to run off the version line and clip mid-glyph.
// Middle-truncate so BOTH ends stay visible (the drive and the file name).
static std::string tsMidTrunc(const std::string& s, size_t maxChars) {
    if (s.size() <= maxChars) return s;
    const size_t keep = maxChars > 3 ? (maxChars - 3) / 2 : 1;
    return s.substr(0, keep) + "..." + s.substr(s.size() - keep, keep);
}

// ---- v7.8.0 THE CUSTOM CAPTION BAND RETIRES, WHOLE -------------------------
// The field: "Remove any references of the one-file window header (leaving
// me with just the flat-style default windows 10 window)." Everything that faked a
// titlebar inside the client is gone: the band's face seat, the uDWM
// caption-button geometry (stripBtnRects/stripBtnAt), the hover/press glow
// state machine and its 16 ms timer, the hand-painted glyphs/title/icon,
// the row-0 border line, the opaque-band alpha pass, the band's NC mouse
// routing and the +kCapHDesign layout lead. The native caption draws it
// all, Windows-accurate at every scale, for free.
// ---- v7.8.0 THE DIAL -- the immersive mode rides the theme ------------------
// The field's standing law (v7.7.5): "make it so the whenever the titlebar
// color's hsl lightness is over 128 it switches to light mode and vice
// versa." The titlebar color is the live theme's background -- guic::cBg
// (the panel face and the titlebar read as one surface). The dial is the
// HSL lightness
//         L = (max(r,g,b) + min(r,g,b)) / 2     -- 0..255, NOT the luma
// and the switch is DWMWA_USE_IMMERSIVE_DARK_MODE (20, fallback 19), the
// attribute that dials the NATIVE frame's flat Windows 10 titlebar:
//     L > 128  -> light mode (0): the light titlebar, dark caption ink
//     L <= 128 -> dark mode (1): the dark titlebar, white caption ink
// applyTheme calls this on every theme click ("whenever" the color
// changes), creation lands the parked mode once the window exists, and the
// flip lands in the same breath: the SWP_FRAMECHANGED nudge (all Windows
// 11 needs) plus, since v7.8.1, the WM_NCACTIVATE caption ping -- the
// pair a minimize/restore really rides; Windows 10's DWM repaints its
// caption only on a render-state CHANGE, so the ping supplies one -- no
// theme click ever shows a stale titlebar.
static int  g_dwmDark = 1;             // the mode the native caption reads
static bool guiThemeWantsLight() {
    const COLORREF c = guic::cBg;
    const int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
    const int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return (mx + mn) / 2 > 128;        // the field's 128 dial, HSL L, 0..255
}
static void guiApplyDwmMode() {
    const int prev = g_dwmDark;
    g_dwmDark = guiThemeWantsLight() ? 0 : 1;
    if (!g_hwnd) return;               // pre-creation: parked; creation lands it
    typedef HRESULT (WINAPI *TS_DWMSA)(HWND, DWORD, LPCVOID, DWORD);
    const TS_DWMSA dwmSet = (TS_DWMSA)GetProcAddress(
        LoadLibraryA("dwmapi.dll"), "DwmSetWindowAttribute");
    if (dwmSet) {
        if (FAILED(dwmSet(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */,
                          &g_dwmDark, sizeof(g_dwmDark)))) {
            dwmSet(g_hwnd, 19, &g_dwmDark, sizeof(g_dwmDark));   // 1809's id
        }
    }
    if (prev == g_dwmDark) return;     // no flip: the caption already reads right
    // pass 1: the frame-change nudge -- win32k re-runs the NC calc. On
    // Windows 11 this alone repaints the caption; on 10 it is necessary
    // but (as the field proved) not sufficient.
    SetWindowPos(g_hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                 SWP_NOACTIVATE | SWP_FRAMECHANGED);
    // pass 2, v7.8.1 THE CAPTION PING. The field report: on Windows 10 the
    // theme click landed the attribute (a state change proved it) but the
    // native titlebar kept the old mode until minimize/restore. The Win10
    // DWM re-renders its caption only when the caption's RENDER STATE
    // changes -- an activation flip, a text change, a geometry change; a
    // new attribute value alone dirties nothing, and a frame change with
    // no geometry behind it does not reach the caption on 10. The state
    // change that always worked is really the WM_NCACTIVATE(FALSE) /
    // WM_NCACTIVATE(TRUE) pair crossing the caption, so ping that pair
    // directly: the opposite-state pass re-renders the caption against
    // the NEW attribute, the live-state pass lands back where the window
    // truly is. Both synchronous inside DefWindowProcW (this wndproc owns
    // no NC cases since v7.8.0); no focus, no z-order, no activation
    // state is touched, and the two paints compose as one frame -- no
    // flash. lParam 0 = draw normally (the -1 skip-paint form is exactly
    // what must NOT ride here). Hidden window (tray-mode theme flips):
    // the paints land in the redirection surface and the next show
    // composes the new mode -- still correct.
    const bool live = (GetActiveWindow() == g_hwnd ||
                       GetForegroundWindow() == g_hwnd);
    SendMessageW(g_hwnd, WM_NCACTIVATE, live ? FALSE : TRUE, 0);
    SendMessageW(g_hwnd, WM_NCACTIVATE, live ? TRUE : FALSE, 0);
}

// The content face -- background, page panel, log frame, version line,
// status, keyboard map, watermark -- into ANY dc (the memory buffer
// normally, the screen directly as the no-buffer fallback).
// v7.8.0: CONTENT ONLY. The native caption owns every pixel above the
// client; there is no band to seat, no glyph to ink, no sheet to fight.
// The paint fills the whole client in plain design space (y = 0 is the
// first row under the native titlebar) and hands the DC back unshifted --
// no viewport trick, no byte-direct pass, nothing to restore at the tail.
static void guiPaintFrame(HDC dc, int cw, int ch) {
    const RECT full = { 0, 0, cw, ch };
    FillRect(dc, &full, g_brBg);          // v7.0.9: the erase used to do this
    const RECT panel = { S(12), KPANEL_T, S(866), KPANEL_B };
    FillRect(dc, &panel, g_brPanel);
    FrameRect(dc, &panel, g_brPanel2);
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    // v9.1.5: the pane's 1px frame and the pane itself are RETIRED -- the
    // status band above is the only text surface; the hint band below keeps
    // the keyboard map, and the diagnosis log is one button away.

    char vbuf[640];
    // v8.4.3 THE HONEST WATERMARK: this corner still read "v7.8.4 | <ini>"
    // -- a hard literal the v7.9.0 banner fix missed. It prints the real
    // TWS_VERSION now, exactly like the banner and the ini header: it can
    // never go stale again.
    snprintf(vbuf, sizeof(vbuf), "v%s |  %s",
             TWS_VERSION, tsMidTrunc(g_guiIniPath, (size_t)S(89)).c_str());
    const RECT ver = { S(300), S(8), S(866), S(30) };
    guiAAString(g, dc, ver, vbuf, guic::cDim, g_fSml, 2);
    // v7.1.5 FLICKER-FREE STATUS: the engine/health line is painted HERE,
    // inside the frame buffer -- the STATIC child (hidden) only stores the
    // string. One blit, no flicker while the health line updates.
    // v9.0.2: THE THREE-LINE STATUS BAR. The stored string may carry '\n'
    // breaks -- each row paints into its own 18px slot of the 54px band
    // (row 1 the engine state, rows 2-3 the health fields), each row
    // ellipsizing at the band edge (NoWrap + ellipsis, as before). One-off
    // texts without breaks ("ini saved") simply paint row 1 and leave rows
    // 2-3 empty.
    char stb[512] = "";
    if (g_hwnd) GetDlgItemTextA(g_hwnd, IDC_STATUS, stb, (int)sizeof(stb));
    {
        const char* p = stb;
        for (int row = 0; row < 3; ++row) {
            const char* nl = strchr(p, '\n');
            std::string r(p, nl ? (size_t)(nl - p) : strlen(p));
            const RECT stc = { S(14), S(458 + 18 * row), S(866), S(458 + 18 * row + 18) };
            guiAAString(g, dc, stc, r.c_str(), guic::cAccent, g_fMono, 1);
            if (!nl) break;
            p = nl + 1;
        }
    }
    // v7.1.5: the keyboard map, tiny, in the free bottom-left half of the
    // watermark strip (the watermark owns the right half).
    const RECT kbr = { S(14), KLOG_BOTTOM, S(552), KCLI_H };
    guiAAString(g, dc, kbr,
                "tab = next ctl   ctrl+tab = page   +shift = backwards   space = on/off   arrows = sliders",
                guic::cDim, g_fSml, 1);
    guiWatermark(g);
}

// ---- the window procedure ---------------------------------------------------
// v7.1.5 MOUSE-INPUT SPACING: while a slider is mid-drag the per-tick status
// work is skipped -- the health line repaint lands on the NEXT tick instead
// of interleaving GDI+ frame renders between WM_MOUSEMOVE bursts.
static bool anySliderDragging() {
    for (std::map<HWND, Sld>::const_iterator it = g_sld.begin(); it != g_sld.end(); ++it)
        if (it->second.drag) return true;
    return false;
}
static bool guiIsToggle(int id) {
    switch (id) {
        // v8.4.0: IDC_TGL_LFEFOLD retired (the fold is built in, always on)
        // v9.5.1: IDC_TGL_OUT2FIRST retired with out2_first (integrated;
        // the id stays reserved like IDC_TGL_PINOUT before it)
        case IDC_TGL_STARTUP:   // v6.6.6: the startup pill (v8.4.2: the LAST row of page 0's right column)
        case IDC_TGL_CHIMES:    // v8.3.0: on page 0; IDC_TGL_VOLFOLLOW retired
        case IDC_TGL_EQ:
            return true;
    }
    return false;
}

static LRESULT CALLBACK guiWndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    // v7.8.0: every message flows to this switch and DefWindowProcW. The
    // native caption answers its own NC messages inside the default proc:
    // drag, snap, the buttons, the sysmenu, the resize edges, Alt+F4 --
    // nothing here answers for the frame anymore.
    // v6.6.1: explorer restarted -- the tray icon vanished; re-add it. v7.1.6
    // TRAY-FIRST: re-add ALWAYS (trayRemove + trayAdd): the icon owner may be
    // the invisible tray window (no control window exists yet), and explorer
    // lost every icon anyway -- a fresh NIM_ADD is the only thing that works.
    if (g_taskbarCreated && msg == g_taskbarCreated) {
        // v7.2.12: the OWNER window re-adds, once. The broadcast reaches
        // every top-level window of the class (the tray surrogate AND the
        // panel both carry the UIPI allowance), and two windows answering
        // it deleted + re-added the icon twice per explorer restart -- a
        // needless remove/add flicker racing the retry timer. g_nid.hWnd
        // names the one true owner (preserved across re-adds now); a
        // window that never added an icon (plain launch, no tray yet)
        // correctly skips: g_nid.hWnd is still null.
        if (w == g_nid.hWnd) {
            trayRemove();
            trayAdd();
        }
        return 0;
    }
    switch (msg) {
    case WM_DPICHANGED: {
        // v7.6.12: the boring, standard path -- the native frame owns the
        // DPI story ("forget about the dpi issue entirely"). The DWM's
        // suggested rect is applied, the scale re-derives, the fonts remake
        // and the tracked children re-seat through the local ledger (its
        // S() reads the same g_dpi96 the scale just stored). No guards, no
        // deferrals, no zoomed-host special cases.
        // v9.0.1 ORDERING: the scale lands BEFORE the resize, not after --
        // the fixed window's WM_GETMINMAXINFO track reads KCLI_W/KCLI_H,
        // which guiApplyDpi() just re-derived; if the suggested rect were
        // applied first, the clamp would pin the OLD scale's pixels. The
        // DWM's suggested rect is computed for the NEW dpi, so the two
        // agree by construction and the resize is a no-op clamp.
        g_dpi96 = (UINT)HIWORD(wp);
        guiApplyDpi();
        const RECT* sug = (const RECT*)lp;
        SetWindowPos(w, nullptr, sug->left, sug->top,
                     sug->right - sug->left, sug->bottom - sug->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        guiMakeFonts();
        guiStripGpuRelease();
        tsRelayoutChildren();
        RedrawWindow(w, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        return 0; }
    // ---- v7.8.0: NO NC OVERRIDES AT ALL ---------------------------------
    // The plain frame needs none of it: no WM_NCCALCSIZE insets (the
    // system computes the real frame), no WM_NCHITTEST bands (the caption,
    // the buttons and the corners answer DefWindowProc), no WM_NCACTIVATE
    // dance (the DWM re-renders its own active/inactive titlebar), no band
    // mouse routing (the buttons are the real native ones). Every handler
    // below the custom chrome served is retired.
    // v7.5.3c: WM_WINDOWPOSCHANGING (the size lock's second belt -- it
    // pinned every sizing pass to the designed client size + insets) stays
    // retired: v9.0.1's fixed style + the WM_GETMINMAXINFO min==max track
    // (the lock's third belt, back) refuse every user resize at the source,
    // and WM_DPICHANGED is the only size-changing path left -- it must NOT
    // be pinned (it carries the new scale's own frame).
    case WM_SYSCOMMAND: {
        // v7.6.12: the built-in SC_ values ride DefWindowProc now -- the
        // native caption buttons, Win+arrows and SC_CLOSE are the system's
        // own (SC_CLOSE lands in WM_CLOSE: hide to tray, engine keeps
        // running). IDM_TRAY_EXIT from the appended system-menu item is
        // the real quit; the custom menu id is compared against the FULL
        // wParam (the 0xFFF0 mask is only for the built-in SC_ values).
        if ((int)wp == IDM_TRAY_EXIT) {
            trayRemove();
            if (g_engState.load() != 0) guiStopEngine();
            guiCaptureWindowPos(w);
            DestroyWindow(w);
            return 0;
        }
        break; }
    case WM_DISPLAYCHANGE:
        // v7.1.20: a monitor went away / the resolution dropped -- pull the
        // window back into a work area so the bar stays reachable.
        guiClampToWorkArea(w);
        break;
    case WM_ENDSESSION:
        // v7.1.20: logoff/shutdown -- remember where the window was and give
        // the engine a chance to release its devices cleanly (the threads
        // watch g_run at every buffer switch; no blocking here, Windows
        // allows only seconds). v8.4.21: the tray icon goes WITH the
        // session -- logoff kills the process without WM_DESTROY, and
        // every such session left a stale icon behind (the field's tray
        // full of dead twinspeak icons).
        if (wp) {
            trayRemove();
            guiCaptureWindowPos(w);
            if (g_engState.load() != 0) { g_engState.store(3); g_run.store(false); }
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        // v7.5.1 THE MINIMIZE FREEZE: while iconic the paint body is
        // SKIPPED -- BeginPaint/EndPaint still run so the update region
        // validates (no WM_PAINT storm when the animation ends), but
        // nothing blits.
        if (!IsIconic(w)) {
        // v7.0.9 THE WATERMARK-FLICKER FIX: the frame painted straight to the
        // screen behind an erase pass -- RDW_ERASE wiped the client blank
        // (watermark gone), GDI+ rebuilt it, and DWM sampled the blank strip
        // on every tab click / theme press. The full face is rendered into
        // the buffer and lands as ONE blit; no intermediate state exists.
        // v7.6.12: no bar re-land anymore -- the native caption owns its
        // own pixels, the client is all ours.
        RECT crc; GetClientRect(w, &crc);
        const int cw = crc.right, ch = crc.bottom;
        if (guiFrameBufEnsure(cw, ch)) {
            guiPaintFrame(g_frmDc, cw, ch);
            // v7.6.13 THE FIRST-FRAME RECEIPT: once, the log pane gets the
            // rendered buffer's own center pixel next to the theme color.
            // A future "black window" report reads straight from it: buffer
            // black + theme colored = the render failed; buffer colored +
            // screen black = the present (the DWM side) lagged -- and the
            // erase belt above makes even that state theme-colored.
            static bool s_firstFrameLogged = false;
            if (!s_firstFrameLogged) {
                s_firstFrameLogged = true;
                const COLORREF px = GetPixel(g_frmDc, cw / 2, ch / 2);
                tlog("[twinspeak] gui           : first buffered frame -- center RGB %02x%02x%02x, theme bg RGB %02x%02x%02x\n",
                     GetRValue(px), GetGValue(px), GetBValue(px),
                     GetRValue(guic::cBg), GetGValue(guic::cBg), GetBValue(guic::cBg));
            }
            // v7.8.0: no viewport shift exists anymore (the paint fills
            // plain client space), so no origin reset is needed before the
            // blit -- the buffer's row y IS the client's row y.
            BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top,
                   ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
                   g_frmDc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
        } else {
            guiPaintFrame(dc, cw, ch);   // no buffer: draw straight (old path)
        }
        }   // v7.5.1: the not-iconic paint body
        EndPaint(w, &ps);
        return 0; }
    case WM_ERASEBKGND: {
        // The class brush went stale after the first applyTheme (deleted +
        // recreated) -- that is why erase is answered here, not by the class.
        // v7.0.9: it did NOTHING: the buffered WM_PAINT covered every pixel,
        // and a fill here would only hand DWM a blank intermediate frame
        // (the watermark flicker).
        // v7.6.13 THE NEVER-BLACK BELT: the field's v7.6.12 report ("I just
        // see a black window") makes the no-erase contract too dangerous to
        // keep -- with the class brush nullptr, any repaint cycle whose
        // buffered blit fails or never runs leaves the client's bytes
        // UNDEFINED and the DWM composites the surface's birth color: black.
        // The erase now fills the update region with the THEME BACKGROUND
        // itself. An intermediate frame can only ever be the theme's own
        // flat color -- the exact first fill the buffered paint lays anyway
        // -- so v7.0.9's blank intermediate no longer exists (nothing to
        // flicker) and an unpainted client is structurally impossible.
        HDC edc = (HDC)wp;
        RECT er;
        if (edc && GetClipBox(edc, &er) != ERROR) {
            HBRUSH br = g_brBg;
            if (!br) br = CreateSolidBrush(guic::cBg);
            FillRect(edc, &er, br);
            if (br != g_brBg) DeleteObject(br);
        }
        return 1; }
    case WM_CTLCOLORBTN: {
        // v7.5.2 THE ERASE IS NOTHING (the tab-switch/deactivate flicker).
        // The field: "the 'start engine', 'apply+restart', 'save ini',
        // '120 bpm tick test', or the theme button flicker on either tab
        // menu select or deactivate." Both events sweep every button with
        // a full repaint -- guiShowPage's RDW_ALLCHILDREN | RDW_UPDATENOW,
        // WM_ACTIVATE(WA_INACTIVE)'s RDW_FRAME | RDW_INVALIDATE |
        // RDW_UPDATENOW -- and each button repaint was TWO screen writes:
        // the BUTTON CONTROL erased its whole rect with the WM_CTLCOLORBTN
        // brush, THEN WM_DRAWITEM blitted the buffered face. The DWM can
        // compose the first alone: one compose of bare background -- no
        // border, no label, no fill -- per button, per tab click, per
        // unfocus. v7.2.15 matched the erase brush to the face's own
        // background, which hid the seam for the TRANSPARENT faces but
        // never restored the border+text the erase lacks (and never
        // covered the filled START accent or the ON pills). THE CONTRACT
        // IS NOW ONE WRITE: the erase answers NULL_BRUSH -- the control's
        // erase pass paints NOTHING, the previous bytes stand untouched --
        // and the buffered face (its own background fill included, the
        // corners AA'd inside the buffer per v7.0.6's spare column) lands
        // as the ONLY write. No intermediate frame exists to compose. The
        // v6.6.7 white-ghost worry dies with the erase itself: nothing at
        // all can sit under the AA -- not white, not a mismatched dark;
        // all GDI+ happens in the buffer, never on the item DC.
        return (LRESULT)GetStockObject(NULL_BRUSH); }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        const int id = GetDlgCtrlID((HWND)lp);
        // v9.1.5: the pane's ES_READONLY branch is retired with the pane.
        SetBkMode(dc, TRANSPARENT);
        if (id == IDC_STATUS) { SetTextColor(dc, guic::cAccent); return (LRESULT)g_brBg; }
        if (id == IDC_LBL_FREQ || id == IDC_LBL_GAIN || id == IDC_LBL_Q) {
            SetTextColor(dc, guic::cAccent);
            return (LRESULT)g_brPanel;
        }
        if (id >= 600 && id <= 611) {           // section headers
            SetTextColor(dc, guic::cText);
            return (LRESULT)g_brPanel;
        }
        SetTextColor(dc, guic::cDim);
        return (LRESULT)g_brPanel; }
    case WM_CTLCOLOREDIT: {
        // v6.6.3 SCROLL-GHOST FIX: a multiline EDIT scrolls by blitting old
        // rows and repainting only the exposed line(s); with TRANSPARENT the
        // new glyphs draw over the blit's leftovers and old text bleeds
        // through. OPAQUE + a matching bk color erases beneath every row.
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        // v9.1.5: the pane's branch is retired with the pane.
        SetBkColor(dc, guic::cPanel2);
        SetTextColor(dc, guic::cText);
        return (LRESULT)g_brPanel2; }
    case WM_CTLCOLORLISTBOX: {
        // same reasoning as WM_CTLCOLOREDIT: dropdowns scroll too
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, guic::cPanel2);
        SetTextColor(dc, guic::cText);
        return (LRESULT)g_brPanel2; }
    case WM_DRAWITEM: {
        // v6.6.5: the whole button face is GDI+ AA; the item rect is erased
        // with the surface color first (the white-corner fix). v7.0.0:
        // resting faces are TRANSPARENT -- border + text only; fills remain
        // for pressed feedback and state.
        const DRAWITEMSTRUCT* d = (const DRAWITEMSTRUCT*)lp;
        const RECT rc = d->rcItem;
        const int id = (int)d->CtlID;
        // v7.0.6 THE 1PX CLIP FIX: the button paints into the shared buffer
        // (spare column/row, see guiBtnBufEnsure) and lands as ONE blit; no
        // buffer -> the item DC and the old clipped look.
        const int bw = rc.right - rc.left, bh = rc.bottom - rc.top;
        HDC dc = guiBtnBufEnsure(bw, bh);
        if (!dc) dc = d->hDC;
        char txt[128];
        GetWindowTextA(d->hwndItem, txt, sizeof(txt));
        const bool pressed = (d->itemState & ODS_SELECTED) != 0;
        // v7.0.0: the bottom-bar set is EXPLICIT -- a range test once
        // swallowed IDC_REFRESH and erased it with the wrong surface.
        // v7.0.4: the tab BUTTONs are retired; their ids remain here only as
        // dead-code insurance.
        const bool onPage = !((id >= IDC_TAB0 && id <= IDC_TAB0 + 2) ||
                              id == IDC_START  || id == IDC_APPLY ||
                              id == IDC_SAVE   || id == IDC_TICK  ||
                              id == IDC_THEME  || id == IDC_SAVLOG);
        // v6.6.7: erase FIRST in PLAIN GDI -- a GDI+ fill let the square
        // corners blend against the white WM_CTLCOLORBTN pass underneath,
        // leaving bright ghost arcs on every rounded corner.
        FillRect(dc, &rc, onPage ? g_brPanel : g_brBg);
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        const Gdiplus::Rect grc(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        if (guiIsToggle(id)) {
            // v7.1.15 THE PILL CONTRAST FIX: the ON face is the theme's
            // ACCENT with the on-text color (white on every theme) -- the
            // old dark cAccentDk fill + cAccent text read as one muddy
            // blob on the dark themes. OFF stays the transparent face:
            // border + full text color.
            const bool on = g_tog[id];
            Gdiplus::GraphicsPath* p = guiRoundPath(grc, 10);
            Gdiplus::Pen        pb(GCol(on ? guic::cAccent : guic::cLine), 1.0f);
            if (on) {
                Gdiplus::SolidBrush fb(GCol(pressed ? guic::cAccentDk : guic::cAccent));
                g.FillPath(&fb, p);
            }
            g.DrawPath(&pb, p);
            delete p;
            guiAAString(g, dc, rc, on ? "ON" : "OFF", on ? guic::cOnText : guic::cText,
                        g_fUIb, 0);
            if (d->itemState & ODS_FOCUS) {   // v7.1.4: the keyboard focus cue
                Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
                fp.SetDashStyle(Gdiplus::DashStyleDash);
                g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
            }
            if (dc != d->hDC)
                BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
            return TRUE;
        }
        if (id == IDC_START) {
            const int st = g_engState.load();
            Gdiplus::GraphicsPath* p = guiRoundPath(grc, 8);
            if (st == 0) {
                Gdiplus::SolidBrush fb(GCol(pressed ? guic::cAccentDk : guic::cAccent));
                Gdiplus::Pen        pb(GCol(guic::cAccent), 1.0f);
                g.FillPath(&fb, p);
                g.DrawPath(&pb, p);
                delete p;
                guiAAString(g, dc, rc, "START ENGINE", guic::cOnText, g_fUIb, 0);
            } else if (st == 2) {
                // v7.0.0 polish: transparent face -- the red border speaks.
                Gdiplus::Pen        pb(GCol(guic::cStop), 1.0f);
                g.DrawPath(&pb, p);
                delete p;
                guiAAString(g, dc, rc, "STOP ENGINE", guic::cStop, g_fUIb, 0);
            } else {
                Gdiplus::Pen        pb(GCol(guic::cLine), 1.0f);
                g.DrawPath(&pb, p);
                delete p;
                // v6.6.9: the transient says what the CLICK does -- starting
                // the engine is already stoppable, so the label reads STOP.
                guiAAString(g, dc, rc, st == 1 ? "STOP" : "STOPPING...", guic::cDim,
                            g_fUIb, 0);
            }
            if (d->itemState & ODS_FOCUS) {   // v7.1.4: the keyboard focus cue
                Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
                fp.SetDashStyle(Gdiplus::DashStyleDash);
                g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
            }
            if (dc != d->hDC)
                BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
            return TRUE;
        }
        bool accentBtn = false;
        for (int i = 0; i < 5; ++i)
            if (id == IDC_SLOT1 + i) accentBtn = (g_eqSel == i);
        // v7.0.0 polish: resting faces are TRANSPARENT -- border + text over
        // the erased surface. Fills survive only where they mean something:
        // the pressed feedback (cPanelHi) and the active EQ preset (cPanel2
        // under the 2 px accent ring).
        // v7.1.0 THE RING SHAVE: the active preset's 2 px ring rode the
        // inset-1 path, so its outer half ran past the item edge and the
        // control clipped it -- a flat shaved spot on all four edges (the
        // "selectors still clip" report; v7.0.6's fix covered 1 px strokes
        // only). The ring now draws on its own inset-2 path: the stroke
        // spans 1..3 px inside the face, its AA tail fully owned.
        Gdiplus::GraphicsPath* p = guiRoundPathInset(grc, accentBtn ? 11 : 6,
                                                     accentBtn ? 2 : 1);
        if (pressed || accentBtn) {
            Gdiplus::SolidBrush fb(GCol(pressed ? guic::cPanelHi : guic::cPanel2));
            g.FillPath(&fb, p);
        }
        Gdiplus::Pen        pb(GCol(accentBtn ? guic::cAccent :
                                    (pressed ? guic::cPanelHi : guic::cLine)),
                               accentBtn ? 2.0f : 1.0f);
        g.DrawPath(&pb, p);
        delete p;
        guiAAString(g, dc, rc, txt, accentBtn ? guic::cAccent : guic::cText, g_fUIb, 0);
        if (d->itemState & ODS_FOCUS) {   // v7.1.4: the keyboard focus cue
            Gdiplus::Pen fp(GCol(guic::cAccent), 1.0f);
            fp.SetDashStyle(Gdiplus::DashStyleDash);
            g.DrawRectangle(&fp, Gdiplus::Rect(2, 2, bw - 4, bh - 4));
        }
        if (dc != d->hDC)
            BitBlt(d->hDC, rc.left, rc.top, bw, bh, dc, 0, 0, SRCCOPY);
        return TRUE; }
    case WM_COMMAND: {
        const int id = LOWORD(wp), code = HIWORD(wp);
        if (code != BN_CLICKED) break;
        if (guiIsToggle(id)) {
            g_tog[id] = !g_tog[id];
            guiRepaint(w, id);          // v6.6.1: the pill repaints itself
            if (id == IDC_TGL_STARTUP) {         // v6.6.6: the pill IS the Run key
                startupSet(g_tog[id]);
                guiSetStatus(w, g_tog[id]
                    ? "startup: twinspeak will run at sign-in (hidden in the tray)"
                    : "startup entry removed");
            }
            return 0;
        }
        if (id >= IDC_TAB0 && id <= IDC_TAB0 + 2) { guiShowPage(w, id - IDC_TAB0); return 0; }
        switch (id) {
            case IDM_TRAY_OPEN:                 // v6.6.1 tray menu
                guiRestoreWindow();
                return 0;
            case IDM_TRAY_START:
                if (g_engState.load() == 0) guiStartEngine(w); else guiStopEngine();
                return 0;
            case IDM_TRAY_AUTORUN: {
                const bool on = !startupEnabled();
                startupSet(on);
                g_tog[IDC_TGL_STARTUP] = on;     // v6.6.6: keep the pill in sync
                guiRepaint(w, IDC_TGL_STARTUP);
                guiSetStatus(w, on
                    ? "startup: twinspeak will run at sign-in (hidden in the tray)"
                    : "startup entry removed");
                return 0; }
            case IDM_TRAY_EXIT:
                trayRemove();
                if (g_engState.load() != 0) guiStopEngine();
                guiCaptureWindowPos(w);          // v7.1.20: remember the last spot
                DestroyWindow(w);
                return 0;
            case IDC_START:
                if (g_engState.load() == 0) guiStartEngine(w); else guiStopEngine();
                return 0;
            case IDC_SAVE: {
                cfgFromControls(w); cfgSanitize();
                guiSetStatus(w, guiSaveIni() ? "ini saved" : "ini save FAILED");
                return 0; }
            case IDC_SAVLOG: {                 // v9.1.5: the diagnosis log -> a generic save-file dialog
                char path[MAX_PATH];
                {
                    const size_t ds = g_guiIniPath.find_last_of("\\/");
                    snprintf(path, MAX_PATH, "%s\\twinspeak-diagnosis.log",
                             ds == std::string::npos ? "." : g_guiIniPath.substr(0, ds).c_str());
                }
                OPENFILENAMEA of;
                memset(&of, 0, sizeof(of));
                of.lStructSize = sizeof(of);
                of.hwndOwner   = w;
                of.lpstrFilter = "Log files (*.log)\0*.log\0All files (*.*)\0*.*\0";
                of.lpstrFile   = path;
                of.nMaxFile    = MAX_PATH;
                of.lpstrDefExt = "log";
                of.lpstrTitle  = "Download log for diagnosis";
                of.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
                if (GetSaveFileNameA(&of)) {
                    // the ring IS the log -- snapshot it under its lock and
                    // write CRLF-normalized under a small header
                    EnterCriticalSection(&g_logCS);
                    const std::string snap = g_logRing;
                    std::string hl = g_lastHealth;
                    LeaveCriticalSection(&g_logCS);
                    for (size_t i = 0; i < hl.size(); ++i)
                        if (hl[i] == '\n') hl[i] = ' ';
                    SYSTEMTIME st;
                    GetLocalTime(&st);
                    bool ok = false;
                    FILE* f = fopen(path, "w");
                    if (f) {
                        fprintf(f, "; twinspeak %s diagnosis log -- %04u-%02u-%02u %02u:%02u:%02u\r\n",
                                TWS_VERSION, (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
                                (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
                        fprintf(f, "; last health line: %s\r\n", hl.c_str());
                        for (size_t i = 0; i < snap.size(); ++i) {
                            if (snap[i] == '\r') continue;
                            if (snap[i] == '\n') fputs("\r\n", f);
                            else fputc(snap[i], f);
                        }
                        fclose(f);
                        ok = true;
                    }
                    guiSetStatus(w, ok ? "diagnosis log saved" : "diagnosis log save FAILED");
                }
                return 0; }
            case IDC_TICK: {                   // v9.5.9: the 120 bpm tick -- an EXTERNAL 8ch WAV.
                if (g_engState.load() == 0) {
                    guiSetStatus(w, "tick test: start the engine first");
                    return 0;
                }
                // The path sits beside the INI (the same dir the engine's
                // own files live in). If the WAV already exists it is
                // OPENED, not regenerated (field-directed: "When the tick
                // test has already been generated, just open it"); if it
                // does not, it is generated once and opened. ShellExecuteA
                // hands it to the associated player -- one graph, one
                // shared-mode mixer, the SAME latency class on every
                // device in it. No STOP state anymore: the player owns
                // playback (close it there); the button is a pure PLAY.
                char iniDir[MAX_PATH];
                {
                    const size_t ds = g_guiIniPath.find_last_of("\\/");
                    snprintf(iniDir, MAX_PATH, "%s",
                             ds == std::string::npos ? "." : g_guiIniPath.substr(0, ds).c_str());
                }
                const std::string wav = tickWavPath(iniDir);
                if (GetFileAttributesA(wav.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    if (!tickWavWrite(wav)) {
                        guiSetStatus(w, "tick test: cannot write twinspeak-tick-0db.wav");
                        tlog("[twinspeak] tick test  : CANNOT write \"%s\" -- not opened\n",
                             wav.c_str());
                        return 0;
                    }
                    tlog("[twinspeak] tick test  : generated \"%s\" (48 kHz, 8ch, 16-bit PCM,\n"
                         "                            120 bpm, 8 beats, FL/FR/FC/LFE, 0 dBFS peak 1.0) -- opening\n",
                         wav.c_str());
                } else {
                    tlog("[twinspeak] tick test  : \"%s\" already generated -- opening\n",
                         wav.c_str());
                }
                ShellExecuteA(w, "open", wav.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                guiSetStatus(w, "tick test: 8ch WAV opened -- one graph, consistent latency");
                return 0; }
            case IDC_THEME: {                  // v7.0.0: cycle the eleven themes
                applyTheme(g_theme + 1);
                // v7.0.4: the theme persists across sessions -- save it (and
                // everything currently on the controls, exactly like SAVE INI
                // would) the moment it changes; no restart, no leak.
                cfgFromControls(w); cfgSanitize();   // same save model as SAVE INI
                const bool thOk = guiSaveIni();
                guiSetStatus(w, thOk ?
                    (std::string("theme saved: ") + kThemes[g_theme].name).c_str()
                    : kThemes[g_theme].name);
                return 0; }
            case IDC_APPLY: {
                const bool wasRunning = g_engState.load() != 0;
                cfgFromControls(w); cfgSanitize();
                const bool ok = guiSaveIni();
                if (wasRunning) {
                    // v7.1.20: the restart CHAINS off WM_APP+2 (the engine
                    // thread's farewell) -- no frozen window between the two
                    // halves, and the new engine only starts on the old one's
                    // corpse.
                    g_applyRestart = true;
                    guiStopEngine();
                    guiSetStatus(w, ok
                        ? "saved -- restarting the engine..."
                        : "save FAILED -- restarting with the previous ini");
                } else {
                    guiSetStatus(w, ok ? "saved -- START to apply" : "ini save FAILED");
                }
                return 0; }
            case IDC_REFRESH:   guiFillCombos(w);     return 0;
            case IDC_EQSAVE: {                   // v7.1.9: save the ARMED slot
                if (g_eqSel >= 0 && g_eqSel < 5) guiSaveSlot(w, g_eqSel);
                else guiSetStatus(w,
                     "no slot armed -- click a slot first, then SAVE TO SLOT");
                return 0; }
            case IDC_SLOT1: case IDC_SLOT2: case IDC_SLOT3:
            case IDC_SLOT4: case IDC_SLOT5:           // v7.1.8: apply the slot
                guiApplySlot(w, id - IDC_SLOT1);      return 0;
        }
        break; }
    case WM_HSCROLL: {
        const int id = GetDlgCtrlID((HWND)lp);
        if (id == IDC_SLD_FREQ || id == IDC_SLD_GAIN || id == IDC_SLD_Q) {
            guiUpdateEqLabels(w);                  // v7.1.10: the selected slot STAYS
            guiRepaintSlots(w);                    // selected while you tweak -- it is
        }                                          // the SAVE TO SLOT target
        return 0; }
    case WM_CONTEXTMENU: {
        // v7.1.8: right-click an EQ save slot = SAVE the current sliders +
        // the EQ pill into it (left-click applies). wParam names the child
        // the click landed on; anything else falls through to DefWindowProc.
        const int id = GetDlgCtrlID((HWND)wp);
        if (id >= IDC_SLOT1 && id <= IDC_SLOT5) {
            guiSaveSlot(w, id - IDC_SLOT1);
            return 0;
        }
        break; }
    case WM_GETMINMAXINFO: {
        // v9.0.1: THE SIZE LOCK RETURNS (field-directed: "make the window
        // unresizable"). v7.5.3c stood the min==max track down for the resize
        // test; the test is over and the lock is back, pinned to the designed
        // client size at the CURRENT scale (g_dpi96 re-derives in
        // WM_DPICHANGED, which resizes the window itself before any tracking
        // can see the stale scale). With WS_THICKFRAME/WS_MAXIMIZEBOX off the
        // style already refuses every user resize; this is the belt under
        // that suspend: drag-the-caption tricks, Alt+Enter-ish shell paths,
        // anything else that would try to size the window to something else.
        // The hidden tray surrogate (WS_OVERLAPPED, no caption) is EXEMPT --
        // it must stay 0x0, and the create-time WM_GETMINMAXINFO it also
        // receives would otherwise clamp it up to the panel's full size.
        if (!(GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION)) break;
        RECT rc = { 0, 0, KCLI_W, KCLI_H };
        AdjustWindowRectEx(&rc, (DWORD)GetWindowLongPtrW(w, GWL_STYLE), FALSE, 0);
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMaxTrackSize.x = mmi->ptMinTrackSize.x = rc.right - rc.left;
        mmi->ptMaxTrackSize.y = mmi->ptMinTrackSize.y = rc.bottom - rc.top;
        return 0; }
    case WM_TIMER: {
        // v7.4.10: the second activation -- the unfocus + refocus replay
        // (tsReplayActivation above), armed two ticks (~500 ms) after the
        // first show, spent here once. Only fires while the panel owns
        // the foreground; the guard inside skips everything otherwise.
        // v7.4.11: the forced arm (show-from-hidden) takes the foreground
        // first instead of skipping -- see tsReplayActivation.
        if (g_tbCycle > 0 && --g_tbCycle == 0) {
            tsReplayActivation(w, g_tbForce);
            g_tbForce = false;
        }
        // v7.4.9: the taskbar nag -- the name-change re-announce budget set
        // by tsEnsureTaskbarButton, spent one per tick while the panel is
        // visible (covers the sign-in race: a taskbar that was still
        // starting at the first show hears the re-announce the moment it
        // listens). Announce-only: no focus stealing, no style churn.
        if (g_tbNag > 0) {
            --g_tbNag;
            if (IsWindowVisible(w)) tsAnnounceToTaskbar(w);
        }
        // v7.2.15: the wp == 4 fade-tracking tick is RETIRED -- the train is
        // the presenter thread now (see the old sheet notes), because
        // WM_TIMER ticks starved behind queue traffic and froze the DWM's
        // presentation-time sheet blend mid-fade. Timer 4 no longer exists
        // (v7.7.5 re-enlisted it for the caption glow; v7.8.0 retired it
        // again with the custom buttons).
        // v7.1.20: timer 3 = the tray-icon retry (a failed NIM_ADD at sign-in
        // re-tries every 2 s until the shell accepts it).
        if (wp == 3) {
            if (!g_trayVisible) trayAdd();
            if (g_trayVisible) KillTimer(w, 3);
            return 0;
        }
        // v7.0.3: timer 2 drives the tab fade-in; ONLY the strip repaints
        // each tick. When the run completes the timer kills itself and lands
        // one final full-strength pass -- no fractional-alpha frame remains.
        if (wp == 2) {
            HWND ts = GetDlgItem(w, IDC_TABSTRIP);
            if (g_tabAnimStart &&
                GetTickCount64() - g_tabAnimStart < (ULONGLONG)KTAB_FADE_MS) {
                if (ts) InvalidateRect(ts, nullptr, FALSE);
            } else {
                KillTimer(w, 2);
                if (g_fadePeriod) { timeEndPeriod(1); g_fadePeriod = false; }  // v7.0.5
                g_tabAnimStart = 0;
                if (ts) InvalidateRect(ts, nullptr, TRUE);
            }
            return 0;
        }
        // v9.5.9: the tick auto-stop is RETIRED -- the external WAV's
        // player owns start AND end now; there is no in-engine run to
        // stop, no button label to restore, no stale endMs to clear.
        // v7.1.20: the async stop's backup reap -- if WM_APP+2's bounded wait
        // expired (hidden window, timer asleep), the next tick closes the
        // handle. The thread itself already set state 0.
        if (g_engThread && WaitForSingleObject(g_engThread, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_engThread);
            g_engThread = nullptr;
            guiRepaint(w, IDC_START);
        }
        static const char* stName[4] = { "engine stopped", "engine started",
                                         "engine RUNNING", "engine stopping..." };
        // v7.0.0: "engine starting..." renamed "engine started" -- the label
        // says the start process has finished, not that it is grinding.
        std::string s = stName[g_engState.load()];
        if (g_engState.load() == 0 && g_engRC.load() != 0) {
            char eb[32];
            snprintf(eb, sizeof(eb), " (exit code %d)", g_engRC.load());
            s += eb;
        }
        // v7.2.12: read the health line under the same lock the engine
        // thread writes it with (guiLogSink) -- no torn std::string reads.
        EnterCriticalSection(&g_logCS);
        const std::string health = g_lastHealth;
        LeaveCriticalSection(&g_logCS);
        // v9.0.2: THE THREE-LINE STATUS BAR. The health line stays ONE line
        // in storage (the sink's "raw1 " contract is untouched); HERE it
        // splits on its own " | " separators into rows 2-3, four fields
        // each (buffers/clocks then faults) -- the old single row appended
        // all ten fields and clipped past ~106 mono chars.
        if (!health.empty()) {
            std::string r2, r3;
            size_t pos = 0;
            int fi = 0;
            while (pos <= health.size() && fi < 8) {
                size_t sep = health.find(" | ", pos);
                const size_t end = (sep == std::string::npos) ? health.size() : sep;
                const std::string fld = health.substr(pos, end - pos);
                if (fi < 4) { if (fi) r2 += " | "; r2 += fld; }
                else        { if (fi > 4) r3 += " | "; r3 += fld; }
                ++fi;
                if (sep == std::string::npos) break;
                pos = sep + 3;
            }
            s += "\n"; s += r2;
            s += "\n"; s += r3;
        }
        // v7.0.7: WM_SETTEXT repaints a STATIC even when the text is
        // identical -- 4 idle repaints a second for nothing. Set only on
        // change; the task-manager CPU line stays at the engine's floor.
        static std::string s_lastStatus;
        if (s != s_lastStatus && !anySliderDragging()) {   // v7.1.5: no paint storm mid-drag
            s_lastStatus = s;
            guiSetStatus(w, s.c_str());
        }
        return 0; }
    case WM_APP + 2: {                                 // engine thread ended
        // v7.1.20: reap the thread NOW -- the poster is microseconds from
        // exiting, so the bounded wait almost never actually waits (and a
        // leftover handle is closed by the timer's reap instead).
        if (g_engThread) {
            if (WaitForSingleObject(g_engThread, 250) == WAIT_OBJECT_0) {
                CloseHandle(g_engThread);
                g_engThread = nullptr;
            }
        }
        guiRepaint(w, IDC_START);                      // v6.6.1
        // v7.1.20: the chained APPLY+RESTART -- the restart fires only after
        // the old engine is truly gone, with no UI-thread freeze anywhere.
        if (g_applyRestart) {
            g_applyRestart = false;
            if (g_hwnd && IsWindow(g_hwnd)) guiStartEngine(g_hwnd);
        }
        return 0; }
    case WM_APP + 3: {                                 // v6.6.1: tray icon events
        // v7.1.20: version-0 notifications deliver WM_RBUTTONUP (never
        // WM_CONTEXTMENU -- that lParam only exists with
        // NOTIFYICON_VERSION_4), so the dead check is gone. A single
        // left-click opens (as the balloon now says).
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
            guiRestoreWindow();
        } else if (lp == WM_RBUTTONUP) {
            // SetForegroundWindow before TrackPopupMenu + the WM_NULL after:
            // without them the menu refuses to dismiss when the user clicks
            // elsewhere.
            SetForegroundWindow(g_hwnd);
            HMENU m = CreatePopupMenu();
            AppendMenuA(m, MF_STRING, IDM_TRAY_OPEN, "Open twinspeak");
            AppendMenuA(m, MF_STRING, IDM_TRAY_START,
                        g_engState.load() == 0 ? "Start engine" : "Stop engine");
            AppendMenuA(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuA(m, MF_STRING | (startupEnabled() ? MF_CHECKED : MF_UNCHECKED),
                        IDM_TRAY_AUTORUN, "Run at Windows startup");
            AppendMenuA(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuA(m, MF_STRING, IDM_TRAY_EXIT,
                        g_engState.load() != 0 ? "Exit (stops the engine)" : "Exit");
            POINT p; GetCursorPos(&p);
            TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, g_hwnd, nullptr);
            DestroyMenu(m);
            PostMessageA(g_hwnd, WM_NULL, 0, 0);
        }
        return 0; }
    case WM_APP + 4:                                   // v6.6.1: second instance
        // v7.1.5 boot-pop guard (belt to the duplicate-side braces): a hidden
        // startup instance inside the logon window ignores "come up" -- the
        // sender is boot machinery that slipped past every other gate. A user
        // double-click outside the logon window (or after ever opening the
        // window) still comes up, as always.
        if (g_startTray && !g_userShown && withinLogonWindow(kBootWindowMs))
            return 0;
        guiRestoreWindow();                            // says "come up"
        return 0;
    case WM_APP + 5: {                                 // v7.1.5: boot yield
        // A --tray duplicate lost the mutex race to a PLAIN launch (Windows'
        // app-restart / a Startup-folder shortcut won the race and showed its
        // window). The --tray launch is BY DEFINITION the startup path: hand
        // the plain twin its true role -- go hidden, own the tray icon, run
        // the startup engine. Never touches a window the user opened.
        if (!g_userShown) {
            if (g_cfg.startupEngine && g_engState.load() == 0)
                guiStartEngine(w);
            trayAdd();
            ShowWindow(w, SW_HIDE);
        }
        return 0; }
    case WM_APP + 6: {                                 // v7.2.1: --exit clean stop
        // `twinspeak.exe --exit` (and the duplicate box's advice) asks the
        // running instance to quit the way the tray Exit does: icon removed
        // (g_nid remembers the true owner -- panel or surrogate), engine
        // stopped, position captured, WM_DESTROY ends the loop. Reaching
        // here from an elevated caller works because tsAllowUiMessages
        // opened WM_APP+6 on every window of this class. DestroyWindow
        // targets the real panel (or the surrogate when no panel was ever
        // built); whichever window received the message dies with it.
        trayRemove();
        if (g_engState.load() != 0) guiStopEngine();
        guiCaptureWindowPos(g_hwnd);
        DestroyWindow(g_hwnd ? g_hwnd : w);
        return 0; }
    case WM_CLOSE:
        // v6.6.1: closing hides to the tray -- the engine keeps running.
        // Real exit lives in the tray menu (Exit) and the system menu's
        // "Exit twinspeak" (v7.1.20).
        // v7.1.20: capture the position for the ini, and let the 250 ms
        // tick sleep while hidden (it returns in guiRestoreWindow). The
        // hidden tray surrogate ignores WM_CLOSE entirely (taskkill
        // broadcasts reach it too).
        // v7.5.0: the hide itself is guiHideToTray -- one shared SILENT
        // gesture for every tray path.
        // v7.5.1 (field): the balloon NEVER SHOWED, two reasons, both gone.
        // First, the order: the v7.2.12 dispatch fired the NIF_INFO modify
        // and THEN hid the window inside the same message -- a notification
        // racing its owner window's vanish, which the shell is free to
        // drop. The confirmation now lands AFTER guiHideToTray returns:
        // icon up, window settled hidden, then one NIM_MODIFY against the
        // icon (the balloon belongs to the icon, not the window).
        // Second, the cap: "the first three closes per session" ate every
        // close after the third and read as broken. The one-liner the
        // field chose ("TwinSpeak is now in system tray.") says exactly
        // where the window went and nothing more -- it can fire on every
        // close without nagging. The old two-line "Still running -- the
        // engine stays up..." text and the g_closeHints counter are gone.
        // An API-driven hide stays silent: this answer belongs to a USER's
        // close, never a programmatic one.
        if (w == g_trayWnd) return 0;
        guiHideToTray(w);
        trayBalloon("TwinSpeak is now in system tray.");
        return 0;
    case WM_DESTROY:
        trayRemove();
        PostQuitMessage(0);
        return 0;
    }
    // v7.1.26: DefWindowProcW, not DefWindowProcA -- the class is Unicode,
    // and the A default proc put every shell title read through an A/W
    // round trip (an ANSI read of the UTF-16 title returns "T" and stops).
    return DefWindowProcW(w, msg, wp, lp);
}

// ---- entry ------------------------------------------------------------------
// v6.6.1: startTray -- --tray launches the window already hidden in the tray
// (the "Run at Windows startup" entry uses it).
static int guiMain(const std::string& iniPath, bool startTray) {
    g_guiIniPath = iniPath;
    g_startTray  = startTray;
    g_logSink = guiLogSink;                            // everything logs to the pane now
    // v7.1.20: the exe is GUI-subsystem now (no loader console flash) -- if
    // we were started from a terminal, detach politely; there is nothing to
    // free otherwise.
    FreeConsole();
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    HANDLE mutex = CreateMutexA(nullptr, TRUE, "Local\\twinspeak.instance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        // v7.1.5 THE BOOT POP: a duplicate --tray launch is the STARTUP path
        // -- it must never force the window up. The field log: the Run key
        // starts twinspeak hidden at sign-in, then Windows' startup machinery
        // re-runs the exe once the taskbar is up; the duplicate landed HERE,
        // signaled WM_APP+4 and the hidden window popped open. A --tray
        // duplicate now exits silently -- but if the winner shows a window
        // nobody asked for (a plain boot twin beat us to the mutex), hand it
        // the boot yield first: WM_APP+5 hides it, owns the tray icon and
        // runs the startup engine. Then exit silently.
        if (startTray) {
            for (int i = 0; i < 20; ++i) {
                if (HWND other = FindWindowA("twinspeak.control", nullptr)) {
                    if (IsWindowVisible(other)) {
                        DWORD_PTR res = 0;
                        SendMessageTimeoutA(other, WM_APP + 5, 0, 0,
                                            SMTO_ABORTIFHUNG, 4000, &res);
                    }
                    break;
                }
                Sleep(50);
            }
            CloseHandle(mutex);
            return 0;
        }
        // v7.1.5 boot pop, round two: a PLAIN duplicate can be boot machinery
        // too (Windows' app-restart, a Startup-folder shortcut) -- it carries
        // no --tray, so the gate above misses it. The tell is the SHELL's age:
        // right after logon, a plain duplicate finding an already-running
        // HIDDEN instance is not a user asking for the window -- it exits
        // silently. Outside the logon window (a real user double-click) it
        // still says "come up", as always.
        for (int i = 0; i < 20; ++i) {
            if (HWND other = FindWindowA("twinspeak.control", nullptr)) {
                if (withinLogonWindow(kBootWindowMs) && !IsWindowVisible(other)) {
                    CloseHandle(mutex);
                    return 0;                       // boot twin: silent exit
                }
                // v7.4.9 THE FOREGROUND HANDOFF: this duplicate is the
                // process the user just launched -- the double-click handed
                // IT the right to take the foreground, and that right dies
                // with it when it exits below. The instance that actually
                // shows the window is the background --tray twin: its own
                // SetForegroundWindow (guiRestoreWindow) would be denied,
                // the panel would come up unactivated, and the shell would
                // defer its taskbar button to the first focus click (the
                // "no tab until I unfocus and refocus" report).
                // AllowSetForegroundWindow moves the grant across BEFORE
                // the ask, so the surviving instance consumes it inside
                // this same synchronous round trip. (Resolved dynamically
                // -- the house trick -- so no header surface moves.)
                {
                    typedef BOOL (WINAPI *TS_ASFW)(DWORD);
                    HMODULE u32 = GetModuleHandleA("user32.dll");
                    if (!u32) u32 = LoadLibraryA("user32.dll");
                    const TS_ASFW allowFg =
                        u32 ? (TS_ASFW)(void*)GetProcAddress(
                                  u32, "AllowSetForegroundWindow")
                            : nullptr;
                    DWORD otherPid = 0;
                    GetWindowThreadProcessId(other, &otherPid);
                    if (allowFg && otherPid) allowFg(otherPid);
                }
                DWORD_PTR res = 0;
                if (SendMessageTimeoutA(other, WM_APP + 4, 0, 0,
                                        SMTO_ABORTIFHUNG, 4000, &res)) {
                    CloseHandle(mutex);
                    return 0;
                }
                break;
            }
            Sleep(50);
        }
        // v7.2.1: the advice is a CLEAN stop now -- taskkill's /F form
        // never runs WM_DESTROY, so the tray icon orphans and sits in the
        // tray until hovered (the "duplicating icons" the field saw).
        // --exit (WM_APP+6, UIPI-allowed below) removes the icon properly.
        MessageBoxA(nullptr,
                    "TidyVision TwinSpeak is already running.\n\n"
                    "Bring it up:  click its tray icon (or launch it again).\n\n"
                    "Stop it cleanly (removes the tray icon):\n"
                    "  right-click the tray icon -> Exit\n"
                    "  twinspeak.exe --exit\n\n"
                    "Avoid taskkill /F -- it leaves a stale tray icon behind.",
                    "TidyVision TwinSpeak", MB_ICONINFORMATION);
        CloseHandle(mutex);
        return 1;
    }
    // v7.1.23 was: THE TASKBAR LABEL -- the process AppUserModelID claim
    // ("the window had no AUMID, so Win11's labeled taskbar collapsed the
    // button to a one-letter stub"). RETIRED v7.4.10, the plain process.
    // v7.4.9 retired the per-window half of this and called the panel a
    // vanilla window -- but kept this process-wide claim, so every panel
    // window was STILL born into the AUMID group's lifecycle instead of
    // the plain window path, with the windowless sign-in --tray twin as
    // the group's claimant and the come-up panel joining late. That
    // group is the exact thing the field machine fails to birth a button
    // in. Every job the claim still held runs without it: grouping (one
    // window -- nothing to group), the jumplist (the exe default), the
    // balloon identity (the tray icon's own) and the label (the window
    // title, "TidyVision TwinSpeak", as v7.4.9 already rides). And the
    // claim's original target -- the one-letter stub -- died with
    // v7.1.26's end-to-end Unicode conversion, v7.4.9's own finding.
    // The process is as vanilla as the window now: no AUMID anywhere,
    // no group anywhere -- and "hidden from the taskbar" happens only
    // on --tray, where v7.1.6 builds no window at all.
    if (!loadIni(iniPath.c_str())) writeTemplate(iniPath.c_str());   // show defaults if absent
    guiInitDpi();          // v7.1.20: FIRST geometry act -- scale every constant + font
                           // v7.6.12: the old SECOND act (guiCalcFrameInsets,
                           // the WM_NCCALCSIZE inset contract) is retired --
                           // AdjustWindowRectEx answers the native frame's
                           // creation size now.
    // v7.1.5 boot pop, round two (winner side): a PLAIN launch that beats the
    // Run-key --tray instance to the mutex shows its window and lets the real
    // startup twin die silently -- the boot pop, from the other direction.
    // Inside the logon window, with startup_engine opted in, a plain launch
    // IS the startup path: run it exactly like --tray (tray-only, engine on,
    // no window built at all).
    if (!startTray && g_cfg.startupEngine && withinLogonWindow(kBootWindowMs)) {
        tlog("[twinspeak] gui           : plain launch inside the logon window -- running it as the\n");
        tlog("                            startup instance (tray-only, startup engine)\n");
        startTray    = true;
        g_startTray  = true;
    }
    guiMakeGdi();
    // v7.1.7: ITaskbarList (the result only matters if COM changed modes under
    // us -- the taskbar slot then just falls back to shell timing).
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        tlog("[twinspeak] gui           : COM init failed -- the taskbar slot falls back to shell timing\n");
    // v6.6.5: GDI+ session for the antialiased owner-drawn UI + watermark
    {
        Gdiplus::GdiplusStartupInput sin_;
        Gdiplus::GdiplusStartup(&g_gdipToken, &sin_, nullptr);
    }
    g_taskbarCreated = RegisterWindowMessageA("TaskbarCreated");   // v6.6.1
    // v7.1.20: WNDCLASSEXW (a true small icon -- hIconSm -- for the taskbar /
    // Alt-Tab instead of a scaled 32 px). v7.1.23 had CS_DROPSHADOW ride
    // along as a composition-off fallback shadow. v7.4.6 RETIRES it for
    // good: the legacy shadow is win32k's own "SysShadow" sprite, drawn
    // OFFSET DOWN-RIGHT of the owner window, and its show/hide lifecycle is
    // exactly what the tray-reopen ghost was -- a hide-to-tray + reopen
    // cycle left the sprite stale at the window's bounds (the v7.4.4 frame
    // nudge re-anchored it, the v7.4.5 sheet re-commit could not touch it:
    // neither one owns the sprite). No CS_DROPSHADOW -> no SysShadow window
    // can exist -> no ghost can. The Windows-default drop shadow the field
    // asked for is untouched: it comes from WS_THICKFRAME + the default
    // border color + the glass sheet (v7.1.23/v7.1.27) under DWM
    // composition -- which is where the field machine lives (the sheet,
    // the border color and the DWM shadow all read live there). A
    // composition-off machine loses only the legacy soft edge; that is the
    // trade that takes the ghost's head.
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = guiWndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hIcon = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON),
                                 LR_DEFAULTSIZE);
    if (!wc.hIcon) wc.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    wc.hIconSm = (HICON)LoadImageA(wc.hInstance, MAKEINTRESOURCEA(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTSIZE | LR_SHARED);
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;   // v7.0.0: the erase is ours (WM_ERASEBKGND above);
                                  // a class-held brush would go stale the first time
                                  // applyTheme() deletes + recreates g_brBg
    wc.lpszClassName = L"twinspeak.control";
    if (!RegisterClassExW(&wc)) return 1;   // v7.1.20: checked (was ignored)
    // v7.1.5 THE INPUT PRIORITY: the message-loop thread ran at NORMAL while
    // the engine's helpers (health loop, volume watcher) and the RT audio
    // threads share the process -- under load the UI thread got the scraps
    // and mouse feedback arrived in time-spaced bursts (the field: "mouse
    // inputs too spaced out in time"). HIGHEST outranks every normal thread
    // in the process; the audio RT threads still outrank US (MMCSS Pro Audio
    // sits above priority 15), so the DSP path keeps every cycle it owns.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    if (g_startTray) {
        // v7.1.6 TRAY-FIRST: the startup launch builds NO control window at
        // all. The old path created the full 880x620 panel HIDDEN and trusted
        // every guard to keep it hidden -- and boot machinery still found a
        // way to pop it (two rounds of gates, the field still saw the window).
        // Now there is nothing to pop: an invisible top-level window of the
        // same class owns the tray icon and the second-instance messages;
        // the real panel is built the first time the user clicks the icon
        // (guiCreateRealWindow, on demand). FindWindowA-based duplicate
        // detection still works -- the surrogate carries the class.
        g_trayWnd = CreateWindowExW(0, L"twinspeak.control",
                                    L"TwinSpeak Control Panel",   // v7.2.1: Task Manager's
                                                                  // window entry (the hidden
                                                                  // surrogate); v7.2.0:
                                                                  // "...Panel: Tray"
                                    WS_OVERLAPPED, 0, 0, 0, 0,
                                    nullptr, nullptr, wc.hInstance, nullptr);
        if (!g_trayWnd) { if (mutex) CloseHandle(mutex); return 1; }
        tsAllowUiMessages(g_trayWnd);   // v7.1.20: the surrogate must hear explorer + twins
        g_hwnd = g_trayWnd;
        trayAdd();
        trayBalloon("Running in the tray -- the engine is starting.\n"
                    "Click the icon to open the control panel; "
                    "right-click for Start/Stop and Exit.");
        tlog("[twinspeak] gui           : tray-only start -- no window exists; double-click the tray icon\n");
        tlog("                            to build and open the control panel (no taskbar button).\n");
        // v7.1.2 STARTUP ENGINE: the startup launch is the boot path -- the
        // user signs in and the splitter must simply be running. With
        // startup_engine on (the default) the engine starts here, straight
        // from the ini (no controls exist yet -- cfgFromControls keeps g_cfg).
        // (A missing key parses as ON; explicit off restores the old
        // wait-for-START behavior.)
        if (g_cfg.startupEngine) {
            tlog("[twinspeak] gui           : startup launch -- auto-starting the engine (startup_engine).\n");
            guiStartEngine(g_hwnd);
        }
    } else {
        // the double-click path: build the panel, show it (guiCreateRealWindow
        // renders the whole tree into the hidden redirection surface first --
        // the v6.6.5 white-flash trick -- so SW_SHOWNA lands one finished
        // frame, no activate/erase cycle).
        if (!guiCreateRealWindow()) { if (mutex) CloseHandle(mutex); return 1; }
        // v7.4.7 THE BUTTON RIDE: the first show carries the activation.
        // v6.6.5 showed SW_SHOWNA (no-activate: one pre-rendered frame, no
        // activate/erase cycle) and v7.1.20 bolted SetForegroundWindow on
        // behind it for the keyboard -- two separate shell transactions.
        // The taskbar button is born in the SHOW transaction, and a
        // no-activate show is the exact case v7.1.7 had to patch with
        // ITaskbarList::AddTab ("a button that lagged behind a no-activate
        // show"; retired v7.1.26 -- Win11 files AddTab items as TABS and
        // renders them as one-letter stubs). On the field machine the
        // separate foreground call does not birth the button at all: the
        // window opens, "TidyVision TwinSpeak" is nowhere on the taskbar,
        // and only an unfocus + refocus cycle (a real activation change)
        // makes it appear. The fix is the order every normal app uses:
        // ShowWindow(SW_SHOW) -- show AND activate in ONE transaction, the
        // show the button birth actually rides. The v6.6.5 pre-render
        // already made activation safe (v7.1.20's own finding), so the
        // white-flash trick keeps its finished first frame and the
        // activation comes home inside the same transaction. The two
        // foreground calls stay as a belt for launch contexts that
        // suppress ShowWindow activation; on an already-active window
        // they are no-ops.
        ShowWindow(g_hwnd, SW_SHOW);   // v7.4.7: activating show -- the taskbar button rides it
        // v7.6.13 THE FIRST-FRAME BELT: the v6.6.5 pre-render validated the
        // update region while the window was HIDDEN. If that hidden render
        // ever fails, the shown window displays the failed surface with an
        // EMPTY update region -- nothing would ever repaint it (the field's
        // black window). One invalidate + synchronous repaint after the show
        // re-runs WM_PAINT on the VISIBLE window: the same buffered bytes
        // (a no-op visually when the pre-render worked, a corrected first
        // frame when it did not).
        InvalidateRect(g_hwnd, nullptr, TRUE);
        UpdateWindow(g_hwnd);
        // v7.1.20 THE FOCUS FIX: SW_SHOWNA alone left the first-open window
        // UNFOCUSED -- keyboard dead until the first click (the tray path
        // always foregrounded; the double-click path never did). The v6.6.5
        // pre-render already made activation safe.
        SetForegroundWindow(g_hwnd);
        SetActiveWindow(g_hwnd);
        // v7.4.8 THE BUTTON AUDIT: the activating show (v7.4.7) was still
        // not enough on the field machine -- the button stayed unborn until
        // an unfocus + refocus cycle. The audit takes the foreground with
        // the attach dance when the launch activation was suppressed, and
        // asserts WS_EX_APPWINDOW -- a button-worthiness style change on a
        // channel that depends on neither the show nor the foreground
        // event (see the helper above for the full mechanism).
        tsEnsureTaskbarButton(g_hwnd);
        g_tbCycle = 2;                   // v7.4.10: arm the second activation
                                         // (the unfocus + refocus replay,
                                         // ~500 ms out -- see WM_TIMER)
        g_tbForce = false;               // v7.4.11: plain start never forces
                                         // -- the launch grant keeps the
                                         // panel foreground (v7.4.10 path)
        // v7.1.26: no AddTab -- the native button arrives with the show.
        guiClampToWorkArea(g_hwnd);      // v7.1.20: never open half off-screen
        g_userShown = true;              // v7.1.20: a user double-clicked -- boot yields
        // v7.4.6: the tray icon lands at plain start too. Until now it was
        // added only on the first close-to-tray (trayAdd rode WM_CLOSE), so
        // a fresh launch had no tray presence at all -- the app the field
        // sees in the taskbar corner should be there from the first second,
        // exactly like a --tray start (v7.1.6). hint=false: no balloon --
        // the window IS open, "still running" would read wrong. Clicking
        // the icon while the window is visible just re-runs
        // guiRestoreWindow: ShowWindow(SW_SHOW) on a visible window is a
        // no-op and the foreground call keeps it focused.
        trayAdd();
        tlog("[twinspeak] gui           : START runs the engine in this window; the pane below is its log.\n");
        tlog("[twinspeak] gui           : closing the window hides it to the tray -- the engine stays up.\n\n");
    }
    MSG m;
    while (GetMessageA(&m, nullptr, 0, 0) > 0) {
        // v7.1.5 CTRL+TAB cycles pages: Ctrl+Tab = next, Ctrl+Shift+Tab =
        // previous. Handled HERE -- IsDialogMessage hands WM_KEYDOWN to the
        // focused control, and the loop is the one place that sees the key
        // no matter which control holds focus. guiShowPage owns the atomic
        // switch, the fade and the strip repaint.
        if (m.message == WM_KEYDOWN && m.wParam == VK_TAB
            && (GetKeyState(VK_CONTROL) & 0x8000)) {
            guiShowPage(g_hwnd, (GetKeyState(VK_SHIFT) & 0x8000)
                                ? (g_tab + 2) % 3 : (g_tab + 1) % 3);
            continue;
        }
        // v7.1.20 KEYBOARD: Enter activates the focused button (IsDialogMessage
        // only drives Space -- there is no default-ID plumbing here); Esc hides
        // like the X. Esc yields to an open combo dropdown first (the list owns
        // the key while it is dropped).
        if (m.message == WM_KEYDOWN && (m.wParam == VK_RETURN || m.wParam == VK_ESCAPE)
            && g_hwnd && IsWindow(g_hwnd)) {
            HWND f = GetFocus();
            if (f) {
                char cn[16]; GetClassNameA(f, cn, sizeof(cn));
                if (m.wParam == VK_RETURN && !strcmp(cn, "Button")) {
                    SendMessageA(f, BM_CLICK, 0, 0);
                    continue;
                }
                if (m.wParam == VK_ESCAPE && strcmp(cn, "ComboBox") != 0) {
                    bool comboOpen = false;
                    for (HWND t = f; t && t != g_hwnd; t = GetParent(t)) {
                        char cn2[16]; GetClassNameA(t, cn2, sizeof(cn2));
                        if (!strcmp(cn2, "ComboLBox") ||
                            (!strcmp(cn2, "ComboBox") &&
                             SendMessageA(t, CB_GETDROPPEDSTATE, 0, 0))) {
                            comboOpen = true;
                            break;
                        }
                    }
                    if (!comboOpen) { PostMessageA(g_hwnd, WM_CLOSE, 0, 0); continue; }
                }
            }
        }
        // v7.1.4 KEYBOARD + TAB: IsDialogMessage drives the whole child tree --
        // Tab / Shift+Tab cycle the tab stops (buttons, pills, edits, combos
        // and now the sliders), Space activates the focused button, and the
        // keys a control claims via WM_GETDLGCODE (the sliders' arrows) are
        // delivered to it. Hidden pages are skipped (visibility-checked
        // navigation), so the tab ring follows the open page.
        if (g_hwnd && IsWindow(g_hwnd) && IsDialogMessageA(g_hwnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    KillTimer(g_hwnd, 1);
    // v7.1.20: join the engine ONCE here (the only blocking stop left -- the
    // UI is gone anyway). v7.1.26: the taskbar-list COM object is retired
    // with the AddTab machinery; nothing to release.
    guiStopEngineJoin();
    if (g_gdipToken) { Gdiplus::GdiplusShutdown(g_gdipToken); g_gdipToken = 0; }   // v6.6.5
    if (mutex) CloseHandle(mutex);
    return 0;
}

// ---------------------------------------------------------------- main ------
// v8.4.21: the console control handler also removes the tray icon on
// logoff/shutdown -- those events kill the process without WM_DESTROY,
// and every killed session left a stale icon behind. (The GUI path gets
// the same cleanup from WM_ENDSESSION; this covers the console-attached
// runs. Harmless no-op when no icon is ours.)
static BOOL WINAPI ctrlHandler(DWORD ev) {
    if (ev == CTRL_SHUTDOWN_EVENT || ev == CTRL_LOGOFF_EVENT) trayRemove();
    g_run.store(false);
    return TRUE;
}

// v7.1.20 CONSOLE, GUI-SUBSYSTEM EDITION: the exe no longer allocates a
// console at load (that was the black window flashing on every double-click
// and at every sign-in -- the loader created it, then guiMain's FreeConsole
// destroyed it half a second later). Console modes re-attach themselves:
// attach to the parent terminal when one exists (no window is created for
// that), and -- only for the console modes, only if there is no parent --
// allocate one so double-clicked `--list` output is still visible.
static void tsEnsureConsole(bool allowAlloc) {
    const HANDLE so = GetStdHandle(STD_OUTPUT_HANDLE);
    if (so && so != INVALID_HANDLE_VALUE) return;   // piped / redirected / already attached
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
        return;
    }
    if (allowAlloc && AllocConsole()) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
}

// v6.6.0: the engine body, split out of main() so the GUI runs it on a
// worker thread and can restart it in-process. The caller owns the single-
// instance mutex. guiMode: no background/FreeConsole detach (the log pane is
// the destination) and restart-safe (g_run re-armed, all engine globals
// re-initialized below).
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode);

int main(int argc, char** argv) {
    InitializeCriticalSection(&g_logCS);   // v5.0 logger
    // v8.4.21: the tray icon is removed on EVERY normal exit, whatever path
    // takes us down -- the scheduled cleanup ("upon exit the system tray
    // icon just gets killed along with it"): logoff/shutdown kill the
    // process without WM_DESTROY, and every such session left a stale icon
    // behind. The immediate paths (Exit, WM_ENDSESSION, the console
    // shutdown event) remove it themselves; this is the belt.
    atexit(trayRemove);
    tsEnsureConsole(false);                // v7.1.20: ride the parent terminal, if any
    std::string iniPath;
    bool doList = false, fgForce = false, allowMulti = false;
    bool wantGui = false, startTray = false;   // v6.6.1: --gui / --tray
    bool doExit = false;                       // v7.2.1: --exit (clean remote stop)
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--list")) doList = true;
        // v9.0.1: --list-ks is REMOVED with the WDM-KS backend (the flag now
        // falls through to the ini-path branch, like any unknown argument).
        else if (!strcmp(argv[i], "--ini") && i + 1 < argc) iniPath = argv[++i];
        else if (!strcmp(argv[i], "--foreground")) fgForce = true;    // v6.2
        else if (!strcmp(argv[i], "--multi"))      allowMulti = true; // v6.2
        else if (!strcmp(argv[i], "--gui"))      wantGui = true;      // v6.6.0: explicit, same as default
        else if (!strcmp(argv[i], "--tray"))     { wantGui = true; startTray = true; }   // v6.6.1: window hidden in the tray
        else if (!strcmp(argv[i], "--exit"))     doExit = true;      // v7.2.1: clean remote stop
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            tlog("usage: twinspeak [--list] [--ini path] [--foreground] [--multi]\n"
                 "  (no args)     the control window -- every ini option + START/STOP + live log\n"
                 "                (closing it hides to the TRAY; the engine stays up)\n"
                 "  --tray        straight to the system tray -- NO window exists until you\n"
                 "                click the tray icon (never a taskbar button; this is what\n"
                 "                the tray's 'Run at Windows startup' writes -- use it for\n"
                 "                Task Scheduler sign-in tasks too)\n"
                 "  --exit        ask an already-running instance to exit CLEANLY -- tray icon\n"
                 "                removed, engine stopped (use this instead of taskkill /F,\n"
                 "                which orphans the tray icon until it is hovered)\n"
                 "  --list        show every WASAPI endpoint (the usual device needles)\n"
                 "  --foreground  ignore background = on for this run (keep the console)\n"
                 "  --multi       allow a second instance (skip the single-instance lock)\n");
            return 0;
        } else iniPath = argv[i];
    }

    char exePath[MAX_PATH] = {0};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string exeDir = exePath;
    size_t sl = exeDir.find_last_of("\\/");
    if (sl != std::string::npos) exeDir = exeDir.substr(0, sl); else exeDir = ".";
    if (iniPath.empty()) iniPath = exeDir + "\\twinspeak.ini";

    if (doList) { listDevices(); return 0; }
    // v7.2.1: --exit -- ask the running instance to stop CLEANLY (tray icon
    // removed, engine stopped, window position captured) instead of the old
    // advice, taskkill, whose /F form orphans the tray icon until hovered
    // (the field's "tray icons duplicating": every force-killed twin left
    // one behind). Both windows of the class hear WM_APP+6 -- the surrogate
    // included -- and tsAllowUiMessages opened it through UIPI, so an
    // elevated twin answers a non-elevated --exit too.
    if (doExit) {
        HWND other = nullptr;
        for (int i = 0; i < 6 && !other; ++i) {          // ~1.2 s: a booting twin
            other = FindWindowA("twinspeak.control", nullptr);
            if (!other) Sleep(200);
        }
        if (!other) {
            tlog("[twinspeak] --exit      : no running instance found (nothing to stop).\n");
            return 1;
        }
        DWORD_PTR res = 0;
        const BOOL ok = SendMessageTimeoutA(other, WM_APP + 6, 0, 0,
                                            SMTO_ABORTIFHUNG, 4000, &res);
        tlog(ok ? "[twinspeak] --exit      : asked the running instance to exit cleanly.\n"
                : "[twinspeak] --exit      : could not reach the running instance (UIPI or hung).\n");
        return ok ? 0 : 1;
    }

    // v6.6.0: NO ARGUMENTS = the control window. The console modes all keep
    // their exact behavior behind explicit flags. v6.6.1: --gui is the same
    // default made explicit; --tray starts hidden in the tray.
    if (argc <= 1 || wantGui) return guiMain(iniPath, startTray);

    // v7.1.20: a real console mode -- make sure the output has somewhere to
    // go even with no parent terminal (AllocConsole only here; the GUI path
    // never allocates).
    tsEnsureConsole(true);

    // v6.2 single-instance lock (console runs; the GUI holds its own).
    HANDLE hInstance = nullptr;
    if (!allowMulti) {
        hInstance = CreateMutexA(nullptr, TRUE, "Local\\twinspeak.instance");
        if (hInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
            tlog( "[twinspeak] already running -- twinspeak is single-instance.\n"
                            "            stop the running copy cleanly:  twinspeak.exe --exit\n"
                            "            (taskkill /F works but orphans the tray icon until hovered;\n"
                            "            a deliberate second copy: add --multi)\n");
            return 1;
        }
    }
    const int rc = engineMain(iniPath, fgForce, allowMulti, false);
    if (hInstance) CloseHandle(hInstance);
    return rc;
}

// v8.1.0: wardenRepin is GONE -- the re-pin operated on the out rings
// (skip the late leg's excess / replay-pad the early leg), and the ring
// system went with them. The warden measures and logs; nothing corrects.
// v9.0.1: the v8.0.0 one-time backend migration (iniMarkerVersion /
// bumpIniMarker rewrites of backendN = wasapi -> ks) is REMOVED with WDM-KS
// whole -- the backendN keys are read-and-ignored; nothing migrates.
static int engineMain(const std::string& iniPath, bool fgForce,
                      bool allowMulti, bool guiMode) {
    (void)allowMulti;   // the lock is the caller's business
    g_run.store(true);  // v6.6.0: fresh run -- a GUI restart arrives with it false
    g_stopSilence.store(false, std::memory_order_relaxed);  // v7.0.0: restart-safety
    g_tickOn.store(false, std::memory_order_relaxed);       // v9.5.9: always false now (the tick is
                                                            // external); kept for the GUI/engine readers
    if (!loadIni(iniPath.c_str())) {
        writeTemplate(iniPath.c_str());
        tlog( "[twinspeak] no config at %s\n"
                        "            wrote a template there -- edit the three device names and rerun.\n"
                        "            (tip: twinspeak --list shows every device name)\n", iniPath.c_str());
        return 1;
    }
    // v8.4.1: output_device2 is OPTIONAL -- EMPTY = no center leg and the
    // center folds onto leg1's FL/FR at gain_center (the rears were already so).
    if (g_cfg.inputDevice.empty() || g_cfg.outputDevice1.empty()) {
        tlog( "[twinspeak] config must set input_device and output_device1\n"
              "            (output_device2/3/4 may stay EMPTY: an empty leg2 folds center onto FL/FR)\n");
        return 1;
    }

    // (v9.0.1: the v8.0.0 one-time backend migration block is REMOVED with
    // WDM-KS -- backendN lines are read-and-ignored by loadIni now.)

    // v8.0.0: REALTIME process priority class -- the field directive, and
    // the right weight for a kernel-level loop: at REALTIME the engine's
    // TIME_CRITICAL threads sit at base 31, above every non-realtime thread
    // the OS has. v8.4.15: SeIncreaseBasePriorityPrivilege is EXPLICITLY
    // ENABLED first -- the privilege is often held by the token but
    // disabled at launch, and an unenabled privilege makes
    // SetPriorityClass(REALTIME) refuse even under an administrator
    // (field-directed: "make setting the process priority to real-time
    // work"). Without the privilege at all (a standard user token) the
    // call still refuses -- fall back to HIGH and say so.
    {
        HANDLE tok = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
            TOKEN_PRIVILEGES tp;
            if (LookupPrivilegeValueW(nullptr, L"SeIncreaseBasePriorityPrivilege",
                                      &tp.Privileges[0].Luid)) {
                tp.PrivilegeCount = 1;
                tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
                AdjustTokenPrivileges(tok, FALSE, &tp, 0, nullptr, nullptr);
            }
            CloseHandle(tok);
        }
    }
    if (SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS)) {
        tlog("[twinspeak] priority      : REALTIME process class -- the engine's device threads sit at\n"
             "                            the scheduler's top band against anything user-mode.\n");
    } else {
        const DWORD pclErr = GetLastError();
        SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
        tlog("[twinspeak] priority      : REALTIME class refused (err %lu) -- HIGH engaged. The token\n"
             "                            does not hold SeIncreaseBasePriorityPrivilege: launch elevated\n"
             "                            once for the full realtime band; MMCSS still orders the audio\n"
             "                            threads inside it.\n", pclErr);
    }

    timeBeginPeriod(1);
    SetConsoleCtrlHandler(ctrlHandler, TRUE);
    g_bootMs = GetTickCount64();           // v3.8 watchdog grace timer
    {                                      // v6.4: lag display clock anchors
        LARGE_INTEGER f, c;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&c);
        g_qpf = (double)f.QuadPart;
        g_qpcBoot = c;
    }

    // keep-alive cycle table (BUILT IN -- v8.4.5: 20 Hz @ 0.001 on every
    // leg, through the gates; no ini, no UI)
    g_kaHz = kKeepAliveHz;
    g_kaGain = kKeepAliveGain;
    g_kaLen = (unsigned)((double)kSampleRate / (double)g_kaHz + 0.5);
    if (g_kaLen < 8) g_kaLen = 8;
    if (g_kaLen > kKeepAliveTableMax) g_kaLen = kKeepAliveTableMax;
    for (unsigned i = 0; i < g_kaLen; ++i)
        g_kaTable[i] = (float)(sin(kTwoPi * (double)g_kaHz * (double)i / (double)kSampleRate)
                               * (double)g_kaGain);
    // v8.4.24 THE NEVER-ZERO WOBBLE (field-directed: "keepalive all of the
    // output's channels by 20hz with 0.1% volume whilst also making it so
    // that a single keepalive sample never lands at a 0 (if it does, land
    // it at a 1)"): the sine's exact zero-crossings (two per cycle) are
    // bumped to one s16 LSB (1/32768) -- a driven output never carries an
    // exact-zero sample for any silence detector (an amp, a DSP, a driver
    // power-save) to key on. One LSB is far below the wobble's own
    // amplitude (33 LSB) and inaudible.
    for (unsigned i = 0; i < g_kaLen; ++i)
        if (g_kaTable[i] == 0.0f) g_kaTable[i] = 1.0f / 32768.0f;

    // v6.5.18: center dialogue EQ coefficients (ini: center_eq*)
    centerEqInit();

    // v9.6.0: the psychoacoustic LFE chain's coefficients (hardcoded,
    // field-directed -- the Equalizer APO recipe; see g_lfe)
    lfePsyInit();

    // v8.5.1: surround bass restore coefficients (ini: surround_bass*)
    surroundBassInit();

    // v9.1.1: the virtual center's coefficients (the synthesized 0-degree
    // HRTF kernel + the XTC branch's highpass) -- no ini keys; the chain
    // arms itself whenever the center fold runs (leg2 empty).
    centerVirtualInit();
    mixCrewInit();       // v9.3.0: the mix crew (5 lane workers; idle unless parallel_mix)

    // v6.2 chimes: render the modernized signature ONCE -- C7 42 ms -> G7
    // 72 ms triangle blips, 20 ms gap, exp decay, peak = chime_gain. Plays
    // on engine start and on every watchdog reopen of the center leg.
    {
        float cg = g_cfg.chimeGain;
        if (cg < 0.0f) cg = 0.0f;
        if (cg > 1.0f) cg = 1.0f;
        g_chimeBuf = renderChime(2093.00, 42.0, 3135.97, 72.0, 20.0, cg);
    }

    ma_backend be[] = { ma_backend_wasapi };
    ma_context ctx;
    if (ma_context_init(be, 1, nullptr, &ctx) != MA_SUCCESS) {
        tlog( "[twinspeak] WASAPI context init failed\n");
        return 1;
    }

    ma_device_id capId, id1, id2, id3; std::string capName, n1, n2, n3;   // v8.4.11: id4/n4 retired with leg4
    // v9.4.0 OUTPUT-AS-SOURCE: with input_is_output the needle is resolved
    // against RENDER endpoints (e.g. VB VAC's "CABLE Input"); the resolved
    // id then opens as the loopback source below. The resolver is
    // share-mode-agnostic -- share is forced shared at the open (Windows
    // has no exclusive loopback). THE HARD GUARD lives after the legs are
    // picked: a source that IS an output leg's endpoint is refused.
    g_capLoopback = g_cfg.inputIsOutput;
    if (g_capLoopback) {
        if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.inputDevice, &capId, &capName)) {
            tlog( "[twinspeak] input_is_output is on -- no RENDER endpoint matching \"%s\" (--list to see names)\n",
                    g_cfg.inputDevice.c_str());
            return 1;
        }
        tlog("[twinspeak] source        : OUTPUT-AS-SOURCE -- \"%s\" is a render endpoint; its data is\n"
             "                            read (one-way, shared loopback; nothing is written back -- no echo)\n"
             "                            and routed to the legs by channel, exactly as the capture path did\n",
             capName.c_str());
    } else if (!pickDevice(&ctx, ma_device_type_capture, g_cfg.inputDevice, &capId, &capName)) {
        tlog( "[twinspeak] capture device matching \"%s\" not found (--list to see names)\n",
                g_cfg.inputDevice.c_str());
        return 1;
    }
    if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice1, &id1, &n1)) {
        tlog( "[twinspeak] output_device1 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice1.c_str());
        return 1;
    }
    // v8.4.1: leg2 (center) joins the rears as OPTIONAL -- an EMPTY
    // output_device2 marks the leg disabled and turns on THE CENTER FOLD
    // (ch3 onto leg1's FL/FR at gain_center, the same upmix guard riding
    // it). A NON-empty needle that matches nothing is still a hard error,
    // exactly like leg1.
    g_leg[1].disabled = g_cfg.outputDevice2.empty();
    g_centerFold      = g_leg[1].disabled;
    if (!g_leg[1].disabled &&
        !pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice2, &id2, &n2)) {
        tlog( "[twinspeak] output_device2 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice2.c_str());
        return 1;
    }
    if (g_leg[1].disabled)
        tlog("[twinspeak] leg2 (center)  : output_device2 is EMPTY -- no center device, no error;\n"
             "                            the center FOLDS onto leg1's FL/FR at gain_center\n"
             "                            (upmix-guarded: a stereo source's phantom FC is zeroed immediately)\n");
    // v8.4.0 THE REAR LEGS; v8.4.11 THE ONE REAR LEG: an EMPTY device
    // string = the leg is DISABLED -- no device is picked, no ring is
    // built, no thread starts: the rears simply never play (empty in =
    // empty out). output_device4 is retired -- the old leg4's slot is
    // force-disabled and a stale output_device4 line is ignored. A
    // NON-empty needle that matches nothing is still a hard error, exactly
    // like legs 1/2.
    g_leg[2].disabled = g_cfg.outputDevice3.empty();
    g_leg[3].disabled = true;   // v8.4.11: leg4 retired -- ONE rear device carries both rears
    // v8.4.28 THE FOLD FLAG, FIXED: it MUST be read AFTER the disabled flag
    // is assigned. The v8.4.26 code read g_leg[2].disabled BEFORE the
    // assignment ever ran -- g_rearFold was born false forever, and the
    // rear/surround fold never activated regardless of the ini (the field's
    // "the rear and surround channels are not folding to the mains").
    g_rearFold        = g_leg[2].disabled;
    if (!g_leg[2].disabled &&
        !pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice3, &id3, &n3)) {
        tlog( "[twinspeak] output_device3 matching \"%s\" not found (--list)\n",
                g_cfg.outputDevice3.c_str());
        return 1;
    }
    if (g_leg[2].disabled)
        tlog("[twinspeak] leg3 (rears)    : output_device3 is EMPTY -- the leg stays SILENT (no device, no error)\n");

    // v9.1.4 LEG4 -- THE LFE FOLD: leg4 NEVER opens a device of its own (a
    // WASAPI exclusive stream cannot open twice). Its needle is resolved
    // and matched against the legs that are actually playing, by RESOLVED
    // endpoint id: a match turns the LFE fold on for THAT leg (gain_lfe *
    // ch4 on both of its outputs); a match to leg1 is reported idle (the
    // mains already fold the LFE); no match -- or an empty needle, or a
    // needle that resolves to nothing (a soft note, never an error) -- and
    // leg4 stays idle.
    // v9.4.0 THE SELF-ROUTE GUARD: the source endpoint must never be an
    // output leg's own endpoint. Reading a leg and writing it back to
    // itself is the echo bug in new clothes; it is refused at start, by
    // resolved endpoint id (the same comparison the LFE fold uses).
    if (g_capLoopback) {
        if (memcmp(&capId, &id1, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg1's device -- routing a leg\n"
                    "                            back into itself is an echo loop; refused. Point input_device\n"
                    "                            at the cable's INPUT endpoint and output_device1 at the speakers.\n");
            return 1;
        }
        if (!g_leg[1].disabled && memcmp(&capId, &id2, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg2's device -- echo loop; refused\n"
                    "                            (see above; the source and the legs must be distinct endpoints)\n");
            return 1;
        }
        if (!g_leg[2].disabled && memcmp(&capId, &id3, sizeof(ma_device_id)) == 0) {
            tlog( "[twinspeak] FATAL       : input_is_output's endpoint IS leg3's device -- echo loop; refused\n"
                    "                            (see above; the source and the legs must be distinct endpoints)\n");
            return 1;
        }
    }
    g_lfeFoldLeg = -1;
    if (!g_cfg.outputDevice4.empty()) {
        ma_device_id id4; std::string n4;
        if (!pickDevice(&ctx, ma_device_type_playback, g_cfg.outputDevice4, &id4, &n4)) {
            tlog("[twinspeak] leg4 (LFE fold) : output_device4 matching \"%s\" not found -- leg4 stays idle\n"
                 "                            (a soft note, never an error; --list to see names)\n",
                 g_cfg.outputDevice4.c_str());
        } else if (memcmp(&id4, &id1, sizeof(ma_device_id)) == 0) {
            tlog("[twinspeak] leg4 (LFE fold) : the device is leg1 (the mains) -- the LFE already folds there; idle\n");
        } else if (!g_leg[1].disabled && memcmp(&id4, &id2, sizeof(ma_device_id)) == 0) {
            g_lfeFoldLeg = 1;
            tlog("[twinspeak] leg4 (LFE fold) : folding the LFE (ch4) onto leg2's L/R at gain_lfe -- \"%s\"\n", n4.c_str());
        } else if (!g_leg[2].disabled && memcmp(&id4, &id3, sizeof(ma_device_id)) == 0) {
            g_lfeFoldLeg = 2;
            tlog("[twinspeak] leg4 (LFE fold) : folding the LFE (ch4) onto leg3's L/R at gain_lfe -- \"%s\"\n", n4.c_str());
        } else {
            tlog("[twinspeak] leg4 (LFE fold) : \"%s\" is not playing on any leg -- idle (the fold targets\n"
                 "                            EXISTING legs only; no second stream is opened for it)\n", n4.c_str());
        }
    }

    // per-leg periods -- one engine constant for both now. v8.1.0: the
    // capture burst system is GONE -- the capture opens with a fixed 4 ms
    // request (the field's engine period) and nothing consumes burst math
    // anymore. v9.0.1: out1ms/out2ms are retired -- kOutPeriodFrames (128
    // fr, the CONSTANT bite) is every leg's request.
    const ma_uint32 capPeriodMs = 4;       // v8.1.0: fixed request, no cap_ms
    g_capPeriodMsF = 4.0f;                 // v3.8: watchdog restart state
    g_capNeedle    = g_cfg.inputDevice;
    g_capWantExcl  = g_capLoopback ? false : g_cfg.captureExclusive;   // v9.4.0: shared only in output-as-source

    // per-leg identity + work buffers (rings come later -- their size needs
    // the negotiated device period)
    for (int i = 0; i < 4; ++i) {
        Leg& L = g_leg[i];
        L.index = i;
        L.outCh = (i == 0) ? kOutCh1 : kOutCh2;   // legs 2..4 are all 2ch
        L.name  = (i == 0) ? n1 : (i == 1) ? n2 : (i == 2) ? n3 : std::string();
        if (L.disabled) continue;                 // v8.4.0: no ring, no scratch (v8.4.11: leg4 always disabled)
        L.scratch.assign((size_t)kInCh * kScratchFrames, 0.0f);
        L.pktRs.assign((size_t)kInCh * kScratchFrames, 0.0f);   // v9.5.0: the engaged path's 8ch resample buffer
    }

    // v3: legs go exclusive TOGETHER or shared TOGETHER. v2 let one leg win
    // exclusive while the other fell back -- mixed device buffering (2x5 vs
    // 2x10 ms) put the legs ~10 ms apart, which reads as "out2 is delayed".
    // v3.8 (out2_first): the CENTER leg is opened first so its stream (and
    // the keep-alive wobble) establishes before the mains leg.
    // (v9.0.1: the v6.3 KS-first open note is gone with the backend -- every
    // leg opens WASAPI below, and the align_modes dance applies to them all.)
    // ---- v7.8.2 BOOT YIELD -- the Roblox "NoSoundDriver" / FL-ASIO fix ----
    // The old boot order opened both legs exclusive FIRST and let the
    // yield_default tick release the default-matching leg a second later.
    // That open -- even a REFUSED exclusive attempt, which on Realtek still
    // cycles the endpoint pin out from under the Windows engine --
    // invalidated every live shared-mode client on the endpoint (FMOD in
    // Roblox fell into NoSoundDriver; FL Studio ASIO sat on a dead stream
    // until its config was clicked). A leg whose device IS the current
    // default render endpoint, or that has ACTIVE foreign sessions, now
    // boots straight into the yielded state: the DAC is never touched at
    // boot, and the per-tick yield block re-grabs it under the v6.5.16
    // quiet rule (default moved away AND foreignActiveSessions == 0).
    bool bootYield[4] = { false, false, false, false };
    {
        std::string defNm;
        const bool haveDef = defaultRenderName(&defNm);
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;      // v8.4.0: an empty rear leg holds nothing
            const char* yn = legNeedle(i);
            if (!yn[0]) continue;
            if (haveDef && containsCI(defNm, yn)) {
                bootYield[i] = true;
                g_leg[i].yielded.store(true, std::memory_order_relaxed);
                g_leg[i].isExclusive = g_cfg.exclusive;   // the quiet re-grab opens exclusive first
                g_leg[i].lastReopenMs = GetTickCount64();
                tlog("[twinspeak] leg%d BOOT-YIELD : the Windows default render device (\"%s\") matches\n"
                     "                            this leg's needle -- starting the leg RELEASED (the DAC is\n"
                     "                            never touched at boot); it reopens when the default moves\n"
                     "                            away and the device is quiet\n",
                     i + 1, defNm.c_str());
                continue;
            }
            const int busy = foreignActiveSessions(yn);
            if (busy > 0) {
                bootYield[i] = true;
                g_leg[i].yielded.store(true, std::memory_order_relaxed);
                g_leg[i].isExclusive = g_cfg.exclusive;
                g_leg[i].lastReopenMs = GetTickCount64();
                tlog("[twinspeak] leg%d BOOT-YIELD : %d foreign audio session(s) ACTIVE on this leg's device\n"
                     "                            (not the default) -- starting the leg RELEASED so those live\n"
                     "                            streams are not invalidated; it reopens when they finish\n",
                     i + 1, busy);
            } else if (busy < 0) {
                tlog("[twinspeak] leg%d BOOT-YIELD : session probe unavailable -- opening normally (fail-open)\n", i + 1);
            }
        }
    }
    // v8.4.0: FOUR legs, one generic open pass. v9.0.1: the wantKS table is
    // GONE with WDM-KS -- every leg opens WASAPI (exclusive first) with the
    // CONSTANT frame request. out2_first still orders the opens (center,
    // mains, then the rears).
    // v9.5.1: the order is integrated (out2_first retired): center first.
    const int openOrder[4] = { 1, 0, 2, 3 };
    auto legIdPtr = [&](int i) -> ma_device_id* {
        return (i == 0) ? &id1 : (i == 1) ? &id2 : &id3;   // v8.4.11: leg4 never reaches here (disabled)
    };
    bool okLeg[4] = { false, false, false, false };
    for (int oi = 0; oi < 4; ++oi) {
        const int i = openOrder[oi];
        if (g_leg[i].disabled) { okLeg[i] = true; continue; }   // empty rear: fine by design
        if (bootYield[i])      { okLeg[i] = true; continue; }   // released by choice, not broken
        okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, g_cfg.exclusive);
    }
    // v3: legs go exclusive TOGETHER or shared TOGETHER (v2 let one leg win
    // and the buffering mismatch skewed them ~10 ms). A driver refusal on
    // any WASAPI leg reopens ALL the legs shared so device buffering
    // stays identical.
    {
        bool anyFail = false;
        for (int i = 0; i < 4; ++i)
            if (!okLeg[i] && !bootYield[i] && !g_leg[i].disabled) anyFail = true;
        if (anyFail && g_cfg.exclusive) {
            if (g_cfg.alignModes) {
                // v7.8.2: a boot-yielded leg holds no device at all -- the
                // dance must never uninit or reopen it (ok stays true; it is
                // released by choice).
                tlog( "[twinspeak] align_modes: exclusive refused on a leg -- reopening the WASAPI legs shared so device buffering stays identical\n");
                for (int i = 0; i < 4; ++i) {
                    if (g_leg[i].disabled || bootYield[i]) continue;
                    if (okLeg[i]) {
                        ma_device_uninit(&g_leg[i].dev);
                        memset(&g_leg[i].dev, 0, sizeof(g_leg[i].dev));
                        okLeg[i] = false;
                    }
                    if (!okLeg[i]) okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, false);
                }
            } else {
                for (int i = 0; i < 4; ++i)
                    if (!okLeg[i] && !bootYield[i] && !g_leg[i].disabled)
                        okLeg[i] = initLegDevice(i, &ctx, legIdPtr(i), kOutPeriodFrames, false);
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (okLeg[i] || bootYield[i] || g_leg[i].disabled) continue;
        tlog( "[twinspeak] giving up -- a playback device could not be opened in any mode\n");
        return 1;
    }

    // v9.4.0 OUTPUT-AS-SOURCE: in loopback mode the source opens as
    // ma_device_type_loopback on the resolved RENDER endpoint id (the id
    // rides config.capture.pDeviceID -- that is miniaudio's loopback
    // contract), SHARED mode only: Windows has no exclusive loopback, and
    // exclusive is neither attempted nor hinted (a refused hint log would
    // be a lie in this mode). The one-way read never writes to the
    // endpoint; event-paced, it simply parks while the endpoint renders
    // nothing and resumes the moment audio flows.
    ma_device_config cc = ma_device_config_init(g_capLoopback ? ma_device_type_loopback
                                                              : ma_device_type_capture);
    cc.sampleRate = kSampleRate;
    cc.periodSizeInMilliseconds = capPeriodMs;
    cc.periods = 2;
    cc.dataCallback = capCallback;
    cc.capture.pDeviceID = &capId;
    cc.capture.format = ma_format_f32;
    cc.capture.channels = kInCh;
    cc.capture.shareMode = g_capLoopback ? ma_share_mode_shared
                                         : (g_cfg.captureExclusive ? ma_share_mode_exclusive
                                                                   : ma_share_mode_shared);
    cc.wasapi.usage = ma_wasapi_usage_pro_audio;
    memset(&g_capDev, 0, sizeof(g_capDev));   // v3.8: g_capDev is file-scope (watchdog)
    bool capExclusive = false;
    ma_result cr = ma_device_init(&ctx, &cc, &g_capDev);
    if (cr == MA_SUCCESS) {
        capExclusive = (cc.capture.shareMode == ma_share_mode_exclusive);
        g_capIsExcl  = capExclusive;
    } else if (g_capLoopback) {
        // v9.4.0: no exclusive fallback exists for a loopback source
        // (there is no exclusive loopback in Windows) -- a failure here is
        // the endpoint itself; report it straight, no shared-mode retry.
        tlog( "[twinspeak] output-as-source open FAILED: %s -- the render endpoint refused the\n"
                "                            loopback read (busy format change, endpoint disabled?); check --list\n",
                ma_result_description(cr));
        return 1;
    } else if (g_cfg.captureExclusive) {
        tlog( "[twinspeak] capture EXCLUSIVE refused (%s) -- falling back to shared\n",
                ma_result_description(cr));
        cc.capture.shareMode = ma_share_mode_shared;
        cr = ma_device_init(&ctx, &cc, &g_capDev);
    }
    if (cr != MA_SUCCESS) {
        tlog( "[twinspeak] capture init failed: %s\n", ma_result_description(cr));
        return 1;
    }

    // v4.0: the REAL negotiated device period per leg feeds the ring floor
    // and the gated-drop line. v9.0.1: WASAPI only -- the constant request
    // is kOutPeriodFrames; the driver's alignment pass keeps the final say.
    for (int i = 0; i < 4; ++i) {
        if (g_leg[i].disabled) { g_periodFrames[i] = 0; continue; }   // v8.4.0: no device
        g_periodFrames[i] = g_leg[i].dev.playback.internalPeriodSizeInFrames
                          ? (size_t)g_leg[i].dev.playback.internalPeriodSizeInFrames
                          : (size_t)kOutPeriodFrames;
    }
    g_capPeriodFrames = g_capDev.capture.internalPeriodSizeInFrames
                      ? (size_t)g_capDev.capture.internalPeriodSizeInFrames
                      : (size_t)(capPeriodMs * (kSampleRate / 1000));
    if (g_capPeriodFrames == 0) g_capPeriodFrames = 192;   // v8.1.0: informational only

    // v8.1.0: THE STRIPPED PATH -- there are no out rings and no targets.
    // Each leg's ONLY buffer is its raw fan-out ring: capacity = the delay +
    // generous capture-jitter headroom; the delay itself is a silence
    // PREFILL (bit-exact, sequence-less). Capture excess evicts oldest at
    // the cap (counted in rawDrop, ledger-true); a device shortfall plays
    // silence (counted in und). Nothing manages depth.
    for (int i = 0; i < 4; ++i) {
        Leg& L = g_leg[i];
        if (L.disabled) continue;   // v8.4.0: an empty rear leg owns no ring
        const float delayMs = (i == 0) ? g_cfg.delay1Ms
                          : (i == 1) ? g_cfg.delay2Ms
                          : g_cfg.offset3Ms;           // v8.4.0: the rears' own knob (v8.4.11: ONE rear leg)
        // v9.6.0: the anchor/alpha math moved into legUpdateServoTuning
        // (called by initLegDevice on every open -- see the ANCHOR
        // RECONCILIATION note there); devPeriodFr is no longer needed here.
        L.delayFrames = (size_t)((double)kSampleRate * delayMs / 1000.0);
        L.delayMs     = delayMs;
        // v9.5.1: 200 ms over the delay -- the 512 fr servo floor + a
        // full burst of jitter headroom must fit below the cap.
        L.raw.init(L.delayFrames + (size_t)(kSampleRate / 1000 * 200), kInCh);
        L.raw.pushSilence(L.delayFrames);   // the delay: bit-exact, seq-less
        L.prefillRemaining = L.delayFrames; // v6.4 lineage: prefill carries no sequence
        // v9.0.1: lastBlock/lastN/haveLast stay inert (the KS lapse guard's
        // re-prime is gone with the backend) -- nothing to size, nothing
        // to clear.
        // v7.0.1: every clock the ledger reads is PER RUN. A restart used to
        // inherit captured/popped, putting the tick anchor in mismatched
        // capture-sequence spaces (per leg!). Zeroed HERE, on the main
        // thread, before any device thread exists.
        L.captured.store(0, std::memory_order_relaxed);
        L.popped.store(0, std::memory_order_relaxed);
        L.rawDrop.store(0, std::memory_order_relaxed);
        L.und.store(0, std::memory_order_relaxed);
        L.firstSwitchUs.store(0, std::memory_order_relaxed);   // v7.1.5 start align
        L.relandPending = false;                                       // v8.4.14: fresh run, nothing pending
        L.syncDrops = 0;                                               // (per run, like the clocks)
        L.syncPads  = 0;
        L.lastBiteMs   = 0;                                            // v8.4.11/8.4.12: the bite + depth-guard clocks
        L.wardenDrops  = 0;
        L.wardenPads   = 0;
        L.depthDrops   = 0;
        L.padBudget    = 0;                                            // v8.4.19: no pad pending on a fresh run
        L.biteDue      = 0;                                            // v8.4.21: no armed drift bite either
        L.biteForced   = false;
    // v9.6.0: the new Leg fields the switch owns (per run, like the clocks):
    L.pktSteerFr   = 0;
    L.lastSteerMs  = 0;
    L.parkFadeOut  = 0;
    L.wasYieldedFade = false;
    L.reopenFadeFr = 0;
    L.holdFills    = 0;
    L.holdValid    = false;
    for (int c = 0; c < kOutCh1; ++c) L.lastOut[c] = 0.0f;
        L.pktBiasPpm   = 0.0;                                          // v9.5.4 servo v3: the integrator starts cold
        L.pktDepthEma2 = -1.0;                                         // v9.5.5 servo v5: the slow EMA reseeds too
        L.pktPiI       = 0.0;                                          // v9.5.5 servo v5: the PI integrator starts cold
        L.pktAppliedPpm = 0.0;                                         // v9.5.5 servo v5: the applied trim starts at zero
        // v6.6.9: the bit-zero fast-path gate, frozen at start (the pumps
        // that froze it at pump-start are gone).
        L.zeroFast = (i == 0)
            ? (g_cfg.gainL > 0.0f && g_cfg.gainR > 0.0f && g_cfg.gainLfe > 0.0f
               && (!g_centerFold || g_cfg.gainCenter > 0.0f)
               && (!g_rearFold || (g_cfg.gainRl > 0.0f && g_cfg.gainRr > 0.0f
                                   && g_cfg.gainSl > 0.0f && g_cfg.gainSr > 0.0f)))   // v8.4.26/28: the rear + surround fold terms
            : (i == 1)
            ? (g_ceq.on ? true : g_cfg.gainCenter >= 0.0f)
            : (g_cfg.gainRl >= 0.0f && g_cfg.gainRr >= 0.0f); // v8.4.11: the one rear leg, both sides (g * 0 == 0, always)
    }

    // ---------------- v3.8 COM volume layer (setup on the main thread) -----
    // Before any device starts: resolve the cable's playback endpoint, seed
    // the volume atomics, resolve + force 100%/unmuted the out pins. The
    // watcher takes over both jobs once the devices run.
    const bool comOK = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    if (g_cfg.volumeFollow) {
        // v9.5.1: the needle cascade is TWO long -- volume_endpoint is
        // retired (field-directed: "hardcode volume control to come from
        // the cable_input itself"): input_device's own render endpoint
        // is THE volume endpoint, then the generic cable match. If both
        // miss, logRenderEndpoints() prints every render endpoint Windows
        // has (with state) so the exact cable name is visible.
        std::string volNeedles[2];
        int nN = 0;
        volNeedles[nN++] = g_cfg.inputDevice;
        volNeedles[nN++] = "virtual audio cable";
        for (int k = 0; k < nN && !g_srcVol; ++k) {
            bool dup = false;
            for (int j = 0; j < k; ++j)
                if (lower(volNeedles[j]) == lower(volNeedles[k])) dup = true;
            if (dup) continue;
            g_srcVol = findRenderEndpointVolume(volNeedles[k], &g_srcVolName);
        }
        if (g_srcVol) {
            float v = 1.0f; BOOL m = FALSE;
            if (SUCCEEDED(g_srcVol->GetMasterVolumeLevelScalar(&v)))
                g_vol.store(v, std::memory_order_relaxed);
            if (SUCCEEDED(g_srcVol->GetMute(&m)))
                g_volMuted.store(m != FALSE, std::memory_order_relaxed);
            g_volFollowLive.store(true, std::memory_order_relaxed);
        } else {
            logRenderEndpoints();   // v3.9: every render endpoint + its state
        }
    }
    // v8.4.22 THE UPMIX KILL SWITCH: the cable's playback endpoint runs its
    // SysFx chain (Speaker Fill et al) which spreads stereo app streams
    // INTO the phantom center the upmix guard hunts -- disable it at the
    // source, once per engine start, on the same needle cascade the volume
    // follow uses (volume_endpoint, then input_device, then the generic
    // cable match). Best effort and logged.
    if (g_cfg.volumeFollow) {
        std::string fxNeedles[2];
        int nFx = 0;
        fxNeedles[nFx++] = g_cfg.inputDevice;
        fxNeedles[nFx++] = "virtual audio cable";
        for (int k = 0; k < nFx; ++k) {
            bool dup = false;
            for (int j = 0; j < k; ++j)
                if (lower(fxNeedles[j]) == lower(fxNeedles[k])) dup = true;
            if (dup || fxNeedles[k].empty()) continue;
            disableEndpointSysFx(fxNeedles[k]);
        }
    }
    if (g_cfg.pinOutputs) {
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;   // v8.4.0: nothing to pin
            // v7.8.2: a boot-yielded leg holds no endpoint (its id was never
            // resolved) -- nothing to pin; the quiet re-grab re-pins with
            // the default-device guard (tryRestartLeg).
            if (g_leg[i].yielded.load(std::memory_order_relaxed)) {
                tlog("[twinspeak] out%d: leg RELEASED (boot yield) -- endpoint pin not applicable until it reopens\n", i + 1);
                continue;
            }
            // v7.6.3 THE DEFAULT-DEVICE GUARD: when a leg's endpoint IS the
            // current default playback device, its volume slider belongs to
            // the user -- engine start must never slam it to 100%/unmuted
            // (the field: "if the default playback device is either the
            // first output leg or second output leg, their volume must not
            // just get set to 100 once the engine starts"). The pin stays
            // UNRESOLVED -- the watcher has nothing to enforce on it -- and
            // yield_default releases this leg's DAC within a health tick;
            // the yield-release reopen re-pins once the default has moved
            // away, and the pin then writes like any other.
            if (isDefaultRenderEndpointId(g_leg[i].id.wasapi)) {
                tlog("[twinspeak] out%d: endpoint IS the default playback device -- volume left alone (no 100%% pin)\n", i + 1);
                continue;
            }
            g_pin[i].id = g_leg[i].id.wasapi;
            g_pin[i].vol = endpointVolFromIdString(g_leg[i].id.wasapi);
            if (g_pin[i].vol) {
                g_pin[i].vol->SetMasterVolumeLevelScalar(1.0f, nullptr);
                g_pin[i].vol->SetMute(FALSE, nullptr);
            }
        }
    }

    // v3 start order (v8.1.0): capture FIRST, playbacks last -- the raw
    // rings hold real audio before the devices open their mouths (no startup
    // underrun). out2_first still orders the DEVICE starts (center first).
    if (ma_device_start(&g_capDev) != MA_SUCCESS) {
        tlog( "[twinspeak] capture start failed\n");
        return 1;
    }
    // v8.1.0: no pumps to start -- the switches pull from the raw rings.
    Sleep(30);   // let capture fill both raw rings with real audio

    // v7.1.5 START AT THE ANCHOR (half ONE of two -- half two, the start
    // STAGGER align, follows the device starts below): the Sleep(30) gap +
    // the render devices' start latency let the capture side pile REAL
    // frames on top of the prefill -- playback then opened ~10 ms behind
    // and the per-callback settle trim spent its first corrections shaving
    // that backlog (the field: "a ~10ms delay every time I start/restart
    // that eventually gets readjusted"). The excess is trimmed HERE, before
    // either leg starts: the first buffer opens at the target latency and
    // the settle trim stays a safety net. Same discardOldest semantics as
    // the per-callback trim (front-out bit-exact skip; the discarded
    // frames' sequence numbers are consumed with them).
    for (int li = 0; li < 4; ++li) {   // v8.4.0: the rears trim their backlog too
        Leg& SL = g_leg[li];
        if (!SL.raw.cap) continue;                     // ring not built
        const long long level = (long long)SL.raw.count();
        if (level > (long long)(SL.delayFrames + SL.anchorFrames)) {
            // v9.6.4: the trim is bounded by the QUIET HEAD (the align's
            // own rule): pre-playback the head is normally pure prefill,
            // but a slow device open that let the ring lap its cap has
            // already evicted oldest -- the head is then CONTENT, and an
            // unbounded trim ate it (leg1's "no offset at all" whenever
            // the Realtek opened slow). Clip to what is bit-zero at the
            // head plus the remaining prefill; the residue rides as depth
            // the servo drains, never as a skip through a note.
            long long want = level - (long long)SL.delayFrames - (long long)SL.anchorFrames;
            const long long headRoom = (long long)SL.prefillRemaining
                                     + (long long)SL.raw.quietHead((size_t)want
                                                                   + SL.prefillRemaining);
            if (want > headRoom) want = headRoom;
            if (want > 0) {
                const size_t dropped =
                    SL.raw.discardOldest((size_t)want);
                // v9.6.5: NO prefillRemaining spend here -- the v6.4
                // SELF-CANCELLATION is the ledger's exactness (see the
                // start align); v9.6.4's decrement was a double-spend
                // that surfaced as a phantom drift offset.
                tlog("[twinspeak] leg%d sync     : start trim: dropped %llu fr of pre-playback backlog -- the first buffer opens at the delay anchor\n",
                     li + 1, (unsigned long long)dropped);
            }
        }
    }

    // v8.4.1: no center device = no chime (the signature rides out2 only);
    // arming it with leg2 disabled would just never play.
    if (!g_leg[1].disabled)
        // v9.1.8: the boot chime no longer arms here -- leg1's device
        // thread arms it after 400 ms of SERVED callbacks (the device open,
        // the DAC clocked, the amp fed; the old boot-time arm was consumed
        // by the device-open black hole before sound ever came out).
        g_chimeBootWait.store(true, std::memory_order_release);
        g_chimeBootServed = 0;

    // (v9.0.1: the v6.3 KS pacing-thread start note is gone with the backend
    // -- ma_device_start applies to every leg.)
    // v7.8.2: a boot-yielded leg has no device to start -- count it as
    // success; the quiet re-grab (tryRestartLeg) starts it when it reopens.
    // v8.4.0: one generic pass over the open order -- center first when
    // out2_first, then the mains, then the rears; a disabled leg has
    // nothing to start, success by design.
    {
        ma_result sAll = MA_SUCCESS;
        for (int oi = 0; oi < 4; ++oi) {
            const int i = openOrder[oi];
            Leg& L = g_leg[i];
            if (L.disabled || L.yielded.load(std::memory_order_relaxed)) continue;
            if (ma_device_start(&L.dev) != MA_SUCCESS) sAll = MA_ERROR;
        }
        if (sAll != MA_SUCCESS) {
            tlog( "[twinspeak] playback start failed\n");
            return 1;
        }
    }

    // v7.1.5 START AT THE SAME INSTANT (half two of the start-latency fix) --
    // the start trim above fixed the RING backlog, but the two output devices
    // also begin EATING their prefills when THEIR start call lands, and the
    // calls land a few ms apart (v9.0.1: plain ma_device_start calls now).
    // A start stagger shifts that leg's WHOLE stream: the early leg stays
    // early by the gap, the ledger reads a FLAT drift (baseline + gap) from
    // the first real frame, the 5..9 s baseline calibration absorbs the gap
    // and the warden never sees it -- the field heard it as "there is still
    // latency between the legs on every start/apply+restart". So: wait for
    // both legs' first buffer switch (the moment each DAC began eating --
    // stamped in bufferSwitchFill), then replay-pad the EARLY leg by exactly
    // the gap. Both streams then open on the same instant, the ledger starts
    // ON the calibrated baseline, and no settle correction ever fires. The
    // pad rides the ring level, so it is clamped under the per-callback trim
    // line (target + burst + period) -- a larger gap is padded as far as is
    // safe and the log says so. Everything lands inside the silence prefill
    // window (guarded), so the filler is literal silence, never a repeat.
    if (g_cfg.clockSync) {
        // v8.4.0: the align generalizes to every LIVE leg (a disabled rear
        // is out of the game by design; a boot-yielded leg aligns itself on
        // its quiet reopen). Wait for every participant's first buffer
        // switch, then align them ALL to the earliest one.
        const unsigned long long alignT0 = GetTickCount64();
        for (;;) {
            bool all = true;
            for (int i = 0; i < 4; ++i) {
                if (g_leg[i].disabled) continue;
                if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
                if (g_leg[i].popped.load(std::memory_order_acquire) == 0) { all = false; break; }
            }
            if (all) break;
            // v9.6.4: 250 ms -> 2000 ms. The old give-up window was sized
            // for a local DAC; a slow USB open (the field's combo-jack
            // center) takes its first callback hundreds of ms later, the
            // align declared "skipped" and EVERY leg's stagger rode -- the
            // "very inconsistent delays on every start" signature. 2 s
            // covers the USB enumeration path (a dead leg is still watchdog
            // territory -- this loop only waits for first switches).
            if (GetTickCount64() - alignT0 > 2000) break;
            Sleep(1);
        }
        unsigned long long fs[4] = { 0, 0, 0, 0 };
        int nPart = 0;
        bool missing = false;
        for (int i = 0; i < 4; ++i) {
            if (g_leg[i].disabled) continue;
            if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;   // released legs hand in nothing
            fs[i] = g_leg[i].firstSwitchUs.load(std::memory_order_acquire);
            if (fs[i]) ++nPart; else missing = true;
        }
        if (missing || nPart < 2) {
            tlog("[twinspeak] start align  : a leg never handed in its first buffer switch within 2 s (dead,\n"
                 "                            released, or a USB open still enumerating) -- alignment skipped for\n"
                 "                            the legs that DID start (each leg's own servo owns it from here; the\n"
                 "                            delay knobs are untouched either way)\n");
        } else {
            int ref = -1;
            for (int i = 0; i < 4; ++i)
                if (fs[i] && (ref < 0 || fs[i] < fs[ref])) ref = i;
            for (int i = 0; i < 4; ++i) {
                if (i == ref || !fs[i]) continue;
                const long long gapUs = (long long)fs[i] - (long long)fs[ref];
                if (gapUs <= 0) continue;               // within one frame of the reference
                long long gapFr = (gapUs * (long long)kSampleRate + 500000) / 1000000;
                // v8.1.0: the replay-pad is GONE. A leg that began eating
                // later holds ~gapFr frames more in its raw ring -- skipping
                // them oldest-first (bit-exact, ledger-true) puts every
                // stream at the same depth, so all legs open their stream on
                // the same instant.
                // v9.6.4 THE QUIET-HEAD BOUND (the v8.1.0 clip was depth-
                // difference -- the KNOBS' own difference in disguise, and
                // both of its failure modes hit the field at once: with the
                // reference the DELAYED leg (delay1_ms high) the late leg's
                // "excess" was NEGATIVE, the align silently declined, and
                // the center kept its whole start stagger as a permanent
                // offset; with the reference the EARLY leg the same clip
                // let the skip run PAST the prefill into real content --
                // leg1's offset consumed whole, "no offset at all"). The
                // skip is now bounded by what is actually inaudible on THIS
                // leg: its remaining PREFILL SILENCE plus any bit-zero
                // content behind it (Ring::quietHead scans the head run).
                // A knob can never inflate the bound and a note can never
                // be eaten; the delay/offset differences stay configured.
                Leg& T = g_leg[i];
                bool clipped = false;
                // v9.6.5: TWO bounds. (1) the QUIET HEAD -- the bit-zero
                // run at the ring's own head (Ring::quietHead; the
                // un-popped prefill IS that silence, so one scan covers
                // both). (2) THE FLOOR -- the ring may never dip below
                // delayFrames + anchorFrames, the very depth the pop
                // floor and the servo hold: a skip through the prefill
                // spends the silence the floor exists to keep, and
                // (before v9.6.5's total floor in the pump) it dropped
                // the ring into the sub-floor hole where an engaged
                // servo bled the whole delay away. The v9.6.4 bound
                // double-counted the prefill (prefillRemaining + a scan
                // that already sees it) and had NO floor cap at all --
                // the 40 fr skip on a 3072 fr prefill with a thin
                // backlog was exactly the field's entry. The residual
                // (a stagger that will not fit the quiet head above
                // the floor) rides to the delay-neutral steer.
                const long long headRoom = (long long)T.raw.quietHead(
                    (size_t)gapFr + T.prefillRemaining);
                const long long floorRoom = (long long)T.raw.count()
                                          - (long long)T.delayFrames
                                          - (long long)T.anchorFrames;
                long long bound = headRoom;
                if (floorRoom < bound) bound = floorRoom;
                if (gapFr > bound) { gapFr = bound; clipped = true; }
                if (gapFr > 0) {
                    // v9.6.5: the seqTail LEDGER KEEPS ITS v6.4
                    // SELF-CANCELLATION: discardOldest advances seqTail
                    // through the skipped prefill (which carries no
                    // sequence), and prefillRemaining is deliberately
                    // NOT spent here -- the pop path then skips that
                    // much seqTail on real frames, and the two cancel
                    // exactly (seqTail == the real stream position).
                    // v9.6.4 "fixed" this into a double-spend and every
                    // skip showed up as a phantom offset in the drift
                    // meter (the field's +64.9 = the 64 ms knob phantom
                    // + this 0.83 ms). prefillRemaining is seqTail
                    // credit ONLY -- the pop floor reads ring depth.
                    T.raw.discardOldest((size_t)gapFr);
                    tlog("[twinspeak] start align  : leg%d began eating %lld us after leg%d -- skipped %lld fr\n"
                         "                            (%.2f ms)%s of its quiet head above the delay floor so\n"
                         "                            every leg opens its stream on the same instant (bit-exact,\n"
                         "                            ledger-true)\n",
                         i + 1, gapUs, ref + 1, gapFr,
                         (double)gapFr * 1000.0 / (double)kSampleRate,
                         clipped ? " (clipped to the quiet head above the floor)" : "");
                } else {
                    tlog("[twinspeak] start align  : leg%d stagger %lld us vs leg%d, but its quiet head is\n"
                         "                            spent -- the stagger rides as configured (the sync\n"
                         "                            servo absorbs it; the delay knobs are untouched)\n",
                         i + 1, gapUs, ref + 1);
                }
            }
        }
    }

    // v3.8: volume/pin watcher -- 25 ms volume poll, 2 s output pin re-check.
    HANDLE hWatch = (g_cfg.volumeFollow || g_cfg.pinOutputs)
                  ? CreateThread(nullptr, 0, volumeWatchThread, nullptr, 0, nullptr)
                  : nullptr;
    // v6.5.2 power guard: the WM_POWERBROADCAST listener must exist before
    // the health loop starts -- a sleep landing right after start is still
    // caught. The thread only flips flags; every reopen stays on the
    // health-loop thread that owns the devices.
    HANDLE hPower = g_cfg.powerGuard
                  ? CreateThread(nullptr, 0, powerThread, nullptr, 0, nullptr)
                  : nullptr;
    (void)hPower;

    // v6.2 BACKGROUND: detach BEFORE the banner -- a failure above already
    // returned with the console intact; from here the run is good and the
    // banner/logs go to twinspeak.log next to the ini (everything funnels
    // through stdout/tlog, so one freopen is the whole mechanism).
    // Stop a background run: taskkill /IM twinspeak.exe
    if (!guiMode && g_cfg.background && !fgForce) {   // v6.6.0: never detach under the GUI
        size_t ds = iniPath.find_last_of("\\/");
        std::string logPath = (ds == std::string::npos)
                            ? std::string("twinspeak.log")
                            : iniPath.substr(0, ds + 1) + "twinspeak.log";
        tlog("[twinspeak] background    : on -- logging to %s; console detaches now.\n"
               "            stop with:  taskkill /IM twinspeak.exe   (--foreground keeps the console for one run)\n",
               logPath.c_str());
        fflush(stdout);
        FILE* lf = freopen(logPath.c_str(), "w", stdout);
        if (lf) {
            g_logToFile = true;                  // health line: \n not \r, every 10 s
            freopen(logPath.c_str(), "a", stderr);
            FreeConsole();
        } else {
            tlog("[twinspeak] background    : could not open the log file -- staying in the foreground\n");
        }
    } else if (!guiMode && g_cfg.background && fgForce) {
        tlog("[twinspeak] background    : on in the ini, overridden by --foreground -- keeping the console\n");
    }

    tlog("[twinspeak] v%s         : BIT-EXACT ASIO-strict engine -- the audio path is memcpy; twinspeak\n",
           TWS_VERSION);   // v7.9.0: the banner carried a stale v7.1.19 literal
    tlog("                            never resamples and never shifts pitch. Center isolation: out2 carries ONLY ch3.\n");
    tlog("[twinspeak] backend        : %s\n", ma_get_backend_name(ctx.backend));
    tlog("[twinspeak] capture        : \"%s\"  8ch @ %u Hz | %s | delivery ~%.1f ms (fixed 4 ms request, v8.1.0)%s\n",
           capName.c_str(), kSampleRate,
           capExclusive ? "EXCLUSIVE direct pin" : "shared",
           g_capPeriodFrames * 1000.0 / kSampleRate,
           g_capLoopback ? " | SOURCE = this render endpoint (one-way loopback read; volume native; no echo)"
                         : "");
    if (!capExclusive && g_cfg.captureExclusive && !g_capLoopback)   // v9.4.0: never in output-as-source
        tlog( "[twinspeak] capture hint   : exclusive was refused -- the pin is held by the engine or the\n"
                        "            Line 1 port driver is WaveCyclic. The direct WaveRT capture path\n"
                        "            needs the WaveRT port driver selected in the VAC Control Panel.\n");
    tlog("[twinspeak] clock sync     : v8.1.0 THE STRIPPED PATH -- a shortfall plays SILENCE (counted,\n"
           "                            'short'), capture excess evicts OLDEST at the raw cap (counted,\n"
           "                            'evict'). No replay queue, no rate state, nothing bends pitch: the\n"
           "                            WASAPI event paces it all. v8.4.20 THE REFERENCE IS LEG1 AGAIN:\n"
           "                            the mains are an existing hardware device with a real crystal --\n"
           "                            the slaves sync their UNDELAYED boundaries to it (each leg\n"
           "                            subtracts its own delay), and LEG1's ring depth is owned by its\n"
           "                            own guard at the device-buffer anchor (v8.4.18: 2 x the\n"
           "                            negotiated period, 4.0 ms on the field's WASAPI legs).\n"
           "                            v8.4.11/16/17 THE WARDEN BITE, BITE-ONLY: the 16-frame nudge is\n"
           "                            RETIRED (it chased the two rings' capture-burst phase jitter ten\n"
           "                            skips a second -- the center crackle); a leg 5 ms over its anchor\n"
           "                            drops 240 frames, a leg 5 ms under pads 240 held frames, at most\n"
           "                            one bite per 2 s -- at realistic ppm rates, one gentle correction\n"
           "                            every many minutes.\n"
           "                            v8.4.12 THE DEPTH GUARD: the master's ring depth is pinned to a 10 ms\n"
           "                            anchor (past a 5 ms dead-band, the same warden pacing) -- a capture\n"
           "                            burst's bloat is DRAINED, never kept, and the slaves follow through\n"
           "                            the sync loop; reopens land delay-corrected; no re-latch anywhere.\n"
           "                            v8.4.13 NO BASELINE: the servo's error IS the measured offset -- the\n"
           "                            settled latch (an acceptance path) is retired; the settle gate is a\n"
           "                            startup hush only; nothing is ever blessed as the new truth.\n"
           "                            v8.4.15 THE DELAY-NEUTRAL METRIC: each leg's own delay is subtracted\n"
           "                            from its boundary before the diff (err = (depth2-delay2) -\n"
           "                            (depth1-delay1)) -- a delay on one leg can never drag the others;\n"
           "                            and a STARVED leg is never reopened (only a thread that stopped\n"
           "                            switching entirely is).\n");
    tlog("[twinspeak] packet mode   : %s -- every leg measures its ring depth EVERY packet and trims\n"
           "                            its playout ratio to hold it at delay + anchor + %d fr floor (err = depth -\n"
           "                            delay - anchor - floor; the v9.5.5 PI + slew servo, <= 0.2 ppm/period\n"
           "                            near target -- a sub-0.1%% rate bend, the Adesso-class clock sink never\n"
           "                            dries the ring, no warden bite, no skip). trim = 0 on a matched clock\n"
           "                            rides the BIT-EXACT path unchanged; a non-48k endpoint re-opens AT its\n"
           "                            native rate and the ENGINE resamples 48k -> device rate (Hermite 4-point).\n"
           "                            v9.6.0: the slave legs' servo TARGET tracks leg1's boundary (the\n"
           "                            delay-neutral cross-leg steer, +-240 fr, through the same PI + slew\n"
           "                            discipline -- a rate bend, never a skip); a starvation break HOLDS the\n"
           "                            last mixed frame (never a silence hole); the anchor follows the REAL\n"
           "                            negotiated geometry on every (re)open; the EMAs are time-normalized\n"
           "                            per leg (1 s / 8 s of REAL time at any period).\n",
           g_cfg.packetMode ? "ON (v9.5.0 default)" : "OFF (packet_mode = off -- the v9.4.0 warden discipline)",
           (int)kPktFloorFr);
    tlog("[twinspeak] drift warden  : %s -- frame-interval ledger: every captured frame is stamped, every\n"
           "                            real frame that crosses a leg's play boundary advances that leg's stream\n"
           "                            position, and the health line's 'drift' column is the measured inter-speaker\n"
           "                            offset (no clock involved -- pure frame arithmetic; your delay1_ms/delay2_ms\n"
           "                            is inside it -- at delay1_ms = 60 it reads about -65, and that IS the\n"
           "                            alignment, not a fault). The baseline (your delay calibration included) is\n"
           "                            averaged ~5-9 s after boot and re-arms after any reopen. v8.1.0: MEASUREMENT\n"
           "                            ONLY -- no skip, no pad, no correction; it LOGS when the drift leaves the\n"
           "                            %+.0f ms band for 3 s and the ears decide. v8.4.7: the INTER-LEG drift is\n"
           "                            now slowly synced away (out2/out3 hold their offset to out1 -- see clock\n"
           "                            sync above; v8.4.11: the warden bite corrects creep, never accepts it);\n"
           "                            the cable clock itself stays measurement-only.\n",
           g_cfg.driftGuard ? "ON" : "observe-only (drift_guard = off)", g_cfg.driftCorrectMs);
    tlog("[twinspeak] power guard   : %s -- suspend parks the legs, resume rebuilds only what DIED\n"
           "                            (v9.6.0: a capture or leg whose heartbeat survived the sleep is\n"
           "                            live -- no rebuild, no gap), and any leg consuming beyond +-10%%\n"
           "                            for 2 s is reopened fresh. v9.6.0: the CAPTURE has its own watchdog\n"
           "                            now (a stale heartbeat with ACTIVE source sessions = the thread is\n"
           "                            gone -> reopen by name; a silent source legitimately stops\n"
           "                            heartbeating and is left alone).\n",
           g_cfg.powerGuard ? "ON" : "OFF (power_guard = off -- v6.5.1 behavior)");
    tlog("[twinspeak] leg1 (mains)   : \"%s\" | %s | period %u fr x%u (the constant request)\n",
           n1.c_str(),
           g_leg[0].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
           g_leg[0].isExclusive ? "EXCLUSIVE" : "shared",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    // v9.6.1 THE AUDIO CLOCK banner line: the configured reference, resolved
    // against the real boot state (a missing leg falls back to leg1 with the
    // note -- the resolver's decision is printed, not just the ini value).
    {
        const int acr = audioClockRef();
        const char* acName = (acr < 0) ? "off"
                          : (acr == 0) ? "leg1" : (acr == 1) ? "leg2" : "leg3";
        tlog("[twinspeak] audio clock   : %s -- every OTHER enabled leg syncs its play boundary to this\n"
             "                            leg (the field's proven master: the Realtek, the reference the\n"
             "                            delays are measured against). The sync is delay-compensated --\n"
             "                            each leg's own delay_ms/offset3_ms rides INSIDE the metric, so\n"
             "                            your alignment offsets are the truth being preserved, never\n"
             "                            ground away -- and it works in BOTH packet mode (the rate-bend\n"
             "                            steer) and warden mode (syncToFirst's bites/pads). A missing or\n"
             "                            disabled reference leg falls back to leg1 (off = every leg\n"
             "                            independent).%s\n",
             acName,
             (acr >= 0 && acr != g_cfg.audioClock)
                 ? " [NOTE: the ini's audio_clock leg is missing/disabled -- leg1 took the duty]" : "");
    }
    tlog("[twinspeak] route out1     : FL = %.2f*ch1 + %.2f*ch4(LFE) | FR = %.2f*ch2 + %.2f*ch4(LFE)\n"
         "                            the output is STEREO L+R only (the second mask -- no channel\n"
         "                            conversion anywhere downstream, no upmix risk by construction)\n"
         "                            v9.6.0: every ch4 (LFE) fold term runs through THE PSYCHOACOUSTIC\n"
         "                            CHAIN, hardcoded (the Equalizer APO recipe): HP 42 Hz x2 Q 0.707\n"
         "                            (24 dB/oct -- the small driver never flaps on sub-bass it cannot\n"
         "                            move) + PK 60 Hz +3.0 dB Q 1.4 + PK 90 Hz +2.0 dB Q 1.4 (the\n"
         "                            missing-fundamental boosts -- the brain reconstructs the 30-40 Hz\n"
         "                            the HP removed) + PK 125 Hz -2.0 dB Q 2.0 (the cabinet-resonance\n"
         "                            scoop) -- no frequency folds into a harmonic mess; always on,\n"
         "                            every LFE site (leg1's fold + leg4's fold to leg2/leg3)\n"
         "                            + the rear fold (SL onto L, SR onto R at gain_rl/gain_rr) when\n"
         "                            leg3 is EMPTY (v8.4.26, the matrix-encoding effect, no delay)\n"
         "                            + the universal 20 Hz @ 0.1%% keep-alive on FL/FR (v8.4.5, every gap)\n",
         g_cfg.gainL, g_cfg.gainLfe, g_cfg.gainR, g_cfg.gainLfe);
    // v8.5.1: the surround bass restore's banner -- the wide fold's own
    // patch, printed right under the out1 route it rides.
    if (g_rearFold) {
        if (g_sbeq.on)
            tlog("[twinspeak] route out1     : surround bass ON -- peaking %.0f Hz %+.1f dB Q %.2f on ch5/ch6 (SL/SR),\n"
                 "                            taken from the ORIGINAL samples BEFORE the wide fold applies the\n"
                 "                            phase trick: the trick's inverted half-gain cross dips the surround's\n"
                 "                            own bass ~6 dB at the seat (the hollow sound) -- the boost hands some\n"
                 "                            back first (raise surround_bass_gain toward 6 to fully even it;\n"
                 "                            surround_bass = off restores the bit-exact fold)\n",
                 g_sbeq.f0, g_sbeq.gainDb, g_sbeq.q);
        else
            tlog("[twinspeak] route out1     : surround bass off -- the wide fold is bit-exact (surround_bass = off)\n");
    }
    tlog("[twinspeak] leg2 (center)  : \"%s\" | %s | period %u fr x%u (the constant request)\n",
           n2.c_str(),
           g_leg[1].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
           g_leg[1].isExclusive ? "EXCLUSIVE" : "shared",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    // v8.4.11: the rear leg's banner -- present only when a device is set.
    if (!g_leg[2].disabled) {
        tlog("[twinspeak] leg3 (rears)   : \"%s\" | %s | period %u fr x%u (the constant request)\n",
               g_leg[2].name.c_str(),
               g_leg[2].yielded.load(std::memory_order_relaxed) ? "RELEASED (boot yield)" :
               g_leg[2].isExclusive ? "EXCLUSIVE" : "shared",
               (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);
    }
    tlog("[twinspeak] route out3     : L = %.2f*ch7 (cable RL) + %.2f*ch5 (cable SL, the v8.4.6 side fold)\n"
               "[twinspeak] route out3     : R = %.2f*ch8 (cable RR) + %.2f*ch6 (cable SR, side fold) -- ONE rear\n"
               "[twinspeak] route rears    : device carries both rears (v8.4.11), each lane masked BY ITSELF (an\n"
               "[twinspeak] route rears    : all-zero lane mutes its own output's term; the mix skips only when ALL\n"
               "[twinspeak] route rears    : FOUR lanes are zero) + the universal 20 Hz @ 0.1%% keep-alive; an\n"
               "[twinspeak] route rears    : unconfigured rear leg = silent by design (empty device = empty out; the\n"
               "[twinspeak] route rears    : rears AND sides ride ONLY here)\n",
               g_cfg.gainRl, g_cfg.gainRl, g_cfg.gainRr, g_cfg.gainRr);
    // v8.4.1: the route banner tells the truth for BOTH shapes -- a live
    // out2 (ch3 on its own device) and the fold (leg2 EMPTY, ch3 onto FL/FR).
    if (g_centerFold) {
        tlog("[twinspeak] route out2     : EMPTY -- no center device; ch3 (center) FOLDS onto out1's FL/FR at\n"
             "                            gain_center %.2f, the LFE fold's pattern (the output is stereo L+R).\n",
             g_cfg.gainCenter);
        tlog("[twinspeak] route out2     : center EQ idle -- it is out2-only and out2 is EMPTY; the fold is the\n"
             "                            virtual center (v9.1.1: crosstalk cancellation + the HRTF convolution,\n"
             "                            the same shaped sum on both mains)\n");
    } else {
        tlog("[twinspeak] route out2     : L = R = %.2f*ch3(center) ONLY -- the mask isolates ch3 for this device alone\n"
               "[twinspeak] route out2     : (out2 is NOT a clone of the program audio) + %.0f Hz @ %.2f%% keep-alive\n",
               g_cfg.gainCenter, g_kaHz, g_kaGain * 100.0f);
        if (g_ceq.on)
            tlog("[twinspeak] route out2     : center EQ ON -- peaking %.0f Hz %+.1f dB Q %.2f on ch3 (dialogue boost;\n"
                   "                            a KS/WaveRT leg bypasses every system APO, so the boost lives here)\n",
                   g_ceq.f0, g_ceq.gainDb, g_ceq.q);
        else
            tlog("[twinspeak] route out2     : center EQ off -- out2 is bit-exact\n");
    }
    // v9.1.4: the leg4 fold says its routing in the same banner voice
    if (g_lfeFoldLeg >= 0)
        tlog("[twinspeak] route leg%d    : + %.2f*ch4 (LFE) on BOTH outputs -- leg4's fold to this existing leg\n",
             g_lfeFoldLeg + 1, g_cfg.gainLfe);
    else if (!g_cfg.outputDevice4.empty())
        tlog("[twinspeak] route leg4     : idle -- output_device4 matches no playing leg (the fold targets\n"
             "                            existing legs only; leg1 is already covered by the built-in LFE fold)\n");
    // v6.3.1: the align line does the arithmetic -- both est paths and their
    // difference, with the trim direction spelled out. Same formula as
    // printLegDevice (ring + device lead + capture burst, delay included),
    // so the numbers match the per-leg device lines below.
    auto estPathOf = [&](int i) -> double {
        const Leg& L = g_leg[i];
        const double delayMsv = (double)L.delayFrames * 1000.0 / (double)kSampleRate;
        const ma_device* d = &L.dev;
        const double devMs = d->playback.internalPeriodSizeInFrames
            ? (double)d->playback.internalPeriodSizeInFrames * (double)d->playback.internalPeriods
              * 1000.0 / (double)d->playback.internalSampleRate : 0.0;
        return delayMsv + devMs;
    };
    const double ep1 = estPathOf(0), ep2 = g_centerFold ? 0.0 : estPathOf(1);   // v8.4.1: leg2 may be EMPTY
    if (g_centerFold)
        tlog("[twinspeak] align          : delay1 +%d ms -- out2 is EMPTY: no center leg to align (the center fold\n"
             "                            rides leg1's own path, bit-exact; delay2_ms is inert until leg2 returns)\n",
             (int)(g_cfg.delay1Ms + 0.5f));
    else {
        tlog("[twinspeak] align          : delay1 +%d ms, delay2 +%d ms -- bit-exact prefill delay; put it on the EARLY leg\n"
               "                            est path: leg1 ~%.1f ms vs leg2 ~%.1f ms (difference %+.1f ms with the\n"
               "                            current delay included -> %s). The S5's own\n"
               "                            amp latency is OUTSIDE the print -- the ear trims the last 1-2 ms.\n"
               "                            v6.5.9: the health log's 'devbuf' line re-prints this from the LIVE\n"
               "                            devices every 10 s (padding / exclusive buffer + raw).\n",
               (int)(g_cfg.delay1Ms + 0.5f), (int)(g_cfg.delay2Ms + 0.5f),
               ep1, ep2, ep1 - ep2,
               (ep1 - ep2) > 0.05 ? "leg1 arrives later -- raise delay2_ms" :
               (ep1 - ep2) < -0.05 ? "leg2 (center) arrives later -- raise delay1_ms" :
               "printed paths are EQUAL -- any offset left is device silicon");
    }
    // v9.6.6: the latency knob, printed once with its tradeoff so the
    // field can see what the ring is riding at and why.
    if (g_cfg.packetMode && !g_leg[0].disabled) {
        const double tgtMs = ((double)g_leg[0].anchorFrames + (double)kPktFloorFr)
                           * 1000.0 / (double)kSampleRate;
        tlog("[twinspeak] latency        : packet ring target = %.1f ms (latency_ms = %g; the depth the servo\n"
             "                            holds ABOVE each leg's delay prefill, clamped so the engaged span always\n"
             "                            fits). The v9.6.5 anchor was the device buffer + the burst floor (16 + 8\n"
             "                            = 24 ms); sim table vs the VAC's ~10.5 ms quanta: 16 ms = artifact-free,\n"
             "                            14 = ~19 fr/s held tails, 12 = ~23, 10 = ~50 (a 1-3 frame repeat at\n"
             "                            callback edges -- ~1 ms of repeated audio per second). Below ~10 the\n"
             "                            ring must bridge quanta the SOURCE controls (the VAC's own period) --\n"
             "                            lower the cable's cadence and the knob follows.\n",
             tgtMs, (double)g_cfg.latencyMs);
    }
    // v8.4.0: the rear legs' est paths against the mains -- trim
    // offset3_ms from this number (a rear that arrives EARLY takes the
    // offset).
    if (!g_leg[2].disabled) {
        const double ep3 = estPathOf(2);
        tlog("[twinspeak] align rears   : offset3 +%d ms -- the rear leg's bit-exact delay\n"
             "                            est path vs leg1: leg3 %+.1f ms (positive = the rear arrives later;\n"
             "                            trim the offset of a rear that arrives EARLY)\n",
             (int)(g_cfg.offset3Ms + 0.5f), ep3 - ep1);
    }
    if (g_centerFold)
        tlog("[twinspeak] route check    : out2 is EMPTY -- center (ch3) FOLDS onto out1's FL/FR at gain_center, the\n"
             "                            same mask protecting it; out1 plays ch1/ch2 + the LFE fold + the\n"
             "                            center fold; the rears (ch7/ch8) and the sides (ch5/ch6, the v8.4.6 fold)\n"
             "                            play ONLY on out3, devices permitting\n");
    else
        tlog("[twinspeak] route check    : center (ch3) plays ONLY on out2; out1 plays ONLY ch1/ch2 + the LFE fold;\n"
             "                            the rears (ch7/ch8) and the sides (ch5/ch6, the v8.4.6 fold) play ONLY on\n"
             "                            out3 when its device is set -- an EMPTY leg3 folds the surround onto\n"
             "                            out1's L/R (the v8.4.26 rear fold, no delay)\n");
    if (g_cfg.volumeFollow) {
        if (g_srcVol)
            tlog("[twinspeak] volume        : following \"%ls\" (the cable's playback side) -- now %.0f%%%s -- drives every leg\n",
                   g_srcVolName.c_str(), g_vol.load() * 100.0f,
                   g_volMuted.load() ? ", MUTED" : "");
        else
            tlog( "[twinspeak] volume        : no render endpoint matching \"%s\" (or \"virtual audio cable\") -- volume follow is OFF\n"
                            "            fix: set input_device to the cable's name (its render endpoint,\n"
                            "            e.g. \"CABLE Input\") -- that endpoint's own slider IS the master\n"
                            "            volume, and it must be ACTIVE in Windows sound settings\n"
                            "            (the full endpoint list with states was printed above this line)\n",
                    g_cfg.inputDevice.c_str());
    } else {
        tlog("[twinspeak] volume        : follow off (volume_follow = off)\n");
    }
    if (g_cfg.pinOutputs)
        tlog("[twinspeak] output pins   : every WASAPI leg's endpoint forced 100%%/unmuted -- re-checked every 2 s\n");
    tlog("[twinspeak] start order   : %s\n",
           g_leg[1].disabled ? "out2 is EMPTY -- leg1 opens first, the rears follow; the center rides the FL/FR fold" :
           "out2 (center) FIRST -- its device opens first; out1 follows (v9.5.1: the order is integrated)");
    tlog("[twinspeak] dac yield     : %s -- the leg whose device IS the Windows default render endpoint\n"
           "                            is released the same second (WASAPI device freed) so the main\n"
           "                            device plays untouched; it reopens the\n"
           "                            moment the default moves elsewhere (yield_default)\n",
           g_cfg.yieldDefault ? "ON" : "off");
    if (g_leg[1].disabled)
        tlog("[twinspeak] chimes        : %s -- but out2 is EMPTY (no center device): the signature rides the\n"
             "                            center speaker only, so it stays silent this run\n",
             g_cfg.chimes ? "on" : "off");
    else if (g_cfg.chimes) {
        float cgp = g_cfg.chimeGain; if (cgp < 0.0f) cgp = 0.0f; if (cgp > 1.0f) cgp = 1.0f;
        tlog("[twinspeak] chimes        : ON -- CenterFold signature, modernized: low-treble TRIANGLE blips\n"
               "                            (rising C7->G7) on out2 at start + after a leg2 reopen | gain %.0f%%\n",
               cgp * 100.0f);
    } else {
        tlog("[twinspeak] chimes        : off (chimes = off)\n");
    }
    printLegDevice(0);
    printLegDevice(1);
    printLegDevice(2);   // v8.4.0: the rear legs print only when configured
    printLegDevice(3);
    // v8.2.0: the v6.0 latency hint is GONE -- it pointed at out1ms/out2ms,
    // and those are engine constants now; its >=10 ms trigger cannot
    // fire. printLegDevice above prints each leg's real negotiated path.
    tlog("[twinspeak] threads        : 1 capture + the device threads only (v8.1.0: the switches mix inline,\n"
           "                            the pumps are gone; v9.0.1: no pacer threads -- WASAPI events pace)\n");
    tlog("[twinspeak] transport      : WASAPI EXCLUSIVE on every leg -- the constant %u fr x %u request, one engine\n"
           "                            bite for every device (v9.0.1: WDM-KS removed)\n",
           (unsigned)kOutPeriodFrames, (unsigned)kOutPeriods);

    if (g_logToFile)
        tlog("[twinspeak] running in BACKGROUND -- health line every 10 s (live counters every second):\n\n");
    else
        tlog("[twinspeak] running -- Ctrl+C to stop. 3-line status every second (fits the console width, always):\n\n");

    // v8.4.0: per-leg state, four slots (a disabled rear's counters never
    // move and its streaks stay zero -- it can never fire anything).
    unsigned long long uB[4] = { 0, 0, 0, 0 };           // prev-second 'short' per leg
    unsigned long long dB[4] = { 0, 0, 0, 0 };           // prev-second 'evict' per leg
    unsigned long long aB[4] = { 0, 0, 0, 0 };           // off-meter captured baselines
    unsigned long long pB[4] = { 0, 0, 0, 0 };           // off-meter popped baselines
    long offV[4] = { 0, 0, 0, 0 };                       // measured clock offset ppm per leg
    int  offWarm = 0;                                    // v9.5.4: the warmup latch (0..5 flowing seconds; 5 = reading)
    int  offPhase = 0;                                   // v9.5.4b: the rolling window phase (0..4 flowing seconds)
    int colStreak[4] = { 0, 0, 0, 0 };                   // v6.5.2 collapse sentinel
    unsigned long long colLastMs[4] = { 0, 0, 0, 0 };    // per-leg reopen cooldown
    bool ccHintDone = false;
    // v6.4 drift warden state (health-loop owned)
    double driftBase = 0.0;                              // calibrated inter-speaker offset
    bool   driftBaseOK = false;
    double driftSum = 0.0;  int driftN = 0;              // calibration window
    bool   driftRecal = false;                           // v6.5.8: this calibration is a re-arm
    int    wardenStreak = 0;
    unsigned long long wardenLastMs = 0;
    // v6.2: the clock hint fires only on a SETTLED path -- >=10 s up, a
    // quiet window (no corrections/replays), same-sign exceedance held
    // across THREE windows at more than kHintPpm. The meter is quantized by
    // the ~2 ms device switch (1000 ppm sat below the noise floor) and the
    // startup transient used to print a false alarm.
    static constexpr long kHintPpm = 5000;   // above the one-period meter quantum
    unsigned sec = 0;
    int hintStreak = 0;
    long prevDom = 0;
    // v8.4.15: stallSec is RETIRED with the stall resync (starvation never
    // reopens; see the STALL RESYNC note below).
    unsigned long long deepLastMs = 0; // v6.5.12: scheduled deep-resync clock
    // v8.1.0: the first-second fast tier is GONE (it existed only to fire
    // the warden's re-pin early; the re-pin is gone with the ring system).
    while (g_run.load()) {
        Sleep(1000);
        ++sec;
        // v9.6.0: drain the RT log ring (the device threads' lines land
        // here, on the health thread's own schedule -- never on theirs)
        rtLogDrain();
        const unsigned long long nowMs0 = GetTickCount64();   // v9.5.1: the off-meter's idle gate
        // v6.0 measured clock offset per leg: dCaptured/dPopped - 1 (both
        // counters integrate the real clocks; pop phase cancels in the
        // deltas). Positive = cable runs fast.
        // v9.5.1: the capture heartbeat gates the meter -- while the
        // cable is silent (loopback idle) there is no capture delta to
        // divide, and the old meter kept printing a stale number built
        // from the pre-idle window (the field's "off value is
        // suspiciously off"). IDLE prints idle.
        // v9.5.4 THE CLEAN WINDOW: the meter used to divide ONE second
        // of deltas -- VAC's ~10 ms burst sawtooth (+-240 fr) beat
        // against the 1-s window, so the reading jittered a few tens
        // of ppm (the field's "fluctuates"), and the FIRST window
        // after a resume was catch-up backlog, not clock (the "doesn't
        // update in time"). Now: dCaptured/dPopped accumulate over FIVE
        // consecutive fully-flowing seconds and divide once (burst
        // quantization ~+-2 ppm); a window that spans an idle is
        // discarded whole -- the pre-idle tail is a burst artifact,
        // not a clock; and after a resume the meter prints warm until
        // the first full window closes, then reads steady.
        const unsigned long long hbCapNow = g_hbCap.load(std::memory_order_relaxed);
        const bool capFlowing0 = hbCapNow && (nowMs0 - hbCapNow) <= 1500;
        const bool capFlowing = capFlowing0;
        // v9.5.4b: offWarm is the warmup LATCH (saturates at 5); offPhase
        // is the rolling window (cycles 0..4 over flowing seconds). The
        // window closes on the tick whose pre-increment phase is 4 --
        // every 5th FLOWING second, before the baselines advance, so
        // every divide spans a clean 5 s of flowing audio (the first
        // closes exactly as offWarm saturates).
        const bool offClose = capFlowing && offPhase == 4;
        if (capFlowing) {
            if (offWarm < 5) ++offWarm;
            if (++offPhase >= 5) offPhase = 0;
        } else {
            offWarm = 0;    // idle: the window resets; nothing divides
            offPhase = 0;
        }
        for (int i = 0; i < 4; ++i) {
            const unsigned long long Ai = g_leg[i].captured.load(std::memory_order_relaxed);
            const unsigned long long Ci = g_leg[i].popped.load(std::memory_order_relaxed);
            if (offClose && pB[i] != 0 && Ci > pB[i] && Ai > aB[i])
                offV[i] = (long)(((double)(Ai - aB[i]) / (double)(Ci - pB[i]) - 1.0) * 1000000.0);
            else if (!capFlowing)
                offV[i] = 0;
            if (offClose || !capFlowing) {
                aB[i] = Ai; pB[i] = Ci;   // baselines advance only at window close (or idle reset)
            }
        }
        // v8.1.0 fields: off = measured clock offset ppm; short ('und') =
        // switches the raw ring could not fill; evict ('drop') = passive
        // oldest-evictions at the raw cap. Computed BEFORE the hint so it
        // can require a quiet window.
        unsigned long long dropN[4], undN[4];
        for (int i = 0; i < 4; ++i) {
            dropN[i] = g_leg[i].rawDrop.load();
            undN[i]  = g_leg[i].und.load();
        }
        const long long st0 = (long long)g_leg[0].raw.seqTail.load(std::memory_order_relaxed);
        const long long st1 = (long long)g_leg[1].raw.seqTail.load(std::memory_order_relaxed);
        const bool driftOK = (st0 > 0 && st1 > 0);
        // v9.6.3 THE DELAY-COMPENSATED DRIFT (field-directed: "I want the
        // drift values to start accounting for the delayN_ms ini values"):
        // the delay prefill is seq-less silence, so a leg with delay1_ms =
        // 68 consumes its program 68 ms behind a 0 ms leg, and the RAW
        // seqTail difference carries the KNOB as a constant:
        //     st0 - st1 = delay2Frames - delay1Frames + trueDrift.
        // The compensated value adds each leg's own prefill back out, so
        // the column (and the warden baseline + err built on it) reads the
        // TRUE clock-level difference: 0.0 = matched clocks whatever the
        // delay knobs say, and a configured delay no longer masquerades as
        // drift. The device path latencies still ride inside (they are
        // real inter-leg timing, not a knob). Both legs must be live for
        // driftOK (a disabled leg never pops -- its seqTail stays 0).
        const double driftMs = driftOK
            ? ((double)(st0 - st1)
               + (double)g_leg[0].delayFrames - (double)g_leg[1].delayFrames) / 48.0
            : 0.0;
        char driftStr[16];
        if (driftOK) snprintf(driftStr, sizeof(driftStr), "%+5.1f", driftMs);
        else         snprintf(driftStr, sizeof(driftStr), "%6s", "----");
        // v6.0 one-shot field hint, v6.2 SETTLED-PATH GATING: a steady offset
        // far beyond crystal level means the cable's virtual clock is
        // free-running (VAC Clock Correction off). v6.0 measures and reports
        // it -- never hides it behind a resampler -- but only once settled.
        if (!ccHintDone && sec >= 10) {
            const long a0 = offV[0] < 0 ? -offV[0] : offV[0];
            const long a1 = offV[1] < 0 ? -offV[1] : offV[1];
            const long dom = (a0 >= a1) ? offV[0] : offV[1];   // dominant leg (the calibrated pair)
            const long ad  = dom < 0 ? -dom : dom;
            const bool quiet = (dropN[0] - dB[0]) == 0 && (dropN[1] - dB[1]) == 0
                            && (undN[0] - uB[0]) == 0 && (undN[1] - uB[1]) == 0;
            const bool over = ad > kHintPpm;
            const bool sameSign = (prevDom > 0 && dom > 0) || (prevDom < 0 && dom < 0);
            if (quiet && over && sameSign)
                ++hintStreak;
            else
                hintStreak = (quiet && over) ? 1 : 0;
            prevDom = dom;
            if (hintStreak >= 3) {
                ccHintDone = true;
                tlog("\n[twinspeak] hint          : steady clock offset leg1 %+ld ppm, leg2 %+ld ppm (cable vs device crystals).\n"
                     "            v6.2 absorbs this with rare gated corrections (bit-exact path). For a silent\n"
                     "            path forever, enable Clock Correction for this cable in the VAC Control Panel\n"
                     "            (Cable properties) and trim it until 'off' reads ~0 on the health line.\n\n",
                     offV[0], offV[1]);
            }
        }
        // v3.8 WATCHDOG: a device thread whose callback has not ticked for
        // 5 s is dead (endpoint invalidated, USB re-enumeration, driver
        // reset). v9.5.8: THIS NOW RUNS. Before, it only fired on
        // power/yield events -- a leg that died at any other moment
        // stayed dead forever (the field's "when the center device
        // craps out eventually it just no longer plays anything").
        // Every tick, every live leg: heartbeat stale >5 s (or never
        // fired past the boot grace) -> the stream is ALREADY dead;
        // reopen it by name. The no-shutdown rule is not violated --
        // tryRestartLeg's uninit reaps a corpse, never a live stream.
        // A FAILED reopen (device unplugged, endpoint gone) retries
        // every 10 s FOREVER (colLastMs, the existing cooldown): the
        // moment the device returns (replug, re-dock) the leg recovers.
        const unsigned long long nowMs = GetTickCount64();
        if (!g_powerPark.load(std::memory_order_relaxed)
            && nowMs - g_bootMs > 5000) {
            for (int oi = 0; oi < 4; ++oi) {
                const int i = (oi == 0) ? 1 : (oi == 1) ? 0 : oi;   // center first
                Leg& W = g_leg[i];
                if (W.disabled || W.yielded.load(std::memory_order_relaxed)) continue;
                const unsigned long long hb = hbOutGet(i);
                const bool stale = (hb == 0) || (nowMs - hb) > 5000;
                if (stale && nowMs - colLastMs[i] >= 10000) {
                    colLastMs[i] = nowMs;
                    tryRestartLeg(i, &ctx, kOutPeriodFrames);
                }
            }
            // v9.6.0 THE CAPTURE WATCHDOG (the audit's #5): the source
            // feeding EVERY leg had none -- a capture thread that died
            // outside a power event (endpoint invalidated, driver reset)
            // left every leg parked on its delay prefill forever, silence
            // until a manual restart. Same v3.8 test, with the IDLE
            // carve-out: a silent source legitimately stops heartbeating
            // (loopback parks, a quiet cable delivers nothing), so a
            // stale heartbeat ALONE is not death. The gate is the
            // source's OWN sessions: when they are ACTIVE the stream
            // should be running -- a stale heartbeat then means the
            // thread is gone. foreignActiveSessions(-1) reads the
            // CAPTURE needle's sessions (see its contract), is
            // fail-open (a probe failure reopens conservatively -- a
            // needless reopen of a live stream is recoverable, permanent
            // silence is not), and the 10 s cooldown caps the cadence.
            {
                const unsigned long long hbCap = g_hbCap.load(std::memory_order_relaxed);
                const bool capStale = !hbCap || (nowMs - hbCap) > 5000;
                static unsigned long long lastCapWdMs = 0;
                if (capStale && nowMs - lastCapWdMs >= 10000) {
                    lastCapWdMs = nowMs;
                    // The gate is the SOURCE's own sessions: ACTIVE sessions
                    // mean the stream should be running -- a stale heartbeat
                    // then means the thread is gone. foreignActiveSessions is
                    // fail-closed on probe failure (-1 -> != 0 -> reopen; a
                    // needless reopen of a live stream is recoverable,
                    // permanent silence is not). The 10 s cooldown caps the
                    // cadence either way. (In loopback/output-as-source the
                    // needle is the RENDER endpoint's own name -- its
                    // sessions are exactly what the loopback tap mirrors.)
                    if (foreignActiveSessions(g_capNeedle) != 0)
                        tryRestartCap(&ctx);
                }
            }
        }
        // v6.5.2: while parked (suspend in flight) the heartbeats go stale
        // by definition -- do NOT storm reopen attempts at a device the OS
        // is putting to sleep; the resume path rebuilds everything.
        // ---------------- v6.5.14 DEFAULT-DEVICE DAC YIELD ----------------
        // Field directive: "if the main audio device is either output_device1
        // or output_device2 that the DAC shuts off immediately to let the
        // main device play." The default endpoint is re-checked every tick;
        // a needle match releases THAT leg's DAC the same second (KS: pin
        // closed + pacer stopped; WASAPI: device freed) so the default-
        // playing app owns the hardware. When the default moves away the leg
        // reopens via the watchdog path. While yielded: pump parked (raw ring
        // overflows harmlessly, like the suspend park), watchdog/sentinel/
        // resyncs/warden all hold off, devbuf prints '----'. Reaction: one
        // health tick (<= 1 s).
        if (g_cfg.yieldDefault && !g_powerPark.load(std::memory_order_relaxed)) {
            std::string defName;
            if (defaultRenderName(&defName)) {
                for (int i = 0; i < 4; ++i) {
                    if (g_leg[i].disabled) continue;   // v8.4.0: nothing held, nothing to yield
                    const char* yneedle = legNeedle(i);
                    if (!yneedle[0]) continue;
                    Leg& Y = g_leg[i];
                    const bool mine = containsCI(defName, yneedle);
                    if (mine && !Y.yielded.load(std::memory_order_relaxed)) {
                        // v9.5.8 THE NO-SHUTDOWN RULE (field-directed: "I
                        // don't want any device shutdown"): the yield
                        // becomes a SOFT PARK. The flag does what the
                        // release did -- the pump parks (the ring
                        // overflows harmlessly, the boot contract), pin
                        // skips (the default device's volume belongs to
                        // the user) -- but the DAC KEEPS ITS STREAM: no
                        // uninit, no pin drop, no re-grab handshake to
                        // get wrong. The old release killed a LIVE
                        // stream mid-play and a failed re-grab left the
                        // leg dead forever.
                        Y.yielded.store(true, std::memory_order_relaxed);
                        tlog("[twinspeak] leg%d YIELD     : the Windows default render device (\"%s\") matches\n"
                             "                            this leg's needle (\"%s\") -- SOFT PARK (v9.5.8: the stream\n"
                             "                            is NOT closed; the pump parks, the device keeps playing its\n"
                             "                            ring; no shutdown, no re-grab -- the park clears when the\n"
                             "                            default device moves elsewhere)\n",
                             i + 1, defName.c_str(), yneedle);
                        Y.lastReopenMs = nowMs;   // warden settle gates stay coherent
                    } else if (!mine && Y.yielded.load(std::memory_order_relaxed)) {
                        // v6.5.16: the default moved away -- but the app that
                        // played here while it WAS the default does not
                        // re-route instantly; its stream stays attached.
                        // Re-grabbing under a live stream doubled the audio
                        // and wedged miniaudio apps. Wait for a QUIET device;
                        // a failed probe fails OPEN (logged).
                        const int busy = foreignActiveSessions(yneedle);
                        if (busy > 0) {
                            static unsigned long long lastBusyLog[4] = { 0, 0, 0, 0 };
                            if (nowMs - lastBusyLog[i] >= 5000) {
                                tlog("[twinspeak] leg%d YIELD     : the default moved away, but %d foreign audio\n"
                                     "                            session(s) are still ACTIVE on this device --\n"
                                     "                            holding the release until they finish (re-grabbing\n"
                                     "                            under them is the doubled-audio/deadlock bug)\n",
                                     i + 1, busy);
                                lastBusyLog[i] = nowMs;
                            }
                        } else {
                            // v9.5.8: nothing was ever released (the soft
                            // park holds the stream) -- there is NOTHING
                            // to re-grab. Clear the park; the pump resumes
                            // on the leg's LIVE ring. A truly dead leg is
                            // the v3.8 watchdog's job (stale heartbeat),
                            // not this block's.
                            if (Y.yielded.exchange(false, std::memory_order_relaxed)) {
                                tlog("[twinspeak] leg%d YIELD     : the default device no longer matches this leg\n"
                                     "                            -- park CLEARED, the pump resumes on the live ring\n"
                                     "                            (the stream never closed; v9.5.8)\n",
                                     i + 1);
                                Y.lastReopenMs = nowMs;
                            }
                        }
                    }
                }
            }
        }
        // ---- v6.5.2 power guard: resume rebuild + collapse sentinel ----
        if (g_cfg.powerGuard && g_powerWoken.exchange(false)) {
            g_powerPark.store(false, std::memory_order_relaxed);
            // v9.6.0 THE RESUME GATE (the audit's #11): the old path
            // rebuilt the capture UNCONDITIONALLY -- a perfectly healthy
            // stream was torn down on EVERY wake (a gap + the 2 s settle +
            // a cold servo reseed, every single time, the exact glitch the
            // no-shutdown rule was written to prevent). The gate mirrors
            // the legs': a heartbeat that survived the sleep (fresh within
            // 5 s of now, or the woken-stream grace -- the callback may
            // tick once the graph re-clocks) is a LIVE stream and is left
            // untouched; only a stale one is reopened.
            {
                const unsigned long long hbC = g_hbCap.load(std::memory_order_relaxed);
                const bool capLive = hbC && (nowMs - hbC) <= 5000;
                if (capLive) {
                    tlog("[twinspeak] power guard : system resume -- the capture's heartbeat SURVIVED the sleep\n"
                         "                            (live within the no-shutdown rule; v9.6.0: no rebuild, no gap)\n");
                } else {
                    tlog("[twinspeak] power guard : system resume -- capture stale, rebuilding it and any DEAD leg\n"
                         "                            (a post-sleep stream is never trusted: the field log\n"
                         "                            shows an S5 consuming at ~42%% with a fresh heartbeat; v9.5.8:\n"
                         "                            a leg whose heartbeat SURVIVED the sleep is live -- the\n"
                         "                            no-shutdown rule leaves it untouched)\n");
                    tryRestartCap(&ctx);
                }
            }
            // v9.5.8: rebuild ONLY the stale ones (>5 s without a
            // callback = the v3.8 definition of dead). A live leg keeps
            // its stream across the sleep -- no uninit, no gap. (v9.6.0:
            // and its SERVO state too -- initLegDevice's packet-mode
            // reset runs only inside tryRestartLeg, so a survivor's
            // pktDepthEma2 / pktPiI / pktAppliedPpm converge from where
            // they slept, not from cold; the steer's 2 s settle is the
            // only re-arm.)
            for (int oi = 0; oi < 4; ++oi) {
                const int i = (oi == 0) ? 1 : (oi == 1) ? 0 : oi;   // v9.5.1: center first (integrated)
                if (g_leg[i].disabled) continue;
                if (g_leg[i].yielded.load(std::memory_order_relaxed)) continue;
                if (nowMs - hbOutGet(i) <= 5000) continue;   // LIVE: untouched
                tryRestartLeg(i, &ctx, kOutPeriodFrames);
            }
            wardenStreak = 0; hintStreak = 0; prevDom = 0;  // stale pre-sleep meters
            for (int k = 0; k < 4; ++k) colStreak[k] = 0;   // v8.4.0: all four legs
        }
        // CONSUMPTION-COLLAPSE SENTINEL: |off| beyond +-10% for 2 consecutive
        // seconds is impossible for a healthy 48 kHz link. A half-alive
        // post-sleep stream ticks at a bogus rate with a FRESH heartbeat --
        // only this meter sees it (also catches degraded sleep ENTRY and
        // any driver reset leaving a bogus-rate thread running).
        if (g_cfg.powerGuard && !g_powerPark.load(std::memory_order_relaxed)
            && nowMs - g_bootMs > 30000) {
            // v6.5.14: a yielded leg's off meter reads garbage by design
            // (captured grows, popped is frozen) -- it must not fire this.
            // v8.4.0: a disabled leg's off reads a flat 0 (nothing moves)
            // -- it must not fire this either.
            int li = -1;
            for (int i = 0; i < 4; ++i) {
                const bool bad = !g_leg[i].disabled
                                 && !g_leg[i].yielded.load(std::memory_order_relaxed)
                                 && (offV[i] > kCollapsePpm || offV[i] < -kCollapsePpm);
                colStreak[i] = bad ? colStreak[i] + 1 : 0;
                if (colStreak[i] >= 2 && li < 0) li = i;
            }
        }
        // ---------------- v6.4 DRIFT WARDEN ----------------
        // Baseline: the settled path's average drift (seconds 5..9, heartbeats
        // fresh, no reopen within 5 s -- includes the user's own delay
        // calibration). Correction: |drift - baseline| >= drift_correct_ms
        // held 3 windows, at most once per drift_interval_ms: the late leg's
        // ring discards its excess (bit-exact skip), the early leg replays
        // in place. Never fires on a dead/reopening leg.
        if (driftOK) {
            const bool settled = (nowMs - g_leg[0].lastReopenMs > 5000)
                              && (nowMs - g_leg[1].lastReopenMs > 5000)
                              && (nowMs - hbOutGet(0) < 5000)
                              && (nowMs - hbOutGet(1) < 5000);
            // v6.5.8: a reopen can legitimately move the path's real latency
            // -- the baseline is invalidated and re-armed once settled again
            // (~9 s: 5 s settle + a 4-sample average).
            if (g_driftRecalReq.exchange(false) && driftBaseOK) {
                driftBaseOK = false;
                driftSum = 0.0;  driftN = 0;
                driftRecal = true;
                tlog("\n[twinspeak] drift warden : device reopen -- baseline invalidated, re-arming once the path settles\n\n");
            }
            if (!driftBaseOK) {
                if (sec >= 5 && settled) {
                    driftSum += driftMs;
                    ++driftN;
                    if (sec >= 9 && driftN >= 4) {
                        driftBase = driftSum / (double)driftN;
                        driftBaseOK = true;
                        if (driftRecal)
                            tlog("\n[twinspeak] drift warden : baseline RE-ARMED at %+.1f ms after reopen (the boot baseline\n"
                                 "                            was stale against the reopened path). Corrections fire when the drift\n"
                                 "                            leaves it by >= %.0f ms for %u s; 'err' is that distance live. If the\n"
                                 "                            ears still hear drift on a FLAT drift column, the offset lives BELOW\n"
                                 "                            the USB packetizer (device silicon) -- no host trigger exists.\n\n",
                                 driftBase, g_cfg.driftCorrectMs, kWardenStreakNeeded);
                        else
                            tlog("\n[twinspeak] drift warden : baseline calibrated at %+.1f ms (clock-level offset --\n"
                                 "                            the delay1_ms/delay2_ms knobs are compensated out since v9.6.3).\n"
                                 "                            Corrections fire when the drift leaves it by >= %.0f ms for %u s;\n"
                                 "                            the health line's 'err' column is that distance live. A flat drift\n"
                                 "                            column with audible drift = the offset lives BELOW the USB\n"
                                 "                            packetizer (device silicon).\n\n",
                                 driftBase, g_cfg.driftCorrectMs, kWardenStreakNeeded);
                        driftRecal = false;
                    }
                }
            } else if (g_cfg.driftGuard && settled
                       && nowMs - wardenLastMs >= g_cfg.driftIntervalMs) {
                // v8.1.0: OBSERVE ONLY -- the re-pin (ring skip / replay pad)
                // is gone with the ring system. The warden still measures,
                // still calibrates the baseline, and still SAYS when the path
                // left it -- the ears decide, the log proves.
                const double err = driftMs - driftBase;
                if (err >= g_cfg.driftCorrectMs || err <= -g_cfg.driftCorrectMs) {
                    ++wardenStreak;
                    if (wardenStreak >= (int)kWardenStreakNeeded) {
                        wardenStreak = 0;
                        wardenLastMs = nowMs;
                        tlog("[twinspeak] drift warden : OBSERVE -- drift %+.1f ms left the %+.1f ms baseline by\n"
                             "                            %+.1f ms for %u s (no correction exists in v8.1.0 -- the\n"
                             "                            stripped path plays what capture delivers; trim\n"
                             "                            delay1_ms/delay2_ms by ear)\n",
                             driftMs, driftBase, err, kWardenStreakNeeded);
                    }
                } else {
                    wardenStreak = 0;
                }
            } else if (!settled) {
                wardenStreak = 0;
            }
        }
        // v6.5.1: err -- the warden's own number: the live distance from the
        // calibrated baseline (drift is delay-compensated since v9.6.3 --
        // the knobs are accounted out; err is what the correction rule
        // acts on). Computed AFTER the warden step so the calibration
        // lands in the same second.
        char errStr[16];
        if (driftOK && driftBaseOK)
            snprintf(errStr, sizeof(errStr), "%+5.1f", driftMs - driftBase);
        else
            snprintf(errStr, sizeof(errStr), "%6s", "----");
        char volStr[16];
        if (g_volFollowLive.load(std::memory_order_relaxed))
            snprintf(volStr, sizeof(volStr), "%3.0f%%%s",
                     g_vol.load(std::memory_order_relaxed) * 100.0f,
                     g_volMuted.load(std::memory_order_relaxed) ? " M" : "  ");
        else
            snprintf(volStr, sizeof(volStr), "%6s", "---");
        // ---- v6.5.9 MEASURED device buffering per leg (the 'devbuf' line) ----
        // The live reading, from the authoritative source per transport:
        // WASAPI shared = GetCurrentPadding; exclusive = the whole device
        // buffer (WaveRT drivers misreport padding as 0 and miniaudio pops
        // the FULL buffer per event); WDM-KS = the pacer's write-minus-play
        // lead off the DAC position register. Telemetry only: a failed call
        // prints ----.
        double      padMs[4]  = { 0.0, 0.0, 0.0, 0.0 };
        const char* padHow[4] = { "----", "----", "----", "----" };
        for (int i = 0; i < 4; ++i) {
            Leg& L = g_leg[i];
            if (L.disabled) continue;   // v8.4.0: no device, no pad
            if (L.dev.pContext) {
                const unsigned bf = L.dev.wasapi.actualBufferSizeInFramesPlayback;
                if (L.isExclusive) {
                    if (bf) {
                        padMs[i]  = (double)bf * 1000.0 / (double)kSampleRate;
                        padHow[i] = "excl buf";
                    }
                } else {
                    ma_IAudioClient* ac =
                        (ma_IAudioClient*)(void*)L.dev.wasapi.pAudioClientPlayback;
                    UINT32 pad = 0;
                    if (ac && SUCCEEDED(ma_IAudioClient_GetCurrentPadding(ac, &pad))
                        && pad > 0 && (bf == 0 || pad <= bf * 4)) {  // misreport guard
                        padMs[i]  = (double)pad * 1000.0 / (double)kSampleRate;
                        padHow[i] = "padding ";
                    }
                }
            }
        }
        if ((sec % 10) == 0) {   // same cadence as the log-file health line
            // v8.4.25 THE PROOF METER READOUT: the peak |ch3| the cable
            // actually carried over the last second. 0.0 = ch3 is genuinely
            // silent (any L+R mono mix heard on the center is NOT in
            // twinspeak's data path); nonzero with a stereo-only stream
            // list = audiodg's channel-matrix phantom, named above.
            const float c3pk = g_ch3InPeak.exchange(0.0f, std::memory_order_relaxed);
            tlog("[twinspeak] center in    : ch3 input peak over the last second %.5f (%s)\n"
                 "                            %s -- cross-check with the streams window above: a nonzero\n"
                 "                            peak with a stereo-only session list is audiodg's FC = (L+R)/2\n"
                 "                            matrix, not center content\n",
                 c3pk,
                 c3pk > 0.0f ? "the cable's ch3 is CARRYING content" : "the cable's ch3 is genuinely zero",
                 c3pk > 0.0f ? "phantom evidence" : "clean");
            const double path1 = padMs[0] + (double)g_leg[0].raw.count() * 1000.0 / kSampleRate;
            const double path2 = padMs[1] + (double)g_leg[1].raw.count() * 1000.0 / kSampleRate;
            tlog("\n[twinspeak] devbuf      : leg1 %5.1f ms (%s) + raw %5.1f = %5.1f ms\n"
                 "                            leg2 %5.1f ms (%s) + raw %5.1f = %5.1f ms\n"
                 "                            measured path diff %+.1f ms -- BELOW-packetizer silicon (the\n"
                 "                            S5's own FIFO) is still outside these numbers\n",
                 padMs[0], padHow[0], g_leg[0].raw.count() * 1000.0 / kSampleRate, path1,
                 padMs[1], padHow[1], g_leg[1].raw.count() * 1000.0 / kSampleRate, path2,
                 path1 - path2);
            // v8.4.0: the rear legs ride the same 10 s cadence, against leg1.
            for (int i = 2; i < 4; ++i) {
                if (g_leg[i].disabled) continue;
                const double pathR = padMs[i] + (double)g_leg[i].raw.count() * 1000.0 / kSampleRate;
                tlog("                            leg%d %5.1f ms (%s) + raw %5.1f = %5.1f ms (vs leg1: %+.1f ms)\n",
                     i + 1, padMs[i], padHow[i],
                     g_leg[i].raw.count() * 1000.0 / kSampleRate, pathR, pathR - path1);
            }
            // (v9.0.1: the KS lapse-guard counter line is gone with the
            // backend -- there is no pacing thread whose lap history could
            // be lost.)
            // v8.4.24 THE STREAM WINDOW: the active sessions audiodg is
            // mixing into the cable this second (the phantom-hunt
            // visibility).
            {
                // v8.4.26: the FULL needle cascade -- the first needle alone
                // ("Line 1 (Virtual Audio Cable)") never contains-matches the
                // endpoint's real name ("Speakers (Virtual Audio Cable)"),
                // and that silent miss cost the whole window in the field.
                std::string fxNeedles[2];
                int nFx = 0;
                fxNeedles[nFx++] = g_cfg.inputDevice;
                fxNeedles[nFx++] = "virtual audio cable";
                for (int k = 0; k < nFx; ++k) {
                    bool dup = false;
                    for (int j = 0; j < k; ++j)
                        if (fxNeedles[j] == fxNeedles[k]) dup = true;
                    if (dup || fxNeedles[k].empty()) continue;
                    if (logCableStreams(fxNeedles[k])) break;   // the first cascade match wins
                }
            }
        }
        if (!g_logToFile || (sec % 10) == 0) {      // v6.2: the log gets a line every 10 s
        // v9.0.1: THE THREE-LINE STATUS. On the console the single \r health
        // line is retired; the same fields paint as a 3-line block (buffers /
        // clocks / faults), culled to the live console width, redrawn in
        // place (statusBlock3). The GUI status bar keeps its ONE line and the
        // log file keeps its 10 s cadence -- both print the ORIGINAL single-
        // line format below, byte-identical to v8.5.1, so the sink's
        // "raw1 " prefix match and the log's grep-ability are untouched.
        {
            // v9.5.0b: a packet-mode leg riding a SUSTAINED trim says so
            // on its own one-shot line, at most once a minute -- the
            // Adesso-class sink now shows as a steady ~-1000 ppm bend
            // holding the ring up, not as a dry-out. The raw1 line's
            // byte-identical contract and the log cadence are untouched.
            for (int pi = 0; pi < 4; ++pi) {
                Leg& PL = g_leg[pi];
                const long pt = PL.pktTrimPpm;
                if (g_cfg.packetMode && (pt > 500 || pt < -500)) {
                    const unsigned long long ptn = GetTickCount64();
                    if (ptn - PL.pktLastTrimLogMs >= 60000) {
                        PL.pktLastTrimLogMs = ptn;
                        tlog("[twinspeak] pkt out%d     : clock mismatch held at %+ld ppm (ring %5.1f ms, never dry -- packet mode bends the rate instead of dropping)\n",
                             pi + 1, pt, PL.raw.count() * 1000.0f / kSampleRate);
                    }
                }
            }
            char b1[3][32], b2[3][32], b3[2][32];
            snprintf(b1[0], 32, "raw1 %5.1f", g_leg[0].raw.count() * 1000.0f / kSampleRate);
            snprintf(b1[1], 32, "raw2 %5.1f", g_leg[1].raw.count() * 1000.0f / kSampleRate);
            snprintf(b1[2], 32, "vol %s",     volStr);
            if (!capFlowing0)
                snprintf(b2[0], 32, "off    idle/idle");   // v9.5.1: silent cable, no delta to divide
            else if (offWarm < 5)
                snprintf(b2[0], 32, "off    warm %d/5", offWarm);   // v9.5.4: the window is still filling
            else
                snprintf(b2[0], 32, "off %+6ld/%+6ld", offV[0], offV[1]);
            snprintf(b2[1], 32, "drift %s",   driftStr);
            snprintf(b2[2], 32, "err %s",     errStr);
            snprintf(b3[0], 32, "short +%llu/%llu/%llu/%llu",
                     undN[0] - uB[0], undN[1] - uB[1], undN[2] - uB[2], undN[3] - uB[3]);
            snprintf(b3[1], 32, "evict +%llu/%llu/%llu/%llu",
                     dropN[0] - dB[0], dropN[1] - dB[1], dropN[2] - dB[2], dropN[3] - dB[3]);
            const char* l1[3] = { b1[0], b1[1], b1[2] };
            const char* l2[3] = { b2[0], b2[1], b2[2] };
            const char* l3[2] = { b3[0], b3[1] };
            if (g_logSink || g_logToFile) {
                // GUI pane / log file: the ORIGINAL single line, unchanged
                // (the sink's "raw1 " match and the file's cadence are the
                // contract); the file variant rides the 10 s gate above.
                tlog("raw1 %5.1f | raw2 %5.1f | vol %s | off %+6ld/%+6ld | short +%llu/%llu/%llu/%llu | evict +%llu/%llu/%llu/%llu | drift %s | err %s\n",
                     g_leg[0].raw.count() * 1000.0f / kSampleRate,
                     g_leg[1].raw.count() * 1000.0f / kSampleRate,
                     volStr,   // v3.9 NOTE: this argument WAS missing in v3.8 (the crash);
                               // every conversion here is argument-checked since (v6.5.1 added err).
                     offV[0], offV[1],   // v8.4.0: the rear legs' offsets live in the devbuf line
                     undN[0] - uB[0], undN[1] - uB[1], undN[2] - uB[2], undN[3] - uB[3],
                     dropN[0] - dB[0], dropN[1] - dB[1], dropN[2] - dB[2], dropN[3] - dB[3],
                     driftStr, errStr);
            } else {
                statusBlock3(l1, 3, l2, 3, l3, 2);
            }
        }
        }
        fflush(stdout);
        for (int k = 0; k < 4; ++k) { uB[k] = undN[k]; dB[k] = dropN[k]; }
    }

    tlog("\n[twinspeak] stopping...\n");
    g_stopSilence.store(true, std::memory_order_relaxed);   // v7.0.0: the stop gap is SILENCE
    g_run.store(false);
    Sleep(150); // let the device threads drain their tails (v8.1.0: no pumps to join)
    if (hWatch) { WaitForSingleObject(hWatch, 2000); CloseHandle(hWatch); }
    if (g_capDev.pContext)     ma_device_uninit(&g_capDev);
    for (int i = 0; i < 4; ++i) {   // v8.4.0: the rear legs close the same way
        if (g_leg[i].dev.pContext) ma_device_uninit(&g_leg[i].dev);
    }
    centerVirtualShutdown();   // v9.1.3: the mask estimator's pool dies with the engine
    mixCrewShutdown();        // v9.3.0: the mix crew dies with the engine too
    if (g_srcVol) { g_srcVol->Release(); g_srcVol = nullptr; }
    for (int i = 0; i < 4; ++i)
        if (g_pin[i].vol) { g_pin[i].vol->Release(); g_pin[i].vol = nullptr; }
    if (comOK) CoUninitialize();
    ma_context_uninit(&ctx);
    timeEndPeriod(1);
    tlog("[twinspeak] stopped.\n");
    return 0;
}

// v7.1.20: the GUI-subsystem entry. The linker picks WinMainCRTStartup under
// --subsystem,windows; this shim forwards to main() with parsed args so the
// console modes keep their exact argv behavior. (Under a console-subsystem
// build the entry is mainCRTStartup and this shim simply never runs.)
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int n = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    char** argv = nullptr;
    if (wargv && n > 0) {
        argv = (char**)HeapAlloc(GetProcessHeap(), 0, sizeof(char*) * (size_t)n);
        if (argv) {
            for (int i = 0; i < n; ++i) {
                const int need = WideCharToMultiByte(CP_ACP, 0, wargv[i], -1,
                                                     nullptr, 0, nullptr, nullptr);
                argv[i] = (char*)HeapAlloc(GetProcessHeap(), 0,
                                           (SIZE_T)(need > 0 ? need : 1));
                if (argv[i]) {
                    if (need > 0)
                        WideCharToMultiByte(CP_ACP, 0, wargv[i], -1, argv[i], need,
                                            nullptr, nullptr);
                    else
                        argv[i][0] = '\0';
                }
            }
        }
        LocalFree(wargv);
    }
    const int rc = main(n, argv);
    if (argv) {
        for (int i = 0; i < n; ++i)
            if (argv[i]) HeapFree(GetProcessHeap(), 0, argv[i]);
        HeapFree(GetProcessHeap(), 0, argv);
    }
    return rc;
}
