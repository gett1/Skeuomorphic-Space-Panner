"""Measure depth gain using the same fixture and settings on two VST3 builds."""

import argparse
import csv
from math import gcd
from pathlib import Path

import numpy as np
from pedalboard import load_plugin
from scipy.io.wavfile import read
from scipy.signal import resample_poly

RATES = (44100, 48000, 96000, 192000)
THEMES = ("Kawaii", "Dark Garage", "Tropical Beach", "Cosmic Void", "Vintage Wood Room")


def decibels(amplitude):
    return float(20 * np.log10(max(float(amplitude), 1e-20)))


def rms(wave):
    return float(np.sqrt(np.mean(wave.astype(np.float64) ** 2)))


def measure(before, after, stimulus):
    fixture_rate, audio = read(stimulus)
    if audio.shape != (len(audio), 2) or not np.issubdtype(audio.dtype, np.floating):
        raise ValueError("Provide the stereo floating-point white_pink_input.wav from measure.py.")
    plugins = [load_plugin(str(path.resolve())) for path in (before, after)]
    defaults = [plugin.raw_state for plugin in plugins]
    for rate in RATES:
        divisor = gcd(rate, fixture_rate)
        samples = resample_poly(audio.T, rate // divisor, fixture_rate // divisor, axis=-1).astype(np.float32)
        signals = {
            "stereo pink/white": samples,
            "dual mono pink": np.repeat(samples[:1], 2, axis=0),
            "dual mono white": np.repeat(samples[1:], 2, axis=0),
        }
        for theme in THEMES:
            for room in (1, 1.5):
                for depth in (0.50, 0.75, 1.0):
                    for label, signal in signals.items():
                        row = {"rate": rate, "theme": theme, "room": room, "depth": depth,
                               "signal": label}
                        for version, plugin, default in zip(("before", "after"), plugins, defaults):
                            plugin.raw_state = default
                            plugin.vibe = theme
                            plugin.room_size = room
                            plugin.pos_z_depth = depth
                            plugin.er_level = 0.0
                            out = plugin.process(signal.copy(), rate, buffer_size=256)
                            if out.shape != signal.shape or not np.isfinite(out).all():
                                raise AssertionError(f"{version} returned invalid audio for {row}")
                            row[f"{version}_rms_db"] = decibels(rms(out) / rms(signal))
                            row[f"{version}_peak_db"] = decibels(np.max(np.abs(out)) / np.max(np.abs(signal)))
                        yield row


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("stimulus", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    rows = list(measure(args.before, args.after, args.stimulus))
    with args.output.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    max_after = max(rows, key=lambda row: row["after_rms_db"])
    max_before = max(rows, key=lambda row: row["before_rms_db"])
    sample = next(row for row in rows if row["rate"] == 48000 and row["theme"] == "Cosmic Void"
                  and row["room"] == 1 and row["depth"] == 1 and row["signal"] == "stereo pink/white")
    print(f"{len(rows)} before/after scenarios")
    print(f"Worst previous case: {max_before}")
    print(f"Worst candidate case: {max_after}")
    print(f"Reported Cosmic Void fixture: {sample}")
    if max_after["after_rms_db"] > 0.25:
        raise SystemExit("FAIL: broadband RMS increased by more than 0.25 dB")
