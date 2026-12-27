#include "ts_common.h"

Config g_cfg;

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
std::string lower(const std::string& s) {
    std::string r = s;
    for (auto& c : r) c = (char)tolower((unsigned char)c);
    return r;
}
bool containsCI(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(hay).find(lower(needle)) != std::string::npos;
}
bool isOff(const std::string& v) {
    std::string l = lower(v);
    return l == "off" || l == "0" || l == "no" || l == "false";
}
void writeTemplate(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fprintf(f,
        "; twinspeak v9.17.0 config -- BIT-EXACT ASIO-strict engine: out1 = L/R + LFE fold,\n"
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
        "; rear offsets below, the gains, the EQ and the chime. v9.20.0:\n"
        "; deep_resync_min is parsed again (center deep-resync minutes; 0 = off;\n"
        "; default 30) -- the other three stay hardcoded.\n"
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
        "; two-stage all-pass decorrelator (v9.8.0, replacing the 0.51 ms\n"
        "; comb -- the comb's rippled magnitude colored the fold; the all-\n"
        "; pass keeps it perfectly flat and decorrelates by phase alone,\n"
        "; 2.96 ms per side, the SAME chain on both sides so the rear image stays put).\n"
        "; A REAL leg3\n"
        "; splits the surround 60/60: the mains carry it with the phase\n"
        "; trick AND the rears carry it natively, both at 60%%.\n"
        "; v9.7.0 REAR PLACEMENT: the rears and surrounds run through a\n"
        "; behind-the-head chain wherever they play -- a rear-pinna EQ\n"
        "; (flat low band, 2-4 kHz body dip, -4 dB HF shelf), each speaker\n"
        "; carrying the other side's signal 0.85 ms late at 0.32 (the\n"
        "; cross-arrival of a +-135-degree source), and the sides' own\n"
        "; wider shadow (LP 5.2 kHz + an 800 Hz presence bump). On the\n"
        "; fold (empty leg3) the placement chain replaces the old inverted\n"
        "; half-gain cross; on a real leg3 the native speakers get the\n"
        "; same treatment. No key, no UI -- always on.\n"
        "; v9.9.0 ROOM & AIR: three more layers on the same behind-the-head chain,\n"
        "; all hardwired with the placement (no key, no UI). (1) DIFFUSE ROOM:\n"
        "; each placed speaker feeds a 2-tap early-reflection tail (rears\n"
        "; 4.6/7.3 ms at 0.18/0.10, sides 3.1/5.2 ms at 0.14/0.08) through two\n"
        "; all-pass sections (LP 5.5 kHz then LP 4.2 kHz per tap), so the rear\n"
        "; image gains room density without losing its place. (2) AIR ABSORPTION:\n"
        "; the rears' 2400 Hz shadow and the sides' 3200 Hz shadow now ride on\n"
        "; the CROSS-ARRIVAL leg only, not the direct leg -- the other side's\n"
        "; signal reaches you more filtered than your own, exactly as a source\n"
        "; behind you does through the room's air. (3) TWO-THREAD SPLIT: the\n"
        "; placement+room chain now runs split across two mix-crew workers\n"
        "; (worker0 = rearL+sideL, worker1 = rearR+sideR) -- lane 3 owns your\n"
        "; side's rears, lane 4 the far side's, with the per-side state riding\n"
        "; the job snapshot so sequential and parallel paths stay bit-identical.\n"
        "; v9.1.1: an EMPTY center device folds ch3 onto the mains through a\n"
        "; virtual 0-degree center -- the rears' recipe (v9.12.0): the\n"
        "; voicing EQ + a clean direct path + the air-LP'd reflection tail\n"
        "; (no comb, no coloration).\n"
        "; v9.10.0 TRUE CENTER: output_device2 naming the SAME device as\n"
        "; output_device1 also folds (one endpoint, no second stream),\n"
        "; and the fold gained a median-plane early-reflection tail --\n"
        "; a floor bounce at 3.8 ms x 0.15 and a lateral/ceiling composite\n"
        "; at 7.5 ms x 0.09, each through an air-absorption low-pass, the\n"
        "; same room-and-air physics v9.9.0 gave the rears but sized for a\n"
        "; 0-degree source; the reflection pair is IDENTICAL on FL and FR,\n"
        "; so the image stays put while gaining the room density a real\n"
        "; center speaker would give you.\n"
        "; v9.11.0 THE DIALS: the GUI's GAIN page swaps the eight edit\n"
        "; boxes for rotary dials that commit LIVE -- the mix loop reads\n"
        "; the gains every block, so a dial moves the running sound with\n"
        "; no restart; APPLY + RESTART only writes the ini. The dials\n"
        "; span 0 to 2.00 in 0.01 steps (drag vertically, arrow keys,\n"
        "; mouse wheel).\n"
        "; v9.12.0 DE-COLORED CENTER + THE REAR COPY: the virtual center\n"
        "; is rebuilt on the rears' exact recipe -- the 5-band on-axis\n"
        "; voicing (60 Hz +1, 450 Hz -1, low shelf 105 Hz -3, 3 kHz\n"
        "; presence +2, high shelf 8 kHz -4), a CLEAN direct path and\n"
        "; a decorrelated room tail. The crosstalk\n"
        "; cancellation, the HRTF convolution and the content-chasing\n"
        "; mask are GONE -- nothing that combs the timbre remains, so no\n"
        "; frequency sits masked the way the XTC's notches used to.\n"
        "; The window also grew 96 px\n"
        "; taller; only the body stretched, the chrome kept its offsets.\n"
        "; v9.16.0 THE REAL CENTER: the virtual center is a two-way\n"
        "; speaker. A 96 Hz Linkwitz-Riley (4th-order) crossover splits\n"
        "; ch3: below 96 Hz the center's bass folds to BOTH mains\n"
        "; in-phase -- bass management, exactly what a real crossed\n"
        "; center does through its sub (bass is omnidirectional down\n"
        "; there; the total response stays flat). Above 96 Hz the\n"
        "; satellite is the real center: the 5-band on-axis voicing,\n"
        "; the 0-degree phantom (identical on FL/FR), and its own room\n"
        "; -- a 21.3 ms predelay, a 65 ms ring, wet at -10 dB, and a\n"
        "; tail in TWO bands (v9.17.0): a 500 Hz low-pass (the dark\n"
        "; hum of the nave) plus a 1-7 kHz band at 0.75x (the clarity\n"
        "; region -- the room becomes audible where the ear listens;\n"
        "; real tails fade up top first). The mid identical on FL/FR\n"
        "; and the side opposite, energy-balanced. The v9.14 comb\n"
        "; filter is GONE:\n"
        "; its notch pattern never read as a room. The leg3 center copy\n"
        "; (v9.12.0's 9.3%% ch3 on the rears) is GONE too -- it did\n"
        "; nothing audible, so the rears play the rears and nothing\n"
        "; else.\n"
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
        "; error; v9.10.0: an output_device2 that names leg1's own device\n"
        "; folds the same way (one endpoint, no second stream). The center\n"
        "; EQ is out2-only: with the fold active it does not apply (the\n"
        "; fold runs the virtual center chain, v9.1.1+).\n"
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
        "; EVERY packet (a sub-0.1%% rate bend -- the ring never runs dry,\n"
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
        "; optional mixes (gain_lfe = the LFE fold gain onto FL/FR; 0.707 =\n"
        ";                    -3 dB, the same fold level the virtual center\n"
        ";                    uses, so the LFE fold matches the center fold;\n"
        ";                    gain_rl/gain_rr scale the rear legs AND their\n"
        ";                    v8.4.6 side folds; 0.81 = -1.8 dB, the level that\n"
        ";                    keeps the decorrelated rears spatial but behind\n"
        ";                    you, not pulling forward; gain_center scales\n"
        ";                    ch3 -- out2's mix, and the leg1 fold when\n"
        ";                    output_device2 is EMPTY or IS the leg1 device)\n"
        "gain_l = 1.0\n"
        "gain_r = 1.0\n"
        "gain_rl = 0.81\n"
        "gain_rr = 0.81\n"
        "gain_sl = 1.0\n"
        "gain_sr = 1.0\n"
        "gain_lfe = 0.707\n"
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
        "; v7.1.9 EQ SAVE SLOTS: five stored center EQ curves. A freq of 0\n"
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
        "; v9.15.0 THE SURROUND BASS RESTORE RETIRED: the surround_bass,\n"
        "; surround_bass_freq, surround_bass_gain and surround_bass_q keys\n"
        "; are read-and-ignored now (leave them in an old ini or delete\n"
        "; them -- they do nothing). The rear and surround chains carry\n"
        "; their own placement and room EQ (v9.7.0/v9.9.0), so v8.5.1's\n"
        "; peaking boost on ch5/ch6 is gone and the wide fold is\n"
        "; bit-exact again.\n"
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
        ";     drift, the offset is device silicon; the scheduled center deep\n"
        ";     resync re-primes it every deep_resync_min minutes (no meter sees\n"
        ";     it).\n"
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
        "; v9.20.0: the timer is live again; deep_resync_min is parsed (default\n"
        "; 30, 0 = off) and the scheduled reopen is silent.\n"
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
static bool parseLegCalKey(const std::string& key, int* leg, int* band)
{
    if (key.size() < 10 || key.size() > 11) return false;
    if (key.compare(0, 3, "leg") != 0) return false;
    if (key[3] < '1' || key[3] > '3') return false;
    if (key.compare(4, 5, "_cal_") != 0) return false;
    for (size_t i = 9; i < key.size(); ++i)
        if (key[i] < '0' || key[i] > '9') return false;
    if (key[9] == '0') return false;
    const int n = atoi(key.c_str() + 9);
    if (n < 1 || n > TS_EQ_BANDS) return false;
    *leg = key[3] - '1';
    *band = n - 1;
    return true;
}
static bool legCalKeySet(const std::string& key, const std::string& val)
{
    int leg = 0, band = 0;
    if (!parseLegCalKey(key, &leg, &band)) return false;
    g_cfg.legCalDb[leg][band] = (float)atof(val.c_str());
    return true;
}
static bool parseAvgCalKey(const std::string& key, int* band)
{
    if (key.size() < 9 || key.size() > 10) return false;
    if (key.compare(0, 8, "avg_cal_") != 0) return false;
    for (size_t i = 8; i < key.size(); ++i)
        if (key[i] < '0' || key[i] > '9') return false;
    if (key[8] == '0') return false;
    const int n = atoi(key.c_str() + 8);
    if (n < 1 || n > TS_MIC_BANDS) return false;
    *band = n - 1;
    return true;
}
static bool avgCalKeySet(const std::string& key, const std::string& val)
{
    int band = 0;
    if (!parseAvgCalKey(key, &band)) return false;
    g_cfg.calAvgDb[band] = (float)atof(val.c_str());
    return true;
}
void cfgSanitize() {
    if (g_cfg.delay1Ms < 0.0f)   g_cfg.delay1Ms = 0.0f;
    if (g_cfg.delay1Ms > 1000.0f) g_cfg.delay1Ms = 1000.0f;
    if (g_cfg.delay2Ms < 0.0f)   g_cfg.delay2Ms = 0.0f;
    if (g_cfg.delay2Ms > 1000.0f) g_cfg.delay2Ms = 1000.0f;
    if (g_cfg.offset3Ms < 0.0f)   g_cfg.offset3Ms = 0.0f;
    if (g_cfg.offset3Ms > 1000.0f) g_cfg.offset3Ms = 1000.0f;
    if (g_cfg.legCalBands != TS_EQ_BANDS || g_cfg.legCalVer != kLegCalVer) {

        memset(g_cfg.legCalDb, 0, sizeof(g_cfg.legCalDb));
        memset(g_cfg.calAvgDb, 0, sizeof(g_cfg.calAvgDb));
        g_cfg.legCalBands = TS_EQ_BANDS;
        g_cfg.legCalVer = kLegCalVer;
    }
    for (int l = 0; l < 3; ++l)
        for (int i = 0; i < TS_EQ_BANDS; ++i) {
            if (g_cfg.legCalDb[l][i] < -18.0f) g_cfg.legCalDb[l][i] = -18.0f;
            if (g_cfg.legCalDb[l][i] >  18.0f) g_cfg.legCalDb[l][i] =  18.0f;
        }
    for (int i = 0; i < TS_MIC_BANDS; ++i) {
        if (g_cfg.calAvgDb[i] < -24.0f) g_cfg.calAvgDb[i] = -24.0f;
        if (g_cfg.calAvgDb[i] >  24.0f) g_cfg.calAvgDb[i] =  24.0f;
    }
}
int g_themeSaved = 0;
int g_guiWinX = -99999, g_guiWinY = -99999;
bool loadIni(const char* path) {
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
        if (key == "out1ms"            ||
            key == "out2ms"            ||
            key == "buffer_size"       ||
            key == "capture_exclusive" || key == "exclusive" ||
                 key == "align_modes"       || key == "clock_sync" ||
                 key == "auto_resync"       || key == "drift_guard" ||
                 key == "power_guard"       || key == "yield_default" ||
                 key == "center_gate"       || key == "center_upmix_guard" ||
                 key == "drop_correct"      ||
                 key == "ring1_ms"         ||
                 key == "ring2_ms"         ||
                 key == "cap_ms"           ||
                 key == "volume_follow"    ||
                 key == "drift_correct_ms" ||
                 key == "drift_interval_ms"||
                 key == "ks_period_frames" ||
                 key == "ks_periods"       ||
                 key == "backend1"         ||
                 key == "backend2"         ||
                 key == "background"        || key == "pin_outputs" ||
                 key == "lfe_fold") { }
        else if (key == "input_device")   g_cfg.inputDevice = val;
        else if (key == "input_is_output")  g_cfg.inputIsOutput = !isOff(val);
        else if (key == "packet_mode")     g_cfg.packetMode = !isOff(val);
        else if (key == "audio_clock") {
            if      (val == "leg1" || val == "1") g_cfg.audioClock = 0;
            else if (val == "leg2" || val == "2") g_cfg.audioClock = 1;
            else if (val == "leg3" || val == "3") g_cfg.audioClock = 2;
            else if (isOff(val))                  g_cfg.audioClock = -1;
            else g_cfg.audioClock = 0;
        }
        else if (key == "output_device1") g_cfg.outputDevice1 = val;
        else if (key == "output_device2") g_cfg.outputDevice2 = val;
        else if (key == "output_device3") g_cfg.outputDevice3 = val;
        else if (key == "output_device4") g_cfg.outputDevice4 = val;
        else if (key == "gain_l")         g_cfg.gainL = (float)atof(val.c_str());
        else if (key == "gain_r")         g_cfg.gainR = (float)atof(val.c_str());
        else if (key == "gain_lfe")       g_cfg.gainLfe = (float)atof(val.c_str());
        else if (key == "gain_center")    g_cfg.gainCenter = (float)atof(val.c_str());
        else if (key == "gain_rl")        g_cfg.gainRl     = (float)atof(val.c_str());
        else if (key == "gain_rr")        g_cfg.gainRr     = (float)atof(val.c_str());
        else if (key == "gain_sl")        g_cfg.gainSl     = (float)atof(val.c_str());
        else if (key == "gain_sr")        g_cfg.gainSr     = (float)atof(val.c_str());
        else if (key == "center_eq")      g_cfg.centerEq     = !isOff(val);
        else if (key == "center_eq_freq") g_cfg.centerEqFreq = (float)atof(val.c_str());
        else if (key == "center_eq_gain") g_cfg.centerEqGain = (float)atof(val.c_str());
        else if (key == "center_eq_q")    g_cfg.centerEqQ    = (float)atof(val.c_str());
        else if (key == "parallel_mix")       g_cfg.parallelMix      = !isOff(val);
        else if (key == "surround_bass" || key == "surround_bass_freq" ||
                 key == "surround_bass_gain" || key == "surround_bass_q") ;
        else if (key.rfind("eq_slot", 0) == 0 && key.size() > 8 &&
                 key[7] >= '1' && key[7] <= '5') {
            const int n = key[7] - '1';
            const std::string t = key.substr(8);
            if      (t == "_on")   g_cfg.eqSlotOn[n] = !isOff(val);
            else if (t == "_freq") g_cfg.eqSlotF[n]  = (float)atof(val.c_str());
            else if (t == "_gain") g_cfg.eqSlotG[n]  = (float)atof(val.c_str());
            else if (t == "_q")    g_cfg.eqSlotQ[n]  = (float)atof(val.c_str());
        }
        else if (key == "deep_resync_min") {
            const int m = atoi(val.c_str());
            g_cfg.deepResyncMin = (m > 0) ? (unsigned)m : 0;
        }
        else if (key == "delay1_ms")      g_cfg.delay1Ms = (float)atof(val.c_str());
        else if (key == "delay2_ms")      g_cfg.delay2Ms = (float)atof(val.c_str());
        else if (key == "offset3_ms")     g_cfg.offset3Ms = (float)atof(val.c_str());
        else if (key == "out2_first")     g_cfg.out2First = true;
        else if (key == "volume_endpoint") ;
        else if (key == "chimes")         g_cfg.chimes        = !isOff(val);
        else if (key == "chime_gain")     g_cfg.chimeGain     = (float)atof(val.c_str());
        else if (key == "leg_cal_on")     g_cfg.legCalOn  = !isOff(val);
        else if (key == "leg_cal_mic")    g_cfg.legCalMic = val;
        else if (key == "leg_cal_bands")  g_cfg.legCalBands = atoi(val.c_str());
        else if (key == "leg_cal_ver")    g_cfg.legCalVer = atoi(val.c_str());
        else if (legCalKeySet(key, val)) { }
        else if (avgCalKeySet(key, val)) { }
        else if (key == "gui_theme") {
            g_themeSaved = atoi(val.c_str());
            if (g_themeSaved < 0 || g_themeSaved > 10) g_themeSaved = 0;
        }
        else if (key == "startup_engine") g_cfg.startupEngine = !isOff(val);
        else if (key == "gui_window_x") g_guiWinX = atoi(val.c_str());
        else if (key == "gui_window_y") g_guiWinY = atoi(val.c_str());
    }
    fclose(f);
    cfgSanitize();
    return true;
}
static std::string boolText(bool b) { return b ? "on" : "off"; }
static std::string cfgValueText(const std::string& key) {
    char b[512];
    {
        int leg = 0, band = 0;
        if (parseLegCalKey(key, &leg, &band)) {
            snprintf(b, 64, "%.2f", g_cfg.legCalDb[leg][band]);
            return b;
        }
        if (parseAvgCalKey(key, &band)) {
            snprintf(b, 64, "%.2f", g_cfg.calAvgDb[band]);
            return b;
        }
    }
    if      (key == "delay1_ms")         { snprintf(b, 64, "%g", g_cfg.delay1Ms); return b; }
    else if (key == "delay2_ms")         { snprintf(b, 64, "%g", g_cfg.delay2Ms); return b; }
    else if (key == "offset3_ms")        { snprintf(b, 64, "%g", g_cfg.offset3Ms); return b; }
    else if (key == "gain_l")            { snprintf(b, 64, "%g", g_cfg.gainL);     return b; }
    else if (key == "gain_r")            { snprintf(b, 64, "%g", g_cfg.gainR);     return b; }
    else if (key == "gain_lfe")          { snprintf(b, 64, "%g", g_cfg.gainLfe);   return b; }
    else if (key == "gain_center")       { snprintf(b, 64, "%g", g_cfg.gainCenter);return b; }
    else if (key == "gain_rl")           { snprintf(b, 64, "%g", g_cfg.gainRl);   return b; }
    else if (key == "gain_rr")           { snprintf(b, 64, "%g", g_cfg.gainRr);   return b; }
    else if (key == "gain_sl")           { snprintf(b, 64, "%g", g_cfg.gainSl);   return b; }
    else if (key == "gain_sr")           { snprintf(b, 64, "%g", g_cfg.gainSr);   return b; }
    else if (key == "chime_gain")        { snprintf(b, 64, "%g", g_cfg.chimeGain); return b; }
    else if (key == "leg_cal_on")        return boolText(g_cfg.legCalOn);
    else if (key == "leg_cal_mic")       return g_cfg.legCalMic;
    else if (key == "leg_cal_bands")     { snprintf(b, 64, "%d", TS_EQ_BANDS); return b; }
    else if (key == "leg_cal_ver")       { snprintf(b, 64, "%d", kLegCalVer); return b; }
    else if (key == "center_eq_freq")    { snprintf(b, 64, "%g", g_cfg.centerEqFreq); return b; }
    else if (key == "center_eq_gain")    { snprintf(b, 64, "%g", g_cfg.centerEqGain); return b; }
    else if (key == "center_eq_q")       { snprintf(b, 64, "%g", g_cfg.centerEqQ); return b; }
    else if (key == "parallel_mix")      return boolText(g_cfg.parallelMix);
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
    else if (key == "out2_first")        return boolText(g_cfg.out2First);
    else if (key == "chimes")            return boolText(g_cfg.chimes);
    else if (key == "input_device")      return g_cfg.inputDevice;
    else if (key == "input_is_output")   return boolText(g_cfg.inputIsOutput);
    else if (key == "packet_mode")      return boolText(g_cfg.packetMode);
    else if (key == "audio_clock") {
        switch (g_cfg.audioClock) {
            case -1: return "off";
            case 1:  return "leg2";
            case 2:  return "leg3";
            default: return "leg1";
        }
    }
    else if (key == "output_device1")    return g_cfg.outputDevice1;
    else if (key == "output_device2")    return g_cfg.outputDevice2;
    else if (key == "output_device3")    return g_cfg.outputDevice3;
    else if (key == "output_device4")    return g_cfg.outputDevice4;
    else if (key == "volume_endpoint")   return g_cfg.inputDevice;
    else if (key == "gui_theme")        { snprintf(b, 64, "%u", (unsigned)g_theme); return b; }
    else if (key == "startup_engine")   return boolText(g_cfg.startupEngine);
    else if (key == "gui_window_x")     { snprintf(b, 64, "%d", g_guiWinX); return b; }
    else if (key == "gui_window_y")     { snprintf(b, 64, "%d", g_guiWinY); return b; }
    return "";
}
static const char* kIniKeys[] = {
    "delay1_ms", "delay2_ms", "offset3_ms",
    "input_device", "input_is_output", "packet_mode",
    "audio_clock",
    "output_device1", "output_device2",
    "output_device3",
    "output_device4",
    "gain_l", "gain_r", "gain_rl", "gain_rr", "gain_sl", "gain_sr", "gain_lfe", "gain_center",
    "center_eq", "center_eq_freq", "center_eq_gain", "center_eq_q",
    "parallel_mix",
    "eq_slot1_on", "eq_slot1_freq", "eq_slot1_gain", "eq_slot1_q",
    "eq_slot2_on", "eq_slot2_freq", "eq_slot2_gain", "eq_slot2_q",
    "eq_slot3_on", "eq_slot3_freq", "eq_slot3_gain", "eq_slot3_q",
    "eq_slot4_on", "eq_slot4_freq", "eq_slot4_gain", "eq_slot4_q",
    "eq_slot5_on", "eq_slot5_freq", "eq_slot5_gain", "eq_slot5_q",
    "chimes", "chime_gain",
    "leg_cal_on", "leg_cal_mic", "leg_cal_bands", "leg_cal_ver",
    "gui_theme",
    "startup_engine",
    "gui_window_x",
    "gui_window_y",
};

static bool calKeyStale(const std::string& k) {
    size_t d = 0;
    if (k.size() > 9 && k.compare(0, 3, "leg") == 0 && k[3] >= '1' && k[3] <= '3'
        && k.compare(4, 5, "_cal_") == 0) d = 9;
    else if (k.size() > 8 && k.compare(0, 8, "avg_cal_") == 0) d = 8;
    else return false;
    if (d >= k.size()) return false;
    for (size_t i = d; i < k.size(); ++i)
        if (k[i] < '0' || k[i] > '9') return false;
    return true;
}
bool guiSaveIni() {
    std::vector<std::string> lines;
    if (FILE* f = fopen(g_guiIniPath.c_str(), "r")) {
        char l[2048];
        while (fgets(l, sizeof(l), f)) lines.push_back(l);
        fclose(f);
        CopyFileA(g_guiIniPath.c_str(), (g_guiIniPath + ".bak").c_str(), FALSE);
    }
    std::vector<std::string> keys;
    for (size_t k = 0; k < sizeof(kIniKeys) / sizeof(kIniKeys[0]); ++k)
        keys.push_back(kIniKeys[k]);
    for (int l = 1; l <= 3; ++l)
        for (int b = 1; b <= TS_EQ_BANDS; ++b) {
            char kb[24];
            snprintf(kb, sizeof(kb), "leg%d_cal_%d", l, b);
            keys.push_back(kb);
        }
    for (int b = 1; b <= TS_MIC_BANDS; ++b) {
        char kb[24];
        snprintf(kb, sizeof(kb), "avg_cal_%d", b);
        keys.push_back(kb);
    }
    std::vector<bool> seen(keys.size(), false);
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
            for (size_t k = 0; k < keys.size(); ++k)
                if (key == keys[k]) { isKey = true; keyIdx = k; break; }
        }
        if (isKey) {
            seen[keyIdx] = true;
            out += head.substr(0, eq + 1) + " " + cfgValueText(key) + "\r\n";
            continue;
        }
        if (eq != std::string::npos && calKeyStale(key)) continue;
        out += s;
    }
    bool appended = false;
    for (size_t k = 0; k < keys.size(); ++k) {
        if (seen[k]) continue;
        if (!appended) { out += "\r\n; added by the twinspeak control window\r\n"; appended = true; }
        out += keys[k] + " = " + cfgValueText(keys[k]) + "\r\n";
    }
    FILE* f = fopen(g_guiIniPath.c_str(), "w");
    if (!f) return false;
    fputs(out.c_str(), f);
    fclose(f);
    return true;
}
