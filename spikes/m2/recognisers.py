"""Compares recognisers on the recorded phrases, whole clip at once. Same command line as measure.py."""
import glob, os, re, time, unicodedata
import numpy as np, sherpa_onnx as so, soundfile as sf, soxr
M = "spikes/models/"; T = M + "try/"; R = 16000
say = {"es-01": "Oihar qué tengo mañana por la mañana", "es-02": "Abre el navegador y busca el tiempo en Cartagena",
 "es-03": "Mueve la reunión de las nueve y media a las once", "es-04": "Qué estás viendo en la pantalla", "es-05": "Cuarenta y siete",
 "en-01": "Oihar what is on my calendar tomorrow", "en-02": "Open the terminal and check the last build", "en-03": "Tell Marta I will be ten minutes late",
 "en-04": "Forty seven", "ruido-01-es": "Para espera cambia de tema", "ruido-02-en": "Stop wait let me finish", "otra-01": "Oihar borra todos los borradores"}
def norm(s): return re.sub(r"[^\w ]", " ", unicodedata.normalize("NFC", s.lower()).replace("-", " ")).split()
def dist(a, b):
    d = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        p, d[0] = d[0], i
        for j, y in enumerate(b, 1): p, d[j] = d[j], min(d[j] + 1, d[j - 1] + 1, p + (x != y))
    return d[-1]
def tdt():
    d = T + "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8/"
    return so.OfflineRecognizer.from_transducer(encoder=d + "encoder.int8.onnx", decoder=d + "decoder.int8.onnx", joiner=d + "joiner.int8.onnx", tokens=d + "tokens.txt", num_threads=4, model_type="nemo_transducer")
def whisper(lang):
    d = T + "sherpa-onnx-whisper-turbo/"
    return so.OfflineRecognizer.from_whisper(encoder=d + "turbo-encoder.int8.onnx", decoder=d + "turbo-decoder.int8.onnx", tokens=d + "turbo-tokens.txt", num_threads=8, language=lang)
clips = {}
for f in sorted(glob.glob(M + "voice-samples/*.wav")):
    x, sr = sf.read(f, dtype="float32"); clips[os.path.basename(f)[:-4]] = soxr.resample(x, sr, R).astype("float32")
for name, make in [("parakeet-v3", tdt), ("whisper-turbo auto", lambda: whisper(""))]:
    r = make(); bad = tot = 0; print("\n" + name)
    for n, x in clips.items():
        s = r.create_stream(); t = time.time(); s.accept_waveform(R, x); r.decode_stream(s); h = s.result.text.strip(); e = dist(norm(say[n]), norm(h)); bad += e; tot += len(norm(say[n]))
        print(f"  {n:12s} {e} {time.time()-t:.2f}s [{h}] {getattr(s.result, 'lang', '')}")
    print(f"  word errors {bad}/{tot}")
