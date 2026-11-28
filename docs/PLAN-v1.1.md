# GOD ATOM v1.1 — tone fix and before/after display

Status: approved and implemented in v1.1.0.

This plan is based on running a user's song bounce through the current v1.0.0 engine, plus public writing about Cradle's The God Particle. Nothing here has been heard in FL yet.

---

## Short version (for approval)

v1.0 made the song **thinner and more saturated**. That is real, and we measured it.

The built-in tone curve does **not** cut the lows. It actually boosts them. The thinning comes from the **low-band compressor taking much more off the bass than the mids**, then adding the same makeup gain to every band, plus **saturation that is too hot on the highs**, plus the **default limiter (+5 dB)** smashing an already-loud mix. After matching loudness, bass is down about 2 dB and the air/highs are up about 4–6 dB. Punch is cut in half.

v1.1 will:

1. **Keep the low end full** by raising the low-band compressor threshold and adding slow bass-weight makeup, so glue does not tilt the tone.
2. **Ease the saturation**, especially in the highs, so it warms instead of fizzing.
3. **Soften the factory Default limiter** from +5 to +2 dB (existing FL projects keep their saved +5). Add a **Loud** factory preset that is the old Default, for people who mix into it from the start.
4. **Leave the Atom house curve alone** (it is not the problem, and it matches the best public measurement of The God Particle).
5. **Show what it is doing** with a live before/after spectrum in the black display, difference shaded, level-matched by default, plus the gain-reduction meters we already have. Cheap on CPU.

Saved user presets and existing FL projects must still load. Parameter names and ranges stay the same. Still VST3 only, small, resizable, high contrast.

A level-matched remake of the same measurements on this song must show **no low-end loss** and **less harshness** before we call it done.

---

## 1. What we measured (v1.0.0 Default on the song)

The bounce is the same one from the mix-feedback pass: 2:49, 44.1 kHz, 32-bit float, integrated **−14.8 LUFS**, true peak **+3.3 dBTP**, crest **19.9 dB**. It is already at streaming loudness and already goes past 0 dB, especially in the last chorus.

Processed at **1×**, Default preset (Amount 100%, EQ flat, limiter +5 dB, all sections on), then compared to a delayed dry copy. “Level-matched” means the processed file was turned down so mid RMS matches the dry file, then we compared tone. That is what you hear when Auto-gain compare is on, or when you ignore the loudness jump.

### Loudness and punch (not level-matched)

| Setting | LUFS | True peak | Sample peak | Crest | How much we had to turn it down to match dry |
|---|---:|---:|---:|---:|---:|
| Dry | −14.8 | +3.3 | +3.28 | 19.9 dB | 0 |
| Default | **−8.0** | +0.8 | −0.10 | **10.0 dB** | −6.2 dB |
| Indie | −9.8 | +0.7 | −0.10 | 11.7 dB | −4.5 dB |
| Character only (limiter off) | −11.1 | +0.3 | −0.10 | 13.1 dB | −3.1 dB |
| Default, Input −6 dB | −10.0 | +0.3 | −0.10 | 11.9 dB | −4.3 dB |

Default makes the song about **7 dB louder** and cuts crest almost in half (19.9 → 10.0 dB). That is a lot of smash for a mix that was already at −14.8 LUFS with overs.

The limiter’s sample-peak ceiling holds (−0.10 dBFS), but ffmpeg still saw **+0.8 dBTP**. The current 4-point true-peak check is a bit loose. A small tighter detector belongs in v1.1.

### Level-matched tonal change by band (dB vs dry)

| Setting | 20–60 Hz | 60–150 | 150–500 | 500–2k | 2–6k | 6–12k | 12–20k |
|---|---:|---:|---:|---:|---:|---:|---:|
| **Default (full chain)** | **−2.0** | **−1.0** | −0.7 | **+3.9** | +2.6 | **+4.0** | **+5.8** |
| Indie | −1.6 | −0.8 | −0.8 | +3.7 | +3.2 | +4.0 | +6.0 |
| House curve only | +0.4 | +0.2 | −0.5 | +0.7 | −1.2 | −2.1 | −1.7 |
| Compressor only | −2.2 | −1.1 | +0.1 | +2.9 | +3.6 | +4.5 | +5.2 |
| Saturation only | −0.6 | −0.3 | 0.0 | +1.0 | +1.3 | +1.7 | +2.4 |
| Limiter only | −0.8 | −0.1 | +0.2 | +0.2 | +0.1 | +0.5 | +0.4 |
| Character, limiter off | −2.4 | −1.4 | −0.6 | +4.2 | +3.3 | +4.2 | +6.4 |
| Default, Input −12 dB | −1.3 | −0.5 | −0.3 | +2.6 | +1.1 | +0.7 | +1.7 |

This is the “thinner but more saturated” shape: **bass down, mid and especially air up**. Indie (a typical slightly softer setting) does not fix it. Turning Input down helps a little but the same tilt is still there, so this is not only “the bounce was too hot.”

The last chorus is the worst (matched per section): **sub −3.1 dB, mid +5.2 dB, air +8.2 dB**. Side air on the whole song is **+10.6 dB**.

### What the compressor actually did on this song

Average gain reduction, Default:

- Low band (below ~500 Hz): **−6.1 dB** average, **−13.9 dB** peak
- Mid band (500 Hz–10 kHz): **−1.4 dB** average, **−6.4 dB** peak
- High band (above ~10 kHz): **0 dB** — it never moved
- Limiter: **−1.4 dB** average, **−6.9 dB** peak

The high band is only the air above 10 kHz, and this mix is not very bright there, so it is never compressed. The low band includes all the bass *and* the 200–500 Hz area, and this song is bass-heavy, so that band is worked much harder. Makeup is a flat **+2.5 dB** on every band, which cannot put the missing bass back.

### Harmonics (THD)

Odd-harmonic only, as designed (H2 is essentially none).

| Tone | Sat only | Full character |
|---|---:|---:|
| 100 Hz at −12 dBFS | 1.6% (H3 at −36 dB) | 0.8% |
| 100 Hz at −6 dBFS | **5.7%** (H3 at −25 dB) | 1.4% |
| 1 kHz at −12 dBFS | 1.8% | 1.5% |
| 1 kHz at −6 dBFS | **5.9%** | 2.8% |
| 4 kHz at −12 dBFS | 2.5% (high band is driven 15% harder) | 1.4% |

At mix-bus levels, 5–6% THD from the saturator alone is a lot. That is a clear source of the “more saturated” / harsher top.

### Plots

All saved under `/workspace/mastering/diag/`:

- `v11-spectrum-default.png` — level-matched before/after spectrum + difference for Default
- `v11-spectrum-indie.png` — same for Indie
- `v11-spectrum-compare.png` — Default vs Indie vs Input −6 dB
- `v11-spectrum-ablation.png` — each stage on its own
- `v11-bands-ablation.png` — band deltas by stage
- `v11-bands-settings.png` — band deltas by setting
- `v11-bands-sections-default.png` — Default on each section of the song
- `v11-bands-mid-side.png` — mid vs side, Default
- `v11-static-fr.png` — house-curve theory vs measured pink noise, including a hot −6 dBFS Default pass
- `v11-thd.png` — THD bars
- `v11-loudness-dynamics.png` — LUFS, crest, true peak
- `v11-metrics.json` — raw numbers

Rendered intermediates are in `/workspace/mastering/diag/v11_work/` (not needed to read the plan).

---

## 2. Cause, in the code

Signal path: Input → 3-band EQ (flat at Default) → house / Atom curve → 3-band compressor → side high tilt → 3-band saturation → limiter +5 dB → output → hard ceiling at −0.1 dBFS.

**The house curve is not cutting the lows.** At Amount 100% it is a low shelf at 150 Hz of **+3.0 dB**, a wide mid bell at 800 Hz of **+3.5 dB**, a mid-channel high shelf at 10 kHz of **+1.0 dB**, and a side high shelf of **+4.0 dB**, plus a side tilt of **+1.5 dB** at 8 kHz. When we ran only that curve and level-matched it, bass went *slightly up* and the highs went *down*. So if you only heard the tone curve, this plugin would sound a bit fuller and a bit darker — not thinner.

**The compressor is the main reason it gets thinner.** Thresholds are −24 / −22 / −20 dB (low / mid / high), ratio 2.5, a very wide 18 dB knee, and a single **+2.5 dB makeup on all three bands**. On this bass-heavy song the low band is reduced about 4.5 dB more than the mid band, and the high band is not reduced at all. After the flat makeup, lows are behind, mids and highs are ahead. Level-matching then makes the bass dip even clearer. This still happens with the limiter off, and still happens with Input turned down 12 dB, so it is a structural tilt, not just “too loud into the limiter.”

**Saturation adds the extra fizz.** Drive at Amount 100% is **2.2**, and the high band is driven **1.15×** harder than the mid. The low band is already a bit gentler (0.85×), which is good, but not enough to offset the compressor tilt. After level-matching, sat-only still costs a little bass and adds 1.7–2.4 dB of high/air.

**The default limiter is too much on a finished, already-hot mix.** +5 dB of limiter input, on a file whose true peak is already +3.3 dB, means the limiter has to pull down as much as **6.9 dB**. Crest falls from 19.9 to 10.0 dB. That is lost kick/bass punch, which also reads as thinner. The hard −0.1 dBFS safety clip also bites when the house curve boosts a mix that already overs (even house-only gets pinned at the ceiling).

Together: bass is compressed away, mids stay up, highs are boosted and saturated and never compressed, then the whole thing is slammed louder. That is exactly “thinner but more saturated.”

---

## 3. What The God Particle actually does (public info, with confidence)

Cradle does not publish the inner coefficients. We are not copying hidden code. This is what public sources say, and how sure we can be.

**Static house curve (high confidence).** A careful PluginDoctor measurement of The God Particle 1.2.4.0, with the compressor held out of the way, is in a public VI-Control post (Sipi Ovaska). At Amount 100% it boosts lows below 150 Hz by about **3 dB** (mid and side), mids by about **3.5 dB**, and highs by about **1 dB mid / 4 dB side**. At 200% the mids and side highs go up more; bass barely moves further. Our Atom curve was written to those published numbers, and our own math matches them. This is the most solid public measurement we have.

**“Boost mids, cut highs, cut lows” is only partly right.** The mid boost is real. A “high cut” is what some reviewers *hear*, because the house curve boosts lows and mids more than the mid-channel highs, so after you ignore loudness it can sound slightly darker on top (Matty Harris, who beta-tested it, calls this a “notable high-frequency roll-off”; a Gearspace / VI-Control comment says it “sucks all the brightness out”). That is a *relative* roll-off, not a literal high cut, and the *side* highs are actually boosted. **A low cut is not supported.** The measured house curve boosts the lows. If someone heard thinner lows on the real plugin, it was probably the compressor and limiter on bass-heavy material — the same thing we just measured here — but we do not have The God Particle to put on this song, so that last part is only a guess (low confidence).

**Default limiter +5 dB is confirmed** (Cradle team, quoted in Everything Recording). Reviews also say it can sound hyped, dull, or too wide, and that it works best if you mix into it from the start, not if you drop it last on an already-loud bounce. That last point matters here: this song was already at streaming loudness with overs.

**Bottom line for v1.1:** we should not reshaping the house curve into “boost mids, cut lows and highs.” That would be chasing a memory that the best public measurement does not support, and it would not have fixed this song. We should keep the published-style curve and stop the compressor, saturator, and default limiter from undoing the low end and fizzing the top.

---

## 4. Tone fixes (concrete)

Keep the Atom house-curve *targets* at Amount 100% and 200% the same, unless the post-fix measurements still show harsh side air (see fallback below). Change the dynamics, the saturation, and the factory Default limiter.

### 4.1 Keep the low end (main fix)

In `Engine.h`:

- Raise `compThreshLo` from **−24 dB to −20 dB**, so the low band is not the most eager. Mid stays −22, high stays −20. Ratio and knee stay as they are.
- Replace the flat `compMakeupDb = 2.5` on all bands with **per-band makeup**:
  - Mid and high still get the current 2.5 dB × Amount wet.
  - Low gets that same makeup, **plus a slow bass-weight catch-up**: a smoothed (about 300 ms) boost of roughly `0.9 × (mid GR − low GR)` in dB.
  - That restores long-term bass weight to the house curve, without undoing the short-term glue (fast GR still ducks peaks).
  - Clamp the extra low makeup so it cannot run away (for example 0 to +8 dB).

This is the change that should erase the measured bass dip.

### 4.2 Gentler saturation

At Amount 100%, drive goes from **2.2 to 1.5** (`1.0 + 0.5 × amount/100`). At Amount 200%, from **4.2 to 2.5**.

Band drive multipliers:

- Low: **0.70** (was 0.85) — protect bass fundamentals
- Mid: **1.00** (unchanged)
- High: **0.85** (was 1.15) — highs should not be the most saturated band

Target on test tones, Amount 100%, sat path: about **0.5–0.8% THD** at −12 dBFS / 1 kHz (was 1.8%), and under **~2.5%** at −6 dBFS (was 5.9%). Still odd-harmonic only, still three-band.

### 4.3 Softer factory Default limiter, same ceiling

- Factory **Default** limiter changes from **+5 dB to +2 dB**. Ceiling stays **−0.1 dBFS**.
- Add a factory preset named **Loud**: Amount 100%, EQ flat, limiter **+5 dB** — the old Default, for people who mix into the plugin from the start the way the tutorials describe.
- **Late Night** stays the loud/club preset (Amount 130%, limiter +7).
- Existing FL projects and saved user presets keep whatever limiter value they already stored. Only a *new* Default load, or a new instance, gets +2.
- Tighten the true-peak detector a little (cheaper 8-point interpolator or a short 4× oversampled peak check in the lookahead) so Default on this song does not leak +0.8 dBTP. Still no change to reported latency at 1× (64 samples).
- Soften the final safety clip in the last 0.3 dB before the ceiling (short tanh) so already-over material does not hard-clip as harshly when the limiter is off or set low.

### 4.4 Fallback, only if the new measurements still look harsh

If, after 4.1–4.3, level-matched air (12–20 kHz) on this song is still more than about **+2.5 dB**, or side air is still obviously wild, trim the side high shelf at Amount 100% from +4.0 to +2.5 dB and the side tilt from +1.5 to +1.0 dB, and update the Atom-curve tests. Do not cut the lows in the house curve.

### 4.5 What we will not do

- Will not turn the house curve into a mid boost with low and high cuts.
- Will not change crossovers (500 Hz and 10 kHz) in v1.1 — that would be a bigger character change and is not required to fix this.
- Will not change Amount, EQ, or Input/Output ranges, or parameter IDs.
- Will not merge KLIPPER into this plugin.

---

## 5. Visual: live before/after spectrum

The user asked to see what it is doing, for example a line before and after. The most honest, cheap display is a **live before/after spectrum with the difference shaded**, plus the **gain-reduction meters we already have**.

### Why this, not only a static EQ curve

A static “house curve” line would show the +3 dB bass boost and would *lie* about what happened to this song. The damage is from the compressor and saturator, which a frozen curve cannot show. A live spectrum of the actual audio shows the bass dip and the air rise as they happen.

### Design

- Lives in the black glass display, in the space to the right of the Amount readout / particle field and left of the GR meters. The particle field can shrink a little. Window stays 1040×430 at 100% scale, still resizable, still high contrast.
- Two traces, log frequency 20 Hz–20 kHz, about −60 to 0 dB vertical:
  - **Before:** thin light-grey line (after Input gain, before EQ / character / limiter).
  - **After:** brighter mint line (`#8CD4BE`) (after the limiter, before Output gain).
  - **Difference:** green fill where after is above before, amber/red fill where after is below. This is the “what did you just do to my bass / air” view.
- **Level-matched on by default**, using a short sliding RMS (about 400 ms) so the plot shows tone, not “it got louder.” A small **MATCH** pill on the analyzer toggles raw vs matched. It can follow the existing Auto-gain compare setting, and still be clickable on its own.
- Keep the existing High / Mid / Low GR meters and the limiter GR meters. They stay the honest dynamics readout; the spectrum stays the honest tonal readout.
- Peaks already turn red above 0 dBFS. No extra toys.

### CPU

- Mid-channel (or L+R average) only, **2048-point FFT**, ~24 updates per second, Hann window, light 1/3-octave or log-bin smoothing, and a short peak-hold decay so the line is readable.
- Fill a lock-free snapshot from the audio thread (copy 2048 samples of pre and post). Do the FFT on the message thread / a timer, not in `processBlock`.
- This is cheap: two 2048 FFTs, 24 times a second, is tiny next to the existing filter and limiter work. If Animation is off, the particle field stops; the analyzer stays on unless we add a tiny “Analyzer” toggle in Settings (on by default).
- No extra oversampling, no per-pixel shader, no GPU.

### Editor state

The MATCH / analyzer-on flags are UI settings, like Animation. They are not new automatable parameters, so they cannot break project or preset loading.

---

## 6. Compatibility

- Plugin version becomes **1.1.0**. Parameter IDs, version-1 `ParameterID`s, ranges, and names stay the same (`input`, `output`, `eqHigh`, `eqMid`, `eqLow`, `amount`, `limiter`, `eqOn`, `characterOn`, `limiterOn`, `extSC`, `oversample`, `meterMode`, `animation`, `autoGain`, `uiScale`).
- FL projects that already have GOD ATOM on the master will load with the **saved knob values**, including limiter at +5 if that is what was saved. They will pick up the new compressor / saturation sound, which is the point of the fix.
- User presets in `~/Library/Audio/Presets/GOD ATOM` keep working.
- Factory list: Default (limiter now +2), Indie, Ambient, Late Night, Folk, Glue Only, Wide Air, Quiet Mix, plus new **Loud** (old Default).
- Amount 0, character off, and Bypass stay **bit-exact** delayed copies when EQ is flat and the limiter is off, Input and Output at 0.
- Latency report is unchanged at 1× (64 samples), and still correct at 2× / 4× / 8×.

---

## 7. Test plan

All existing engine tests, plugin tests, and **pluginval at strictness 10** must still pass. CI still builds a macOS universal VST3 on `macos-15-intel`. Hard rules stay: latency reported correctly, ceiling −0.1 dBFS, Bypass / Amount 0 null when the rest is flat, no NaNs.

### New engine tests (synthetic, no need to put the song in the public repo)

- **Bass-weight test.** A bass-heavy fixture (for example 50 Hz + 200 Hz + 1 kHz + 8 kHz at known levels, crest similar to a mix). Default, level-matched to the delayed dry: energy in 20–60 Hz and 60–150 Hz must not fall more than **0.3 dB**. Energy in 6–12 kHz and 12–20 kHz must not rise more than **2.0 dB**. Same test at Input 0 and Input −6.
- **v1.0 regression check** on a stored “old behaviour” hook or a documented fixture result, so we know v1.1 is actually better, not just different.
- **THD caps** at Amount 100%, 1×, limiter off: 1 kHz at −12 dBFS, THD below **1.0%**; at −6 dBFS, below **2.5%**. Still odd-only (H2 at least 40 dB below H3).
- **House curve** at Amount 100% and 200%, compressor held out, still matches the documented Atom targets (unless the side-high fallback in 4.4 is taken, in which case those targets are updated and tested).
- **Bass makeup stability:** a sudden low-frequency burst must not cause a slow bass “breathe” of more than a small tolerance after the burst (the 300 ms smoother should be set so this passes).
- **True-peak:** pathological transients stay at or under −0.1 dBTP within a tight epsilon (tighter than v1.0 if we upgrade the detector).
- Every existing control-moves-the-sound, mid-only detection, limiter ceiling, oversampling aliasing, and LUFS meter test still passes.

### Song measurement (local, required before handover)

Re-run the same level-matched analysis on the test song at Default and Indie, and save new plots next to the v1.0 ones (`diag/v11-after-*.png`). **Pass bar:**

- Level-matched 20–60 Hz and 60–150 Hz: **≥ −0.3 dB** vs dry (no low-end loss). A small leftover boost (up to about +1 dB) is fine.
- Level-matched 6–12 kHz: **≤ +2.0 dB**. 12–20 kHz: **≤ +2.5 dB**.
- Crest at Default must stay closer to the dry 19.9 dB than v1.0’s 10.0 dB — aim for **at least 14 dB**, not a brickwall smash. LUFS will still go up (limiter +2 plus character), but should not jump from −14.8 to −8.
- Last chorus, matched per section: sub not below −0.5 dB, air not above +3 dB (v1.0 was −3.1 and +8.2).
- Indie and Default-with-Input-−6 must also meet the bass floor.

Until those numbers are met, it is not done — we fix and measure again, we do not hand over a “should be fine.”

### Plugin / UI

- New screenshots in `diag/`: analyzer with MATCH on, MATCH off, Amount 0 (traces should sit on top of each other), and Default on a noise or music buffer so the difference fill is visible.
- Analyzer must not change the audio (null test with analyzer on vs off).
- Turning MATCH on/off must not change the audio, only the drawing.
- UI still resizes at 75 / 100 / 125 / 150 / 200% and by corner drag, high contrast preserved (mint on black).
- pluginval 10 SUCCESS on the universal binary, same as v1.0.

---

## 8. Build and delivery (after approval only)

- Build everything in one go and self-check (engine tests, plugin tests, song measurements, pluginval 10, CI universal zip).
- Version 1.1.0, same public repo `koobacorp/godatom`, ordinary commit (no force-push).
- Do **not** install on the Mac until asked. Zip on the box, copy into `REP PLUG` only when asked, same install routine as v1.0.
- No paid compute. Public repo CI on `macos-15-intel` as before.
- Nothing is verified until it is heard in FL.

---

## 9. What success sounds like

On this song, at Default, after level-matching: the kick and bass stay as full as the dry bounce, the mid lift can still give it a bit of body, and the top should be a little polished, not thinner and fizzy. Bypass vs active with Auto-gain on should be a tone change, not a “where did my low end go.” The new spectrum should make that visible in real time: if the red/amber fill shows up under the bass, something is still wrong.
