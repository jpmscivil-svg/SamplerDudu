import numpy as np, soundfile as sf, hashlib, struct
def canonical(path):
    info = sf.info(path)
    f = sf.read(path, dtype="float64", always_2d=True)[0]
    # canonical sample domain: if every sample is an exact integer at 24-bit resolution -> integer domain, else float32 bits
    q = f * 8388608.0
    if np.all(np.abs(q - np.round(q)) == 0) and np.max(np.abs(q)) <= 8388608:
        dom, payload = b"I24", np.round(q).astype("<i4").tobytes()
    else:
        dom, payload = b"F32", f.astype("<f4").tobytes()
    h = hashlib.sha256()
    h.update(b"DUDU-PCM-1" + dom + struct.pack("<IHQ", info.samplerate, info.channels, info.frames))  # rate, channels, frames
    h.update(b"order:interleaved-file-order")    # channel order as stored (L,R,...); WAVE_FORMAT_EXTENSIBLE mask would be appended here
    h.update(payload); return dom.decode(), h.hexdigest()[:12]
