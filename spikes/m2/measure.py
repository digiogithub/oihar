"""Judges speech recognition, speaker match and voice detection on recorded phrases.

Development only: the product has no Python. Run from the repository root:
    uv run --no-project --with sherpa-onnx==2.0.4 --with soundfile --with soxr spikes/m2/measure.py
"""
import glob, os, time
import numpy as np, sherpa_onnx as so, soundfile as sf, soxr

M = "spikes/models/"
R = 16000
clips = {}
for f in sorted(glob.glob(M + "voice-samples/*.wav")):
    x, sr = sf.read(f, dtype="float32")
    clips[os.path.basename(f)[:-4]] = soxr.resample(x, sr, R).astype("float32")

asr = so.OnlineRecognizer.from_transducer(
    tokens=M + "asr/tokens.txt", encoder=M + "asr/encoder.int8.onnx", decoder=M + "asr/decoder.int8.onnx",
    joiner=M + "asr/joiner.int8.onnx", num_threads=4)

def hear(x, lang):
    s = asr.create_stream()
    s.set_option("language", lang)
    t = time.time()
    s.accept_waveform(R, np.concatenate([x, np.zeros(R, "float32")]))
    s.input_finished()
    while asr.is_ready(s):
        asr.decode_stream(s)
    return asr.get_result(s).strip(), time.time() - t

vc = so.VadModelConfig()
vc.silero_vad.model = M + "vad.onnx"
vc.silero_vad.threshold = 0.5
vc.silero_vad.min_silence_duration = 0.4
vc.sample_rate = R

def speech(x):
    v = so.VoiceActivityDetector(vc, buffer_size_in_seconds=60)
    out = []
    for i in range(0, len(x) - 511, 512):
        v.accept_waveform(x[i:i + 512])
    v.flush()
    while not v.empty():
        out.append((v.front.start / R, len(v.front.samples) / R))
        v.pop()
    return out

spk = so.SpeakerEmbeddingExtractor(so.SpeakerEmbeddingExtractorConfig(model=M + "speaker.onnx", num_threads=2))

def embed(x):
    s = spk.create_stream()
    s.accept_waveform(R, x)
    s.input_finished()
    e = np.array(spk.compute(s))
    return e / np.linalg.norm(e)

emb = {}
for n, x in clips.items():
    seg = speech(x)
    a, t = hear(x, "auto")
    print(f"{n:12s} auto [{a}] {t:.2f}s")
    want = "es-ES" if "es" in n or n.startswith("otra") else "en-US"
    print(f"{'':12s} {want} [{hear(x, want)[0]}]")
    g = np.clip(x * (0.5 / max(np.abs(x).max(), 1e-6)), -1, 1)
    print(f"{'':12s} gain [{hear(g, 'auto')[0]}]")
    print(f"{'':12s} speech {[(round(a, 2), round(b, 2)) for a, b in seg]}")
    voice = np.concatenate([x[int(a * R):int((a + b) * R)] for a, b in seg]) if seg else x
    emb[n] = embed(voice)

print("\nspeaker: each clip against the mean of the other quiet clips of the owner")
mine = [n for n in emb if n[:2] in ("es", "en")]
for n in emb:
    m = np.mean([emb[k] for k in mine if k != n], axis=0)
    print(f"{n:12s} {float(emb[n] @ (m / np.linalg.norm(m))):.3f}")
