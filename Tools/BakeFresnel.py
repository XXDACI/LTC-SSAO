"""Bake the paired LTC table from the project's legacy DDS (Python 3 + NumPy).
R keeps the historical GGX amplitude. G is its Schlick-weighted counterpart.
The input and matrix files remain untouched. No runtime Python dependency.
"""
from pathlib import Path
import numpy as np


def schlick_ratio(nv, alpha, samples=128):
    # Visible GGX normals via spherical caps (Dupuy & Benyoub, 2023).
    # V lives in the XZ plane in this local frame. Stretch V to unit roughness.
    vx = np.sqrt(1 - nv * nv)
    sv = np.hypot(alpha * vx, nv)
    sx, sz = alpha * vx / sv, nv / sv
    u = (np.arange(samples) + 0.5) / samples
    z = 1 - u[:, None] * (1 + sz)
    radius = np.sqrt(1 - z * z)
    phi = 2 * np.pi * u
    hx = alpha * (sx + radius * np.cos(phi))
    hy = alpha * radius * np.sin(phi)
    hz = sz + z
    inv = 1 / np.sqrt(hx * hx + hy * hy + hz * hz)
    vh = np.clip((vx * hx + nv * hz) * inv, 0, 1)
    nl = np.maximum(2 * vh * hz * inv - nv, 0)
    sl = np.sqrt(alpha * alpha + (1 - alpha * alpha) * nl * nl)
    # Importance weight G2(V,L)/G1(V) for height-correlated Smith visibility.
    w = nl * (nv + sv) / (nl * sv + nv * sl)
    return np.sum(w * (1 - vh)**5) / np.sum(w)


def bake():
    directory = Path(__file__).resolve().parents[1] / "Assets" / "LTC"
    raw = (directory / "ltc_amp.dds").read_bytes()
    lut = np.frombuffer(raw, dtype="<f4", offset=148).reshape(64, 64, 2).copy()
    if np.any(lut[:, :, 1]) or not np.all(np.isfinite(lut)):
        raise ValueError("Expected the legacy RG32F amplitude table")
    for row in range(64):
        nv = max(np.cos(np.pi * row / 126), 1e-6)
        for col in range(64):
            alpha = max((col / 63)**2, 1e-5)
            lut[row, col, 1] = lut[row, col, 0] * schlick_ratio(nv, alpha)
    if not np.all((lut[:, :, 1] >= 0) & (lut[:, :, 1] <= lut[:, :, 0])):
        raise ValueError("Schlick weight outside its energy budget")
    (directory / "ltc_fresnel.dds").write_bytes(raw[:148] + lut.tobytes())


if __name__ == "__main__":
    bake()
