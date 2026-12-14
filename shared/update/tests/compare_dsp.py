"""Compare two local VST3 bundles in Pedalboard (Linux host)."""
import argparse
import time
from pathlib import Path

import numpy as np
from pedalboard import load_plugin


def render(plugin, signal, rate, size, automate):
    plugin.reset()
    chunks = []
    step = (rate // (size * 8)) * size
    for part, start in enumerate(range(0, signal.shape[-1], step)):
        if automate:
            plugin.pos_x = (0.25, -0.5, 0.6, -0.24)[part % 4]
            plugin.pos_y = (-0.5, 0.6, -0.25, 0.4)[part % 4]
            plugin.pos_z_depth = (0.15, 0.8, 0.4, 0.65)[part % 4]
            plugin.er_level = (0.1, 0.7, 0.4, 0.55)[part % 4]
        chunks.append(plugin.process(signal[:, start:start + step], rate, buffer_size=size, reset=False))
    return np.concatenate(chunks, axis=1)


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("original", type=Path)
parser.add_argument("candidate", type=Path)
args = parser.parse_args()
original_path, candidate_path = map(lambda path: str(path.resolve()), (args.original, args.candidate))
original, candidate = map(load_plugin, (original_path, candidate_path))

# Pedalboard identifiers include a path hash. Runner-generated VST3 moduleinfo
# contains the actual factory class IDs.
original_info = args.original / "Contents/Resources/moduleinfo.json"
candidate_info = args.candidate / "Contents/Resources/moduleinfo.json"
assert original_info.read_text() == candidate_info.read_text()
assert (original.name, original.version) == (candidate.name, candidate.version)
assert list(original.parameters) == list(candidate.parameters)
original_state = original.raw_state
candidate.raw_state = original_state
assert candidate.raw_state == original_state
print("PASS VST3 identity, parameter order and RC1 serialized state round trip", flush=True)

random = np.random.default_rng(20261211)
elapsed = np.zeros(2)
maximum = 0.0
for rate in (44100, 48000, 96000):
    for size in (64, 256, 1024):
        impulse = np.zeros((2, rate * 2), dtype=np.float32)
        impulse[:, [0, rate // 8]] = [0.22, -0.125]
        noise = np.zeros((2, rate * 2), dtype=np.float32)
        noise[:, :rate] = random.normal(0.0, 0.05, (2, rate)).astype(np.float32)
        for label, signal, automate in (("impulse", impulse, False), ("noise+automation", noise, True)):
            results = []
            for index, plugin in enumerate((original, candidate)):
                plugin.raw_state = original_state
                start = time.perf_counter()
                results.append(render(plugin, signal, rate, size, automate))
                elapsed[index] += time.perf_counter() - start
            a, b = results
            assert np.isfinite(a).all() and np.isfinite(b).all()
            assert np.max(np.abs(a)) > 1e-4
            peak = float(np.max(np.abs(a.astype(np.float64) - b)))
            maximum = max(maximum, peak)
            print(f"{rate} Hz / {size:4d} / {label:16s}  null peak={peak:.9g}", flush=True)

print(f"Aggregate host wall time (s), RC1 {elapsed[0]:.4f}, candidate {elapsed[1]:.4f}")
rate = 48000
impulse = np.zeros((2, 8192), dtype=np.float32)
impulse[:, 0] = 0.2
fresh_original = load_plugin(original_path)
fresh_original.raw_state = original_state
reference = fresh_original.process(impulse, rate, buffer_size=128)
instances = [load_plugin(candidate_path) for _ in range(50)]
for plugin in instances:
    plugin.raw_state = original_state
    result = plugin.process(impulse, rate, buffer_size=128)
    assert np.isfinite(result).all()
    maximum = max(maximum, float(np.max(np.abs(reference.astype(np.float64) - result))))
print(f"50 concurrent instances retained and rendered; maximum null residual overall: {maximum:.9g}")
assert maximum == 0.0, "Candidate output differs from RC1"

# Compare process CPU time after warm-up, alternating run order to reduce drift.
del instances
bench_input = random.normal(0.0, 0.05, (2, rate * 8)).astype(np.float32)
bench_plugins = (load_plugin(original_path), load_plugin(candidate_path))
cpu_ms = [[], []]
for index in range(13):
    order = range(2) if index % 2 == 0 else reversed(range(2))
    for which in order:
        plugin = bench_plugins[which]
        plugin.raw_state = original_state
        start = time.process_time_ns()
        output = plugin.process(bench_input, rate, buffer_size=64)
        elapsed_ms = (time.process_time_ns() - start) / 1e6
        if index:
            cpu_ms[which].append(elapsed_ms)
        assert np.isfinite(output).all()
for label, samples in zip(("RC1", "Candidate"), cpu_ms):
    print(f"{label} Linux CPU median/min/max over 12 alternating runs, "
          f"8 s audio at 48 kHz/64 samples: {np.median(samples):.2f}/{min(samples):.2f}/{max(samples):.2f} ms")
