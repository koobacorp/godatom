#!/usr/bin/env python3
"""Level-matched before/after analysis of rendered WAVs (see measure_render.cpp).
usage: analyze_song.py <renderdir> <plot_prefix> [--v10 v11-metrics.json]
Pass bar (PLAN-v1.1 section 7) is evaluated and printed; exit code 1 if it fails."""
import json, re, subprocess, sys
from pathlib import Path
import numpy as np, soundfile as sf
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

SR = 44100; LAT = 64
BANDS = [("sub 20–60 Hz",20,60),("bass 60–150 Hz",60,150),("low-mid 150–500 Hz",150,500),
         ("mid 500–2 kHz",500,2000),("upper mid 2–6 kHz",2000,6000),("high 6–12 kHz",6000,12000),("air 12–20 kHz",12000,20000)]
SECTIONS = [("full",0,169.45),("intro",0,48),("first_chorus",64,86),("peak_hook",86,102),("breakdown",102,127),("final_chorus",127,154)]

rd = Path(sys.argv[1]); prefix = sys.argv[2]
diag = Path("/workspace/mastering/diag")
v10 = None
if "--v10" in sys.argv:
    v10 = json.load(open(sys.argv[sys.argv.index("--v10") + 1]))["metrics"]

def load(name):
    x, sr = sf.read(str(rd / f"{name}.wav"), always_2d=True); assert sr == SR; return x
def mid(x): return 0.5 * (x[:,0] + x[:,1])
def rms_db(x): return 20*np.log10(max(np.sqrt(np.mean(x**2)),1e-12))
def peak_db(x): return 20*np.log10(max(np.max(np.abs(x)),1e-12))
def welch(sig, nper=8192):
    hop = nper//2; win = np.hanning(nper); acc = None; n = 0
    for i in range(0, len(sig)-nper+1, hop):
        sp = np.abs(np.fft.rfft(sig[i:i+nper]*win))**2
        acc = sp if acc is None else acc+sp; n += 1
    return np.fft.rfftfreq(nper, 1/SR), 10*np.log10(np.maximum(acc/n,1e-20)), acc/n
def band_db(sig, lo, hi):
    f,_,p = welch(sig); m = (f>=lo)&(f<hi); return 10*np.log10(max(p[m].sum(),1e-20))
def ebur(name):
    r = subprocess.run(["ffmpeg","-hide_banner","-nostats","-i",str(rd/f"{name}.wav"),"-filter_complex","ebur128=peak=true","-f","null","-"],capture_output=True,text=True)
    t = r.stderr
    return {"lufs": float(re.findall(r"I:\s+([+-]?\d+\.?\d*) LUFS",t)[-1]), "tp": float(re.findall(r"Peak:\s+([+-]?\d+\.?\d*) dBFS",t)[-1])}

names = [p.stem for p in sorted(rd.glob("*.wav"))]
dry = load("dry_bypass")[LAT:]; N = len(dry)
A = {n: load(n)[LAT:][:N] for n in names if n != "dry_bypass"}; A["dry_bypass"] = dry
M = {}
dmid = mid(dry)
for n, x in A.items():
    g = np.sqrt(np.mean(dmid**2))/max(np.sqrt(np.mean(mid(x)**2)),1e-12)
    xm = mid(x)*g
    e = ebur(n) if n != "dry_bypass" else ebur("dry_bypass")
    M[n] = {**e, "crest": peak_db(x)-rms_db(x), "peak": peak_db(x), "match_db": 20*np.log10(g),
            "delta": {b: band_db(xm,lo,hi)-band_db(dmid,lo,hi) for b,lo,hi in BANDS}}
SEC = {}
for n in [k for k in ("default","indie","loud","default_in-6") if k in A]:
    SEC[n] = {}
    for s,t0,t1 in SECTIONS:
        d = mid(dry[int(t0*SR):int(t1*SR)]); p = mid(A[n][int(t0*SR):int(t1*SR)])
        g = np.sqrt(np.mean(d**2))/max(np.sqrt(np.mean(p**2)),1e-12)
        SEC[n][s] = {b: band_db(p*g,lo,hi)-band_db(d,lo,hi) for b,lo,hi in BANDS}

# ---- table ----
print("\nLevel-matched band change (dB):")
print(f"{'cfg':<14}" + "".join(f"{b[:10]:>12}" for b,_,_ in BANDS) + "   LUFS   TP  crest")
for n,m in M.items():
    if n == "dry_bypass": continue
    print(f"{n:<14}" + "".join(f"{m['delta'][b]:12.2f}" for b,_,_ in BANDS) + f"  {m['lufs']:6.1f} {m['tp']:5.1f} {m['crest']:6.1f}")
print("dry          ", f"LUFS {M['dry_bypass']['lufs']} TP {M['dry_bypass']['tp']} crest {M['dry_bypass']['crest']:.1f}")
print("\nSections (Default, per-section matched):")
for s,v in SEC.get("default",{}).items(): print(f"  {s:<13}" + "".join(f"{v[b]:8.2f}" for b,_,_ in BANDS))

if 'default' not in M: sys.exit(0)

# ---- pass bar ----
fails = []
def chk(label, ok, val):
    print(f"  [{'PASS' if ok else 'FAIL'}] {label}: {val:+.2f}")
    if not ok: fails.append(label)
for n in [k for k in ("default","indie","default_in-6") if k in M]:
    d = M[n]["delta"]
    print(f"== {n} ==")
    chk("20–60 Hz ≥ −0.3 dB", d[BANDS[0][0]] >= -0.3, d[BANDS[0][0]])
    chk("60–150 Hz ≥ −0.3 dB", d[BANDS[1][0]] >= -0.3, d[BANDS[1][0]])
    chk("6–12 kHz ≤ +2.0 dB", d[BANDS[5][0]] <= 2.0, d[BANDS[5][0]])
    chk("12–20 kHz ≤ +2.5 dB", d[BANDS[6][0]] <= 2.5, d[BANDS[6][0]])
d = M["default"]
chk("Default crest ≥ 14 dB", d["crest"] >= 14.0, d["crest"])
chk("Default LUFS ≤ −10 (v1.0 was −8)", d["lufs"] <= -10.0, d["lufs"])
fc = SEC["default"]["final_chorus"]
chk("Default last-chorus sub ≥ −0.5 dB", fc[BANDS[0][0]] >= -0.5, fc[BANDS[0][0]])
chk("Default last-chorus air ≤ +3 dB", fc[BANDS[6][0]] <= 3.0, fc[BANDS[6][0]])
chk("Default sample peak ≤ −0.1 dBFS", d["peak"] <= -0.0999, d["peak"])
print("PASS BAR:", "ALL PASS" if not fails else f"FAILED {fails}")

# ---- plots ----
plt.rcParams.update({"figure.facecolor":"#111111","axes.facecolor":"#161616","axes.edgecolor":"#888888","axes.labelcolor":"#EEEEEE",
    "text.color":"#EEEEEE","xtick.color":"#CCCCCC","ytick.color":"#CCCCCC","grid.color":"#333333","legend.facecolor":"#222222","legend.edgecolor":"#444444"})
MINT="#8CD4BE"; GOLD="#E2C06C"; RED="#E06C75"; GREEN="#3CB371"; BLUE="#6CB4EE"; ORANGE="#E09A5A"
def spec_plot(cfg, title, out):
    fd, dbd, _ = welch(dmid)
    g = 10**(M[cfg]["match_db"]/20); f, dbp, _ = welch(mid(A[cfg])*g)
    fig, ax = plt.subplots(2,1,figsize=(11,8),sharex=True,gridspec_kw={"height_ratios":[2.2,1.2]})
    ax[0].semilogx(fd,dbd,color="#888888",lw=1.6,label="before (dry)"); ax[0].semilogx(f,dbp,color=MINT,lw=1.3,label=f"after {cfg} (level-matched)")
    diff = dbp-dbd; ax[1].semilogx(f,diff,color=MINT,lw=1.4)
    ax[1].fill_between(f,diff,0,where=diff>=0,color=GREEN,alpha=.3); ax[1].fill_between(f,diff,0,where=diff<0,color=RED,alpha=.3)
    if v10 and cfg in v10 and False: pass
    ax[1].axhline(0,color="#666",lw=.8); ax[1].axhspan(-0.3,0.3,xmin=0,xmax=0.0,color="none")
    ax[1].set_ylim(-8,8); ax[0].set_xlim(20,20000); ax[1].set_xlim(20,20000)
    ax[0].set_ylabel("level (dB)"); ax[1].set_ylabel("after − before (dB)"); ax[1].set_xlabel("frequency (Hz)"); ax[0].set_title(title)
    for a in ax: a.grid(True,which="both",alpha=.4)
    ax[0].legend(loc="lower left",fontsize=8); fig.tight_layout(); fig.savefig(out,dpi=140); plt.close()
spec_plot("default", "GOD ATOM v1.1 Default on the song — level-matched spectrum, before vs after", diag/f"{prefix}-spectrum-default.png")
if "indie" in A: spec_plot("indie", "GOD ATOM v1.1 Indie on the song — level-matched spectrum, before vs after", diag/f"{prefix}-spectrum-indie.png")

# v1.0 vs v1.1 band bars
labels=[b for b,_,_ in BANDS]; x=np.arange(len(labels)); fig,ax=plt.subplots(figsize=(12,5.5)); w=0.2
series=[]
if v10: series.append(("v1.0 Default",[v10["default"]["bands_delta_matched"][b] for b in labels],RED))
series.append(("v1.1 Default",[M["default"]["delta"][b] for b in labels],MINT))
if "indie" in M: series.append(("v1.1 Indie",[M["indie"]["delta"][b] for b in labels],GOLD))
if "default_in-6" in M: series.append(("v1.1 Default, Input −6",[M["default_in-6"]["delta"][b] for b in labels],BLUE))
if "loud" in M: series.append(("v1.1 Loud (old +5 limiter)",[M["loud"]["delta"][b] for b in labels],ORANGE))
for i,(lab,vals,c) in enumerate(series): ax.bar(x+(i-(len(series)-1)/2)*w,vals,w,label=lab,color=c)
ax.axhline(0,color="#888",lw=.8); ax.axhline(-0.3,color=GREEN,lw=.8,ls="--")
ax.set_xticks(x); ax.set_xticklabels(labels,rotation=20,ha="right"); ax.set_ylabel("level-matched change vs dry (dB)")
ax.set_title("Tonal change by band, level-matched: v1.0 vs v1.1 (dashed = −0.3 dB low-end floor)"); ax.grid(True,axis="y",alpha=.4); ax.legend(fontsize=8)
fig.tight_layout(); fig.savefig(diag/f"{prefix}-bands-v10-vs-v11.png",dpi=140); plt.close()

# sections
fig,ax=plt.subplots(figsize=(12,5.5)); secs=[s for s,_,_ in SECTIONS]; w=0.8/len(secs)
cols=["#888888",BLUE,MINT,GOLD,ORANGE,RED]
for i,s in enumerate(secs): ax.bar(x+(i-(len(secs)-1)/2)*w,[SEC["default"][s][b] for b in labels],w,label=s,color=cols[i])
ax.axhline(0,color="#888",lw=.8); ax.set_xticks(x); ax.set_xticklabels(labels,rotation=20,ha="right")
ax.set_title("v1.1 Default on each section (matched per section)"); ax.grid(True,axis="y",alpha=.4); ax.legend(fontsize=8,ncol=3)
fig.tight_layout(); fig.savefig(diag/f"{prefix}-bands-sections.png",dpi=140); plt.close()

json.dump({"metrics":M,"sections":SEC,"fails":fails}, open(diag/f"{prefix}-metrics.json","w"), indent=2, default=float)
sys.exit(1 if fails else 0)
