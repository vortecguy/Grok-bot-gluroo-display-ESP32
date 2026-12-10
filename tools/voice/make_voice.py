#!/usr/bin/env python3
"""Builds the spoken-word clips the display joins into sentences ("Blood sugar 158, rising slowly...").

Each clip is synthesised by a VoiceStudio server (https://github.com/debpalash/VoiceStudio, OpenAI-compatible
/v1/audio/speech), checked by transcribing it back with faster-whisper, trimmed, resampled to 16 kHz,
levelled, and IMA-ADPCM encoded. Output:

  src/voice/voice.bin   all clips, embedded in the firmware (board_build.embed_files)
  src/VoiceClips.h      the clip ids

Usage (on a machine that can reach the server):
  VOICESTUDIO_URL=http://localhost:3900 VOICESTUDIO_KEY=... VOICE=<profile id> \
      python3 make_voice.py --out <repo root>

Requires: numpy, scipy, requests, faster-whisper (tools/voice/requirements.txt).
Clips are cached by text, voice and seed in --cache, so a rerun only makes new or changed clips.
"""
import argparse
import hashlib
import io
import json
import os
import re
import struct
import sys
import wave

import numpy as np
import requests
from scipy.signal import resample_poly

RATE = 16000

ONES = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve",
        "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"]
TENS = ["", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"]


def words(n):
    if n < 20:
        return ONES[n]
    if n < 100:
        return TENS[n // 10] + ("" if n % 10 == 0 else "-" + ONES[n % 10])
    h = ONES[n // 100] + " hundred"
    return h if n % 100 == 0 else h + " and " + words(n % 100)


# (id, text). Ids become C++ enum names: keep them stable, the firmware composes sentences from them.
CLIPS = [(f"N{n}", words(n)) for n in range(100)]
CLIPS += [(f"H{h}", words(h * 100)) for h in range(1, 5)]
CLIPS += [(f"H{h}_AND", words(h * 100) + " and") for h in range(1, 4)]
CLIPS += [
    ("POINT", "point"),
    ("BLOOD_SUGAR", "Blood sugar"),
    ("LAST_BLOOD_SUGAR", "The last blood sugar was"),
    ("UNDER_40", "under forty"),
    ("OVER_400", "over four hundred"),
    ("RISING_FAST", "rising fast."),
    ("TREND_RISING", "rising."),
    ("RISING_SLOWLY", "rising slowly."),
    ("STEADY", "steady."),
    ("FALLING_SLOWLY", "falling slowly."),
    ("TREND_FALLING", "falling."),
    ("FALLING_FAST", "falling fast."),
    ("JUST_NOW", "just now."),
    ("MINUTE_AGO", "minute ago."),
    ("MINUTES_AGO", "minutes ago."),
    ("NO_NEW_READING_FOR", "No new reading for"),
    ("MINUTES", "minutes."),
    ("OVER_AN_HOUR", "over an hour."),
    ("NO_READING_YET", "No blood sugar reading yet."),
    ("CANT_REACH_GLUROO", "I can't reach Gluroo right now."),
    ("UNIT_OF_INSULIN", "unit of insulin on board."),
    ("UNITS_OF_INSULIN", "units of insulin on board."),
    ("NO_INSULIN", "No insulin on board."),
    ("INSULIN_OUT_OF_DATE", "The insulin figure is out of date."),
    ("NO_INSULIN_DATA", "I don't have insulin data."),
    # For the planned sound alerts.
    ("URGENT_LOW", "Urgent low."),
    ("ALERT_LOW", "Low."),
    ("ALERT_HIGH", "High."),
    ("URGENT_HIGH", "Urgent high."),
]


def norm(text):
    """Lower-case words without punctuation; digits spelled out; 'and' dropped (Whisper writes 158 for 'one hundred and fifty-eight')."""
    text = re.sub(r"(?<=[a-z])(?=\d)|(?<=\d)(?=[a-z])", " ", text.lower().replace("-", " ").replace("’", "'"))
    text = re.sub(r"\d+(\.\d+)?", lambda m: " point ".join(words(int(p)) if len(p) < 4 else p for p in m.group(0).split(".")), text)
    text = text.replace("-", " ")
    toks = re.findall(r"[a-z']+", text)
    toks = ["gluroo" if re.fullmatch(r"gl[ou]+r[ou]+", t) else SAME_SOUND.get(t, t) for t in toks]  # Whisper's spellings
    return [t for t in toks if t != "and"]


def same(heard, wanted):
    """The same words, ignoring spaces (Whisper sometimes writes "BloodSugar71")."""
    return "".join(norm(heard)) == "".join(norm(wanted))


# A clip of a lone number word can't be told from its homophone by ear, so Whisper may write either.
SAME_SOUND = {"to": "two", "too": "two", "for": "four", "fore": "four", "ate": "eight", "won": "one",
              "oh": "zero", "nought": "zero", "cannot": "can't", "dont": "don't"}


def synth(args, text, seed):
    r = requests.post(args.url.rstrip("/") + "/v1/audio/speech", timeout=300,
                      headers={"Authorization": "Bearer " + args.key},
                      json={"model": "omnivoice", "input": text, "voice": args.voice, "speed": args.speed,
                            "response_format": "wav", "seed": seed, "num_step": 32, "language": "English"})
    r.raise_for_status()
    with wave.open(io.BytesIO(r.content)) as w:
        assert w.getsampwidth() == 2, "expected 16-bit wav"
        x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float32) / 32768
        if w.getnchannels() > 1:
            x = x.reshape(-1, w.getnchannels()).mean(axis=1)
        return x, w.getframerate()


def trim(x, rate):
    frame = rate // 100  # 10 ms
    n = len(x) // frame
    if n == 0:
        return x
    rms = np.sqrt((x[: n * frame].reshape(n, frame) ** 2).mean(axis=1) + 1e-12)
    loud = np.where(rms > rms.max() * 10 ** (-38 / 20))[0]  # 38 dB below the loudest frame is silence
    a = max(0, loud[0] - 2) * frame
    b = min(len(x), (loud[-1] + 4) * frame)
    y = x[a:b].copy()
    fade = min(len(y) // 4, rate // 200)  # 5 ms fades so joins don't click
    if fade > 0:
        ramp = np.linspace(0, 1, fade)
        y[:fade] *= ramp
        y[-fade:] *= ramp[::-1]
    return y


def level(x):
    rms = np.sqrt((x ** 2).mean() + 1e-12)
    y = x * (10 ** (-18 / 20) / rms)
    peak = np.abs(y).max()
    if peak > 0.89:
        y *= 0.89 / peak
    return y


STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
         107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
         876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
         4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
         22385, 24623, 27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def adpcm(samples):
    """IMA ADPCM, low nibble first. The decoder starts from predictor 0, index 0 (src/Adpcm.h)."""
    pred, idx = 0, 0
    out = bytearray()
    nib = []
    for s in samples:
        step = STEPS[idx]
        diff = int(s) - pred
        code = 0
        if diff < 0:
            code = 8
            diff = -diff
        delta = step >> 3
        if diff >= step:
            code |= 4; diff -= step; delta += step
        step >>= 1
        if diff >= step:
            code |= 2; diff -= step; delta += step
        step >>= 1
        if diff >= step:
            code |= 1; delta += step
        pred = pred - delta if code & 8 else pred + delta
        pred = max(-32768, min(32767, pred))
        idx = max(0, min(88, idx + INDEX[code & 7]))
        nib.append(code)
    if len(nib) % 2:
        nib.append(0)
    for i in range(0, len(nib), 2):
        out.append(nib[i] | (nib[i + 1] << 4))
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True, help="repository root")
    ap.add_argument("--cache", default=os.path.expanduser("~/.cache/gluroo-voice"))
    ap.add_argument("--url", default=os.environ.get("VOICESTUDIO_URL", "http://localhost:3900"))
    ap.add_argument("--key", default=os.environ.get("VOICESTUDIO_KEY", ""))
    ap.add_argument("--voice", default=os.environ.get("VOICE", "default"))
    ap.add_argument("--speed", type=float, default=0.92)
    ap.add_argument("--no-check", action="store_true", help="skip the Whisper check")
    args = ap.parse_args()
    os.makedirs(args.cache, exist_ok=True)

    model = None
    if not args.no_check:
        from faster_whisper import WhisperModel
        try:  # float32 works on older CUDA cards (a Tesla P100 is compute 6.0)
            model = WhisperModel("small.en", device="cuda", compute_type="float32")
        except Exception:
            model = WhisperModel("small.en", device="cpu", compute_type="int8")

    def clip(text, seed):
        """The synthesised clip at 16 kHz, cached; and its cache path for transcripts."""
        key = hashlib.sha1(json.dumps([text, args.voice, args.speed, seed]).encode()).hexdigest()[:16]
        path = os.path.join(args.cache, key + ".npy")
        if os.path.exists(path):
            return np.load(path), os.path.join(args.cache, key + ".json")
        x, rate = synth(args, text, seed)
        if rate != RATE:
            g = np.gcd(rate, RATE)
            x = resample_poly(x, RATE // g, rate // g).astype(np.float32)
        np.save(path, x)
        return x, os.path.join(args.cache, key + ".json")

    def hear(x, meta, field):
        seen = json.load(open(meta)) if os.path.exists(meta) else {}
        if field not in seen:
            tmp = os.path.join(args.cache, "check.wav")
            with wave.open(tmp, "wb") as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
                w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
            segs, _ = model.transcribe(tmp, language="en", beam_size=5)
            seen[field] = " ".join(s.text.strip() for s in segs)
            json.dump(seen, open(meta, "w"))
        return seen[field]

    def shape(x):
        return level(trim(x, RATE))

    # Lone words are hard to hear, for Whisper and people alike, and the voice model sometimes garbles them. So each
    # clip is checked the way it is used: played after "Blood sugar", Whisper must hear "blood sugar <words>".
    carrier_text = dict(CLIPS)["BLOOD_SUGAR"]
    carrier = None
    report = []
    pcm = {}
    order = ["BLOOD_SUGAR"] + [c for c, _ in CLIPS if c != "BLOOD_SUGAR"]
    texts = dict(CLIPS)
    gap = np.zeros(int(RATE * 0.07), dtype=np.float32)
    for cid in order:
        text = texts[cid]
        base = text.rstrip(".,!")
        variants = list(dict.fromkeys([text, base + ".", base + ","]))
        chosen = None
        for variant in variants:
            for seed in (42, 7, 1234, 99):
                x, meta = clip(variant, seed)
                y = shape(x)
                if not 0.15 <= len(y) / RATE <= 4.0:
                    report.append(f"  {cid} {variant!r} seed {seed}: {len(y) / RATE:.2f}s long")
                    continue
                if model is None:
                    chosen = y
                elif carrier is None:  # the carrier itself, alone
                    heard = hear(x, meta, "heard")
                    if same(heard, text):
                        chosen = y
                    else:
                        report.append(f"  {cid} {variant!r} seed {seed}: heard {heard!r}")
                else:
                    heard = hear(np.concatenate([carrier, gap, y]), meta, "heard_after_carrier")
                    if same(heard, carrier_text + " " + text):
                        chosen = y
                    else:
                        report.append(f"  {cid} {variant!r} seed {seed}: heard {heard!r}")
                if chosen is not None:
                    break
            if chosen is not None:
                break
        if chosen is None:
            report.append(f"FAILED {cid}: nothing passed the check")
            print("\n".join(report), file=sys.stderr)
            sys.exit(1)
        if cid == "BLOOD_SUGAR":
            carrier = chosen
        pcm[cid] = np.clip(chosen * 32767, -32768, 32767).astype(np.int16)
        print(f"{cid:20s} {len(chosen) / RATE:5.2f}s  {text}", flush=True)

    # voice.bin: "GDV1", u16 count, u16 rate, then count x (u32 offset, u32 samples), then ADPCM data.
    ids = [c for c, _ in CLIPS]
    blobs = [adpcm(pcm[c]) for c in ids]
    head = 8 + 8 * len(ids)
    table, off = b"", head
    for c, b in zip(ids, blobs):
        table += struct.pack("<II", off, len(pcm[c]))
        off += len(b)
    os.makedirs(os.path.join(args.out, "src", "voice"), exist_ok=True)
    with open(os.path.join(args.out, "src", "voice", "voice.bin"), "wb") as f:
        f.write(b"GDV1" + struct.pack("<HH", len(ids), RATE) + table + b"".join(blobs))
    with open(os.path.join(args.out, "src", "VoiceClips.h"), "w") as f:
        f.write("// Generated by tools/voice/make_voice.py: the spoken clips in src/voice/voice.bin. Do not edit.\n")
        f.write("#pragma once\n\n#include <stdint.h>\n\nenum class Clip : uint8_t {\n")
        for c, t in CLIPS:
            f.write(f"    {c},  // {t}\n")
        f.write("    Count\n};\n")
    total = sum(len(p) for p in pcm.values()) / RATE
    print(f"{len(ids)} clips, {total:.0f} s of speech, {off / 1024:.0f} KB")
    if report:
        print("Retried:\n" + "\n".join(report))


if __name__ == "__main__":
    main()
