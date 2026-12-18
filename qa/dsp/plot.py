"""Generate comparable DSP plots from measure.py output."""
import argparse
import csv
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

COLORS = ("#9B4527", "#006A71")
LABELS = ("FREE 1.1.1", "FREE 1.2.0 Alpha")
RATE = 48000


def rows(folder, name):
    with (folder / f"{name}.csv").open() as stream:
        return list(csv.DictReader(stream))


def style(ax):
    ax.grid(color="#e0e6ea", linewidth=0.6)
    ax.spines[["top", "right"]].set_visible(False)
    ax.set_axisbelow(True)


def save(fig, target, name, title, note):
    fig.suptitle(title, x=0.11, y=0.96, ha="left", fontsize=17, weight="bold", color="#122839")
    fig.text(0.11, 0.035, note, ha="left", fontsize=8, color="#536475")
    fig.subplots_adjust(bottom=0.19, top=0.79, left=0.11, right=0.97, wspace=0.40)
    fig.savefig(target / f"{name}.png", dpi=210, facecolor="#ffffff")
    plt.close(fig)


def transfer(folders, target):
    fig, axes = plt.subplots(1, 3, figsize=(11.5, 3.8))
    hz = np.fft.rfftfreq(RATE, 1 / RATE)
    show = (hz >= 20) & (hz <= 20000)
    for folder, color, label in zip(folders, COLORS, LABELS):
        ir = np.load(folder / "impulses.npz")[str(RATE)][0]
        spectrum = np.fft.rfft(ir) / 0.0625
        phase = np.unwrap(np.angle(spectrum))
        curves = (20 * np.log10(np.maximum(np.abs(spectrum), 1e-12)), np.rad2deg(phase),
                  -np.gradient(phase, 2 * np.pi * hz) * 1000)
        for ax, data in zip(axes, curves):
            ax.semilogx(hz[show], data[show], label=label, linewidth=1.6, color=color)
    axes[0].axhspan(-0.1, 0.1, color="#afccc8", alpha=0.5)
    for ax, unit in zip(axes, ("Ampiezza (dB)", "Fase (°)", "Group delay (ms)")):
        ax.set(xlabel="Frequenza (Hz)", ylabel=unit, xlim=(20, 20000))
        style(ax)
    axes[0].legend(loc="lower left", frameon=False, fontsize=8)
    save(fig, target, "01_transfer", "Risposta lineare in posizione neutrale",
         "48 kHz · blocco 256 · impulso −24,08 dBFS dopo 250 ms · 20 Hz–20 kHz")


def dynamics(folders, target):
    fig, axes = plt.subplots(1, 3, figsize=(11.5, 3.8))
    for folder, color, label in zip(folders, COLORS, LABELS):
        data = [x for x in rows(folder, "tones") if int(x["rate"]) == RATE and int(x["hz"]) == 250]
        levels = np.array([int(x["level_dbfs"]) for x in data])
        gain = np.array([float(x["gain_db"]) for x in data])
        axes[0].plot(levels, levels + gain, marker="o", markersize=3, linewidth=1.5, color=color, label=label)
        axes[1].semilogy(levels, [max(float(x["thdn_pct"]), 1e-8) for x in data],
                        marker="o", markersize=3, color=color)
        entry = next(x for x in data if x["level_dbfs"] == "-12")
        dbcs = [max(float(x), -180) for x in entry["harmonics_dbc"].split()]
        shift = -0.13 if color == COLORS[0] else 0.13
        axes[2].bar(np.arange(2, 2 + len(dbcs)) + shift, np.array(dbcs) + 180,
                    bottom=-180, color=color, width=0.24)
    axes[0].set(xlabel="Ingresso (dBFS picco)", ylabel="Fondamentale in uscita (dBFS)")
    axes[0].legend(loc="upper left", frameon=False, fontsize=8)
    axes[1].axhline(0.001, color="#546574", linestyle="--", linewidth=1)
    axes[1].set(xlabel="Ingresso (dBFS picco)", ylabel="THD+N (%)", ylim=(1e-7, 5))
    axes[2].set(xlabel="Ordine armonico", ylabel="Armoniche (dBc)", ylim=(-180, 0),
                xticks=np.arange(2, 11))
    for ax in axes:
        style(ax)
    save(fig, target, "02_dynamics_distortion", "Linearità dinamica e spettro armonico",
         "48 kHz · 250 Hz · FFT coerente di 1 s · pannello armoniche a −12 dBFS, floor grafico −180 dBc")


def impulse_and_image(folders, target):
    fig, axes = plt.subplots(1, 3, figsize=(11.5, 3.8))
    for folder, color, label in zip(folders, COLORS, LABELS):
        ir = np.load(folder / "impulses.npz")[str(RATE)][0]
        samples = np.arange(240)
        axes[0].plot(samples / RATE * 1000, ir[samples], color=color, label=label, linewidth=1.3)
        table = [x for x in rows(folder, "grid") if int(x["block"]) == 256]
        rates = np.array([int(x["rate"]) for x in table]) / 1000
        delta = [float(x["correlation"]) - float(x["input_correlation"]) for x in table]
        mono = [max(float(x["mono_null_dbfs"]), -150) for x in table]
        axes[1].plot(rates, delta, marker="o", color=color, linewidth=1.5)
        axes[2].plot(rates, mono, marker="o", color=color, linewidth=1.5)
    axes[0].set(xlabel="Tempo (ms)", ylabel="Campione in uscita")
    axes[0].legend(loc="upper right", frameon=False, fontsize=8)
    axes[1].set(xlabel="Sample rate (kHz)", ylabel="Variazione correlazione L/R")
    axes[2].set(xlabel="Sample rate (kHz)", ylabel="Residuo mono (dBFS RMS)")
    axes[2].axhline(-100, color="#546574", linestyle="--", linewidth=1)
    for ax in axes:
        style(ax)
    save(fig, target, "03_impulse_image", "Impulso, immagine stereo e somma mono",
         "Impulso: 48 kHz · correlazione e somma mono: rumore stereo, buffer 256 · null esatto disegnato a −150 dBFS")


def performance(folders, target):
    fig, axes = plt.subplots(1, 2, figsize=(11.5, 3.8))
    for folder, color, label, offset in zip(folders, COLORS, LABELS, (-0.17, 0.17)):
        cpu = rows(folder, "cpu")
        timings = [np.array([float(x["cpu_ms"]) for x in cpu if x["scenario"] == scene])
                   for scene in ("default", "active")]
        medians = np.array([np.median(x) for x in timings])
        error = [medians - [np.min(x) for x in timings], [np.max(x) for x in timings] - medians]
        axes[0].bar(np.arange(2) + offset, medians, width=0.32, color=color, label=label,
                    yerr=error, error_kw={"linewidth": 0.8, "capsize": 2})
        memory = [float(r["rss_kib"]) / 1024 for r in rows(folder, "ram")]
        axes[1].bar(np.arange(4) + offset, memory, width=0.32, color=color)
    axes[0].set_xticks(range(2), ("Default", "DSP attivo"))
    axes[1].set_xticks(range(4), ("A regime", "+16 istanze", "Rilascio", "60 reset"))
    axes[0].set_ylabel("Process CPU (ms)")
    axes[1].set_ylabel("RSS del processo (MiB)")
    axes[0].legend(frameon=False, fontsize=8)
    for ax in axes:
        style(ax)
    save(fig, target, "04_performance", "Tempo CPU e memoria residente",
         "CPU: mediana e min–max di 7 render da 4 s a 48 kHz/64 campioni · RSS include host e librerie")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("alpha", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for plot in (transfer, dynamics, impulse_and_image, performance):
        plot((args.baseline, args.alpha), args.output)
