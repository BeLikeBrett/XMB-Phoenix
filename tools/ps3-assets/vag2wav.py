#!/usr/bin/env python3
"""Decode Sony VAG (PS-ADPCM) files to WAV.

RCOMage's built-in --conv-vag produces identical output for several distinct
sounds, so it cannot be trusted; this decodes the format directly.

Pairs of <name>.ch0.vag / <name>.ch1.vag are interleaved into one stereo WAV.
"""
import struct
import sys
import wave
from pathlib import Path

# Standard PS-ADPCM predictor coefficients, as sixty-fourths.
COEF = [
    (0.0, 0.0),
    (60.0 / 64.0, 0.0),
    (115.0 / 64.0, -52.0 / 64.0),
    (98.0 / 64.0, -55.0 / 64.0),
    (122.0 / 64.0, -60.0 / 64.0),
]

HEADER_SIZE = 0x30


def decode_vag(data):
    """Returns (samples, sample_rate). Samples are signed 16-bit ints."""
    if data[:4] != b"VAGp":
        raise ValueError("not a VAG file")
    # Big-endian: these are PS3 firmware resources.
    size, sample_rate = struct.unpack(">II", data[0x0C:0x14])
    body = data[HEADER_SIZE:HEADER_SIZE + size] if size else data[HEADER_SIZE:]

    # VAG files open with an all-zero lead-in block that is not audio. Keeping
    # it prepends 28 samples of silence; skipping it makes the output match
    # RCOMage's decoder exactly (verified sample-for-sample on snd_system_ok).
    start = 16 if body[:16] == bytes(16) else 0

    samples = []
    hist1 = hist2 = 0.0
    for off in range(start, len(body) - 15, 16):
        block = body[off:off + 16]
        predictor = block[0] >> 4
        shift = block[0] & 0x0F
        flags = block[1]
        if flags == 7:  # end marker
            break
        if predictor > 4:
            predictor = 0
        c0, c1 = COEF[predictor]

        for byte in block[2:16]:
            for nibble in (byte & 0x0F, byte >> 4):  # low nibble first
                s = nibble << 12
                if s & 0x8000:
                    s -= 0x10000
                value = (s >> shift) + hist1 * c0 + hist2 * c1
                hist2, hist1 = hist1, value
                samples.append(max(-32768, min(32767, int(round(value)))))

    return samples, sample_rate


def write_wav(path, channels, sample_rate):
    """channels is a list of sample lists; they are interleaved."""
    length = min(len(c) for c in channels)
    frames = bytearray()
    for i in range(length):
        for chan in channels:
            frames += struct.pack("<h", chan[i])
    with wave.open(str(path), "wb") as out:
        out.setnchannels(len(channels))
        out.setsampwidth(2)
        out.setframerate(sample_rate)
        out.writeframes(bytes(frames))
    return length


def main():
    src = Path(sys.argv[1])
    dst = Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)

    # Group <name>.chN.vag together, and keep plain <name>.vag as mono.
    groups = {}
    for vag in sorted(src.glob("*.vag")):
        stem = vag.name[:-len(".vag")]
        if ".ch" in stem:
            name, _, chan = stem.rpartition(".ch")
            groups.setdefault(name, {})[int(chan)] = vag
        else:
            groups.setdefault(stem, {})[0] = vag

    for name, parts in sorted(groups.items()):
        channels = []
        rate = 48000
        for index in sorted(parts):
            samples, rate = decode_vag(parts[index].read_bytes())
            channels.append(samples)
        # Both channels of these UI sounds are usually identical; keep stereo
        # anyway so the output matches what the console actually plays.
        count = write_wav(dst / f"{name}.wav", channels, rate)
        print(f"{name:24s} {len(channels)}ch {rate}Hz {count} samples "
              f"({count / rate * 1000:.0f} ms)")


if __name__ == "__main__":
    main()
