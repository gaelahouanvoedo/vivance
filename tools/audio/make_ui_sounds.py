"""Génère les sons d'interface d'AfriLife (assets/sounds/*.wav) : python tools/audio/make_ui_sounds.py

Clic : « pop » rond et doux qui monte légèrement (sensation de récompense), une quinte discrète
pour la brillance et un petit corps grave. Court (140 ms), sans attaque agressive.
"""
import math
import os
import struct
import wave

RATE = 48000
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "sounds")


def click():
    length = int(RATE * 0.14)
    samples = []
    phase = phase5 = phase_low = 0.0
    for i in range(length):
        t = i / RATE
        freq = 520.0 + 300.0 * (1.0 - math.exp(-t / 0.012))      # glissando montant très rapide
        phase += 2 * math.pi * freq / RATE
        phase5 += 2 * math.pi * freq * 1.5 / RATE                  # quinte : brillance
        phase_low += 2 * math.pi * 210.0 / RATE                    # petit « toc » grave
        attack = min(1.0, t / 0.002)
        body = math.sin(phase) * math.exp(-t / 0.035)
        shine = 0.22 * math.sin(phase5) * math.exp(-t / 0.022)
        low = 0.30 * math.sin(phase_low) * math.exp(-t / 0.015)
        samples.append(attack * (body + shine + low))
    peak = max(abs(s) for s in samples)
    return [s / peak * 0.5 for s in samples]                        # crête à -6 dB


def write(name, samples):
    with wave.open(os.path.join(OUT, name), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack("<h", int(s * 32767)) for s in samples))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    write("ui_click.wav", click())
    print("sons générés dans", os.path.abspath(OUT))
