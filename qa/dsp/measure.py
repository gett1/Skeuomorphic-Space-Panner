"""Measure the actual VST3 with Pedalboard. Run baseline and alpha separately."""
import argparse
import csv
import json
import platform
import re
import time
from pathlib import Path

import numpy as np
from pedalboard import load_plugin
from scipy.io.wavfile import read, write

RATES = (44100, 48000, 88200, 96000, 176400, 192000)
BLOCKS = (32, 64, 128, 256, 512, 1024, 2048)
LEVELS = (-60, -36, -24, -18, -12, -6, -3, -1, 0)
FREQUENCIES = (250, 1000, 4000)


def rms(x):
    return float(np.sqrt(np.mean(np.square(x, dtype=np.float64))))


def db(x):
    return float(20 * np.log10(x)) if x > 0 else float("-inf")


def stereo(x):
    return np.repeat(np.float32(x)[None, :], 2, axis=0)


def pink_noise(random, size):
    spectrum = np.fft.rfft(random.normal(size=size))
    spectrum[0] = 0
    spectrum[1:] /= np.sqrt(np.arange(1, len(spectrum)))
    return np.fft.irfft(spectrum, n=size)


def tone_metrics(x, y, rate, frequency):
    x, y = x[-rate:], y[-rate:]
    fft = np.fft.rfft(y)
    fundamental = abs(fft[frequency])
    harmonics = [abs(fft[n * frequency]) for n in range(2, 11) if n * frequency < rate / 2]
    noise = fft.copy()
    noise[[0, frequency]] = 0
    # Parseval for an even-length real FFT. Nyquist occurs only once.
    power = 2 * np.sum(np.abs(noise[1:-1]) ** 2) + abs(noise[-1]) ** 2
    return {
        "gain_db": db(fundamental / abs(np.fft.rfft(x)[frequency])),
        "thd_pct": 100 * np.linalg.norm(harmonics) / fundamental,
        "thdn_pct": 100 * np.sqrt(power / 2) / fundamental,
        "even_pct": 100 * np.linalg.norm(harmonics[::2]) / fundamental,
        "odd_pct": 100 * np.linalg.norm(harmonics[1::2]) / fundamental,
        "harmonics_dbc": " ".join(f"{db(h / fundamental):.5f}" for h in harmonics),
        "peak_dbfs": db(np.max(np.abs(y))),
        "dc": float(np.mean(y, dtype=np.float64)),
    }


def rss_kib():
    status = Path("/proc/self/status")
    if status.exists():
        return int(next(line.split()[1] for line in status.read_text().splitlines() if line.startswith("VmRSS:")))
    return None


def save_table(directory, name, rows):
    with (directory / (name + ".csv")).open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def run(args):
    directory = args.output
    directory.mkdir(parents=True, exist_ok=True)
    fx = load_plugin(str(args.bundle.resolve()))
    state = fx.raw_state
    expected = args.require_alpha
    checks = []

    def check(name, passed, scope=""):
        checks.append(dict(test=name, scope=scope, passed=bool(passed)))

    def render(signal, rate, block=256, **settings):
        fx.raw_state = state
        for parameter, setting in settings.items():
            setattr(fx, parameter, setting)
        result = fx.process(signal.copy(), rate, buffer_size=block)
        if result.shape != signal.shape or not np.isfinite(result).all():
            raise AssertionError(f"Bad shape or nonfinite output at {rate}/{block}: {settings}")
        return result

    metadata = dict(name=fx.name, version=fx.version, parameters=list(fx.parameters),
                    platform=platform.platform(), processor=platform.processor(),
                    numpy=np.__version__, label=directory.name, fixture_seed=12152026)
    manifest = args.bundle / "Contents/Resources/moduleinfo.json"
    if manifest.exists():
        (directory / "moduleinfo.json").write_bytes(manifest.read_bytes())
    (directory / "metadata.json").write_text(json.dumps(metadata, indent=2))
    (directory / "state.bin").write_bytes(state)

    random = np.random.default_rng(12152026)
    grid, responses, tone_rows, imd_rows, latency_rows = [], {}, [], [], []
    for rate in RATES:
        count = rate
        white = np.float32(random.normal(0, 0.07, (2, count)))
        for block in BLOCKS:
            result = render(white, rate, block)
            residue = db(rms(result - white))
            gain = db(rms(result) / rms(white))
            mono_error = db(rms(np.mean(result - white, axis=0)))
            mid_side = lambda z: (z[0] + z[1], z[0] - z[1])
            before_ms = mid_side(white)
            after_ms = mid_side(result)
            grid.append(dict(rate=rate, block=block, gain_db=gain, null_dbfs=residue,
                             mono_null_dbfs=mono_error,
                             mid_gain_db=db(rms(after_ms[0]) / rms(before_ms[0])),
                             side_gain_db=db(rms(after_ms[1]) / rms(before_ms[1])),
                             left_gain_db=db(rms(result[0]) / rms(white[0])),
                             right_gain_db=db(rms(result[1]) / rms(white[1])),
                             input_correlation=np.corrcoef(white)[0, 1],
                             correlation=np.corrcoef(result)[0, 1]))
            check("gain/null", abs(gain) <= 0.1 and residue < -100 and mono_error < -100, f"{rate}/{block}")
        pre_roll = rate // 4
        impulse = np.zeros((2, count + pre_roll), dtype=np.float32)
        impulse[:, pre_roll] = 0.0625
        ir = render(impulse, rate)[:, pre_roll:]
        impulse = impulse[:, pre_roll:]
        responses[str(rate)] = ir
        transfer = np.fft.rfft(ir[0]) / impulse[0, 0]
        hz = np.fft.rfftfreq(count, 1 / rate)
        selection = (hz >= 20) & (hz <= min(20000, rate / 2))
        magnitude = 20 * np.log10(np.maximum(np.abs(transfer), 1e-15))
        phase = np.unwrap(np.angle(transfer))
        group_delay = -np.gradient(phase, 2 * np.pi * hz)
        latency_rows.append(dict(rate=rate, impulse_peak_sample=int(np.argmax(np.abs(ir[0]))),
                                 max_abs_gain_db=np.max(np.abs(magnitude[selection])),
                                 max_abs_phase_deg=np.max(np.abs(np.rad2deg(phase[selection]))),
                                 max_abs_group_delay_us=np.max(np.abs(group_delay[selection])) * 1e6))
        check("frequency/phase/impulse", np.max(np.abs(magnitude[selection])) <= 0.1
              and db(rms(ir - impulse)) < -100, rate)

        t = np.arange(rate + rate // 2) / rate
        for frequency in FREQUENCIES:
            sine = np.sin(2 * np.pi * frequency * t)
            for level in LEVELS:
                signal = stereo(sine * 10 ** (level / 20))
                y = render(signal, rate)
                row = tone_metrics(signal[0], y[0], rate, frequency)
                tone_rows.append(dict(rate=rate, hz=frequency, level_dbfs=level, **row))
                check("THD+N/linearity/DC", row["thdn_pct"] < 0.001 and abs(row["gain_db"]) <= 0.1
                      and abs(row["dc"]) < 1e-6 and np.max(np.abs(y)) <= 1, f"{rate}/{frequency}/{level}")

        for level in (-12, -1):
            stimulus = (0.8 * np.sin(2 * np.pi * 60 * t) + 0.2 * np.sin(2 * np.pi * 7000 * t))
            signal = stereo(stimulus * 10 ** (level / 20))
            result = render(signal, rate)
            fft = np.abs(np.fft.rfft(result[0, -rate:]))
            sideband = np.linalg.norm(fft[[6820, 6880, 6940, 7060, 7120, 7180]])
            imd = float(100 * sideband / fft[7000])
            imd_rows.append(dict(rate=rate, level_dbfs=level, sidebands_pct=imd))
            check("SMPTE IMD", imd < 0.001, f"{rate}/{level}")

    rate = 48000
    t = np.arange(rate * 4) / rate
    white = random.normal(0, 1, t.size)
    pink = pink_noise(random, t.size)
    source = stereo(0.06 * pink / rms(pink))
    source[1] = 0.06 * white / rms(white)
    check("white/pink noise null", db(rms(render(source, rate) - source)) < -100)
    for label, signal in (("transfer_impulse", responses["48000"]), ("white_pink", render(source, rate)),
                          ("white_pink_input", source), ("sine_1k_minus12",
                          render(stereo(np.sin(2 * np.pi * 1000 * t) * 10 ** (-12 / 20)), rate))):
        write(directory / (label + ".wav"), rate, signal.T.astype(np.float32))
    if args.music:
        music_rate, audio = read(args.music)
        if audio.ndim != 2 or audio.shape[1] != 2:
            raise ValueError("Provide a stereo WAV for the optional listening test")
        if np.issubdtype(audio.dtype, np.integer):
            info = np.iinfo(audio.dtype)
            origin = 128 if audio.dtype == np.uint8 else 0
            audio = (audio.astype(np.float64) - origin) / (max(abs(info.min), info.max) if not origin else origin)
        audio = np.ascontiguousarray(audio.T, dtype=np.float32)
        output = render(audio, music_rate)
        write(directory / "music_input.wav", music_rate, audio.T)
        write(directory / "music_output.wav", music_rate, output.T)
        check("music null", db(rms(output - audio)) < -100)

    impulse = np.zeros((2, rate * 16), dtype=np.float32)
    impulse[:, 0] = 0.1
    zero = np.zeros_like(impulse)
    check("fresh silence", np.count_nonzero(render(zero, rate)) == 0)
    creative = []
    scenarios = {
        "left": {"pos_x": -1.0}, "right": {"pos_x": 1.0},
        "down": {"pos_y": -1.0}, "up": {"pos_y": 1.0},
        "early": {"er_level": 0.8},
        "small": {"er_level": 0.8, "room_size": 0.3},
        "large": {"er_level": 0.8, "room_size": 1.5},
        "deep": {"pos_z_depth": 1.0},
        "narrow": {"pos_z_depth": 1.0, "stereo_width": 0.0, "send_mode": True},
        "send": {"pos_z_depth": 1.0, "stereo_width": 1.0, "send_mode": True},
        "send_early": {"er_level": 0.8, "send_mode": True},
        "bypass": {"bypass": True, "in_gain": 24.0, "pos_x": -1.0},
    }
    captures = {name: render(impulse, rate, **settings) for name, settings in scenarios.items()}
    for name in ("left", "right", "down", "up", "early", "small", "large", "deep", "narrow", "send", "send_early", "bypass"):
        response = captures[name]
        arrivals = np.flatnonzero(np.max(np.abs(response[:, 1:]), axis=0) > 1e-6)
        creative.append(dict(scenario=name, first_tail_sample=int(arrivals[0] + 1) if arrivals.size else -1,
                             direct_l=response[0, 0], direct_r=response[1, 0],
                             tail_rms_dbfs=db(rms(response[:, 1:])), last_second_rms_dbfs=db(rms(response[:, -rate:]))))
    check("pan endpoints", abs(captures["left"][1, 0]) < 1e-7 and abs(captures["right"][0, 0]) < 1e-7)
    check("elevation changes impulse", rms(captures["up"] - captures["down"]) > 1e-6)
    check("ER and room size", 0 < creative[5]["first_tail_sample"] < creative[6]["first_tail_sample"])
    check("SEND is wet only", np.count_nonzero(captures["send_early"][:, 0]) == 0
          and rms(captures["send_early"][:, 1:]) > 1e-6)
    check("wet width", db(rms(captures["narrow"][0] - captures["narrow"][1])) < -100
          and db(rms(captures["send"][0] - captures["send"][1])) > -110)
    check("bypass null", db(rms(captures["bypass"] - impulse)) < -100)
    for theme in ("Kawaii", "Dark Garage", "Tropical Beach", "Cosmic Void", "Vintage Wood Room"):
        response = render(impulse, rate, pos_z_depth=1.0, room_size=1.5, er_level=1.0, vibe=theme)
        check("reverb stability", rms(response[:, -rate:]) < 1e-5, theme)
        write(directory / (theme.replace(" ", "_") + ".wav"), rate, response[:, :rate * 3].T)

    profile = []
    for name, settings in (("default", {}), ("active", {"pos_z_depth": 1.0, "er_level": 0.8})):
        render(source, rate, 64, **settings)
        for repetition in range(7):
            start = time.process_time_ns()
            render(source, rate, 64, **settings)
            profile.append(dict(scenario=name, repetition=repetition,
                                cpu_ms=(time.process_time_ns() - start) / 1e6, seconds=4, rate=rate, block=64))
    active = dict(pos_x=0.41, pos_y=-0.52, pos_z_depth=0.77, er_level=0.65,
                  room_size=0.78, stereo_width=0.85, vibe="Cosmic Void")
    loud = render(source, rate, in_gain=24.0, out_gain=24.0)
    check("floating-point headroom", np.max(np.abs(loud)) > 1 and
          db(rms(loud / np.float32(10 ** (48 / 20)) - source)) < -100)
    linear = render(source * 0.25, rate, **active)
    scaled = render(source * 0.5, rate, **active)
    check("active DSP linear scaling", db(rms(scaled - 2 * linear)) < -100)

    ram_rows = [dict(stage="warmed", rss_kib=rss_kib())]
    instances = []
    for _ in range(16):
        instance = load_plugin(str(args.bundle.resolve()))
        instance.process(source[:, :rate // 8].copy(), rate, buffer_size=128)
        instances.append(instance)
    ram_rows.append(dict(stage="16 additional prepared instances", rss_kib=rss_kib()))
    del instance, instances
    ram_rows.append(dict(stage="16 instances released", rss_kib=rss_kib()))
    for _ in range(60):
        render(source[:, :rate // 8], rate, **active)
    ram_rows.append(dict(stage="60 resets and renders", rss_kib=rss_kib()))
    latency_metadata = []
    if args.legacy_state:
        original = args.legacy_state.read_bytes()
        reference = load_plugin(str(args.baseline_bundle.resolve()))
        recalled = load_plugin(str(args.bundle.resolve()))
        def classes(path):
            # The VST3 SDK writer permits trailing commas in moduleinfo.json.
            data = json.loads(re.sub(r",(\s*[\]}])", r"\1", path.read_text()))
            return [(c["CID"], c["Name"], c["Vendor"]) for c in data["Classes"]]

        old_manifest = args.baseline_bundle / "Contents/Resources/moduleinfo.json"
        new_manifest = manifest
        check("VST3 class IDs, vendor and parameter order", classes(old_manifest) == classes(new_manifest)
              and list(reference.parameters) == list(recalled.parameters))

        for label, settings in (("default", {}), ("active", active)):
            reference.raw_state = original
            for key, setting in settings.items():
                setattr(reference, key, setting)
            fixture = reference.raw_state
            recalled.raw_state = fixture
            check("legacy state bytes round trip", recalled.raw_state == fixture, label)
            source_with_preroll = np.pad(source, ((0, 0), (rate // 2, 0)))
            comparison = []
            for prefix in (0, rate // 2):
                stimulus = source_with_preroll[:, rate // 2 - prefix:]
                reference.raw_state = fixture
                recalled.raw_state = fixture
                before = reference.process(stimulus.copy(), rate, buffer_size=64)
                after = recalled.process(stimulus.copy(), rate, buffer_size=64)
                delta = before - after
                comparison.append(dict(scenario=label, preroll_samples=prefix,
                                       residual_dbfs=db(rms(delta[:, prefix:])),
                                       max_delta=float(np.max(np.abs(delta[:, prefix:])))))
                if prefix:
                    check("legacy state recall output after pre-roll", np.array_equal(before[:, prefix:], after[:, prefix:]), label)
                # Compare the same live state after a raw-state re-save.
                restored = recalled.raw_state
                check("legacy state re-save bytes", restored == fixture, label)
            latency_metadata.extend(comparison)

    for name, rows in (("grid", grid), ("tones", tone_rows), ("imd", imd_rows),
                       ("transfer", latency_rows), ("checks", checks), ("cpu", profile), ("creative", creative), ("ram", ram_rows)):
        save_table(directory, name, rows)
    if latency_metadata:
        save_table(directory, "legacy_recall", latency_metadata)
    np.savez_compressed(directory / "impulses.npz", **responses)
    failed = [row for row in checks if not row["passed"]]
    print(f"{fx.name} {fx.version}: {len(checks) - len(failed)}/{len(checks)} checks passed")
    print("Failed categories:", sorted({row["test"] for row in failed}))
    return 1 if expected and failed else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--require-alpha", action="store_true")
    parser.add_argument("--music", type=Path)
    parser.add_argument("--legacy-state", type=Path)
    parser.add_argument("--baseline-bundle", type=Path)
    options = parser.parse_args()
    if bool(options.legacy_state) != bool(options.baseline_bundle):
        parser.error("--legacy-state and --baseline-bundle must be passed together")
    raise SystemExit(run(options))
