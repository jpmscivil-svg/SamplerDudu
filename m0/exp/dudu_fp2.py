"""DUDU-PCM-2 canonical audio fingerprint (GPT-M0-07). Experimental reference implementation, not product code.

Identity = SHA-256 over:  b"DUDU-PCM-2" | domain | rate | channels | frames | layout | samples (streamed, bounded memory)
- domain: "I24" if every sample is an exact integer on the 24-bit grid (covers 8/16/24-bit PCM and floats holding such values),
          "I32" if every sample is an exact 32-bit integer value but not 24-bit, "F32" if every value is exactly representable
          in float32, otherwise "F64". Samples are written little-endian in that domain.
- layout: WAVE_FORMAT_EXTENSIBLE channel mask when present, else the default for the channel count (1 -> FC, 2 -> FL|FR,
          others -> "unspecified"). A stereo file with an explicit FL|FR mask therefore equals the same audio without a mask.
- non-finite samples: every NaN is canonicalised to one bit pattern; +Inf/-Inf kept. The asset is flagged "contains non-finite"
          (the engine must not play it), but it still has a stable identity.
- empty (0 frames) and undecodable files raise FingerprintError – no identity.
- The domain is decided in a first streaming pass, the hash in a second; memory is O(block).
The FULL 64-hex digest is the identity. short() is for display only.
"""
import hashlib, struct, numpy as np, soundfile as sf

class FingerprintError(Exception):
    pass

DEFAULT_MASK = {1: 0x4, 2: 0x3}
BLOCK = 65536

def wav_channel_mask(path):
    try:
        with open(path, "rb") as f:
            hdr = f.read(12)
            if hdr[:4] not in (b"RIFF", b"RF64") or hdr[8:12] != b"WAVE":
                return None
            while True:
                ck = f.read(8)
                if len(ck) < 8:
                    return None
                cid, size = ck[:4], struct.unpack("<I", ck[4:])[0]
                if cid == b"fmt ":
                    body = f.read(size)
                    tag = struct.unpack("<H", body[:2])[0]
                    if tag == 0xFFFE and size >= 24:
                        return struct.unpack("<I", body[20:24])[0]
                    return None
                f.seek(size + (size & 1), 1)
    except OSError:
        return None

def _domain(path, info):
    is24 = is32 = isf32 = True
    with sf.SoundFile(path) as f:
        for blk in f.blocks(blocksize=BLOCK, dtype="float64", always_2d=True):
            fin = np.isfinite(blk)
            if not fin.all():
                is24 = is32 = False      # non-finite forces a float domain
                v = blk[fin]
            else:
                v = blk
            if is24:
                q = v * 8388608.0
                is24 = bool(np.all(q == np.round(q)) and np.all(np.abs(q) <= 8388608))
            if not is24 and is32:
                q = v * 2147483648.0
                is32 = bool(np.all(q == np.round(q)) and np.all(np.abs(q) <= 2147483648))
            if isf32:
                isf32 = bool(np.all(v.astype(np.float32).astype(np.float64) == v))
    return "I24" if is24 else "I32" if is32 else "F32" if isf32 else "F64"

def fingerprint(path):
    try:
        info = sf.info(path)
    except Exception as e:
        raise FingerprintError(f"undecodable: {e}") from None
    if info.frames <= 0 or info.channels <= 0:
        raise FingerprintError("empty audio")
    mask = wav_channel_mask(path)
    layout = mask if mask is not None else DEFAULT_MASK.get(info.channels, 0)
    try:
        dom = _domain(path, info)
        h = hashlib.sha256()
        h.update(b"DUDU-PCM-2" + dom.encode() + struct.pack("<IHQI", info.samplerate, info.channels, info.frames, layout))
        nonfinite = 0
        frames = 0
        with sf.SoundFile(path) as f:
            for blk in f.blocks(blocksize=BLOCK, dtype="float64", always_2d=True):
                frames += blk.shape[0]
                bad = ~np.isfinite(blk); nonfinite += int(bad.sum())
                if dom == "I24":
                    h.update(np.round(blk * 8388608.0).astype("<i4").tobytes())
                elif dom == "I32":
                    h.update(np.round(blk * 2147483648.0).astype("<i8").tobytes())
                else:
                    dt, ut, canon = ("<f4", "<u4", 0x7FC00000) if dom == "F32" else ("<f8", "<u8", 0x7FF8000000000000)
                    u = blk.astype(dt).view(ut).copy()
                    if bad.any():
                        u[np.isnan(blk)] = canon          # one canonical NaN bit pattern
                    h.update(u.tobytes())
    except FingerprintError:
        raise
    except Exception as e:
        raise FingerprintError(f"decode failed: {e}") from None
    if frames != info.frames:
        raise FingerprintError(f"truncated: header says {info.frames} frames, decoded {frames}")
    return {"digest": h.hexdigest(), "domain": dom, "layout": layout, "nonfinite": nonfinite}

def short(fp):
    return fp["digest"][:12]
