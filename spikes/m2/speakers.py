"""Compares speaker models on the recorded phrases. Same command line as measure.py.

"other" is otra-01, which turned out to be the owner over a video: add clips of other people before
trusting that column.
"""
import glob, os, sys, time
import numpy as np, sherpa_onnx as so, soundfile as sf, soxr
M = "spikes/models/"; R = 16000
vc = so.VadModelConfig(); vc.silero_vad.model = M + "vad.onnx"; vc.silero_vad.min_silence_duration = 0.3; vc.sample_rate = R
def voice(x):
    v = so.VoiceActivityDetector(vc, buffer_size_in_seconds=60); out = []
    for i in range(0, len(x) - 511, 512): v.accept_waveform(x[i:i + 512])
    v.flush()
    while not v.empty(): out.append(np.array(v.front.samples, "float32")); v.pop()
    return np.concatenate(out) if out else x
clips = {}
for f in sorted(glob.glob(M + "voice-samples/*.wav")):
    x, sr = sf.read(f, dtype="float32"); clips[os.path.basename(f)[:-4]] = voice(soxr.resample(x, sr, R).astype("float32"))
quiet = [n for n in clips if n[:2] in ("es", "en")]; enrol = quiet[:]
for m in [M + "speaker.onnx"] + sorted(glob.glob(M + "try/*.onnx")):
    e = so.SpeakerEmbeddingExtractor(so.SpeakerEmbeddingExtractorConfig(model=m, num_threads=4)); emb = {}; t = time.time()
    for n, x in clips.items():
        s = e.create_stream(); s.accept_waveform(R, x); s.input_finished(); v = np.array(e.compute(s)); emb[n] = v / np.linalg.norm(v)
    ms = (time.time() - t) / len(clips) * 1000; sc = {}
    for n in emb:
        c = np.mean([emb[k] for k in enrol if k != n], axis=0); sc[n] = float(emb[n] @ c / np.linalg.norm(c))
    print(f"{os.path.basename(m)[:46]:46s} {ms:4.0f} ms  owner quiet {min(sc[n] for n in quiet):.2f}-{max(sc[n] for n in quiet):.2f}  noise {sc['ruido-01-es']:.2f} {sc['ruido-02-en']:.2f}  other {sc['otra-01']:.2f}  gap {min(v for n, v in sc.items() if n != 'otra-01') - sc['otra-01']:+.2f}")
