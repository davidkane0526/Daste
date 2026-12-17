"""Compute ROI SSIM and CIEDE2000 between baseline and candidate desktop screenshots."""
import json
import math
import os
import sys
import numpy as np
from PIL import Image


def srgb_to_lab(rgb: np.ndarray) -> np.ndarray:
    """Convert uint8 sRGB (..., 3) to CIE L*a*b* (D65)."""
    arr = rgb.astype(np.float64) / 255.0
    lin = np.where(arr <= 0.04045, arr / 12.92, ((arr + 0.055) / 1.055) ** 2.4)
    # sRGB D65 matrix
    r, g, b = lin[..., 0], lin[..., 1], lin[..., 2]
    x = r * 0.4124564 + g * 0.3575761 + b * 0.1804375
    y = r * 0.2126729 + g * 0.7151522 + b * 0.0721750
    z = r * 0.0193339 + g * 0.1191920 + b * 0.9503041
    # D65 reference white
    xn, yn, zn = 0.95047, 1.00000, 1.08883
    def f(t):
        return np.where(t > (6.0 / 29.0) ** 3, np.cbrt(t), t / (3.0 * (6.0 / 29.0) ** 2) + 4.0 / 29.0)
    fx, fy, fz = f(x / xn), f(y / yn), f(z / zn)
    L = 116.0 * fy - 16.0
    a = 500.0 * (fx - fy)
    b_ch = 200.0 * (fy - fz)
    return np.stack([L, a, b_ch], axis=-1)


def ciede2000(lab1: np.ndarray, lab2: np.ndarray) -> np.ndarray:
    """Vectorized CIEDE2000 between two Lab arrays of identical shape (..., 3)."""
    L1, a1, b1 = lab1[..., 0], lab1[..., 1], lab1[..., 2]
    L2, a2, b2 = lab2[..., 0], lab2[..., 1], lab2[..., 2]
    C1 = np.sqrt(a1 * a1 + b1 * b1)
    C2 = np.sqrt(a2 * a2 + b2 * b2)
    C_bar = 0.5 * (C1 + C2)
    C_bar7 = C_bar ** 7
    G = 0.5 * (1.0 - np.sqrt(C_bar7 / (C_bar7 + 25.0 ** 7)))
    a1p = (1.0 + G) * a1
    a2p = (1.0 + G) * a2
    C1p = np.sqrt(a1p * a1p + b1 * b1)
    C2p = np.sqrt(a2p * a2p + b2 * b2)

    h1p = np.degrees(np.arctan2(b1, a1p)) % 360.0
    h2p = np.degrees(np.arctan2(b2, a2p)) % 360.0
    h1p = np.where((C1p == 0), 0.0, h1p)
    h2p = np.where((C2p == 0), 0.0, h2p)

    dLp = L2 - L1
    dCp = C2p - C1p
    dhp_raw = h2p - h1p
    dhp = np.where(
        (C1p * C2p) == 0,
        0.0,
        np.where(np.abs(dhp_raw) <= 180.0, dhp_raw, np.where(dhp_raw > 180.0, dhp_raw - 360.0, dhp_raw + 360.0)),
    )
    dHp = 2.0 * np.sqrt(C1p * C2p) * np.sin(np.radians(dhp / 2.0))

    Lp_bar = 0.5 * (L1 + L2)
    Cp_bar = 0.5 * (C1p + C2p)
    hp_sum = h1p + h2p
    hp_bar = np.where(
        (C1p * C2p) == 0,
        hp_sum,
        np.where(np.abs(h1p - h2p) <= 180.0, 0.5 * hp_sum, np.where(hp_sum < 360.0, 0.5 * (hp_sum + 360.0), 0.5 * (hp_sum - 360.0))),
    )

    T = (
        1.0
        - 0.17 * np.cos(np.radians(hp_bar - 30.0))
        + 0.24 * np.cos(np.radians(2.0 * hp_bar))
        + 0.32 * np.cos(np.radians(3.0 * hp_bar + 6.0))
        - 0.20 * np.cos(np.radians(4.0 * hp_bar - 63.0))
    )
    d_theta = 30.0 * np.exp(-(((hp_bar - 275.0) / 25.0) ** 2))
    Cp_bar7 = Cp_bar ** 7
    RC = 2.0 * np.sqrt(Cp_bar7 / (Cp_bar7 + 25.0 ** 7))
    Lp50_2 = (Lp_bar - 50.0) ** 2
    SL = 1.0 + (0.015 * Lp50_2) / np.sqrt(20.0 + Lp50_2)
    SC = 1.0 + 0.045 * Cp_bar
    SH = 1.0 + 0.015 * Cp_bar * T
    RT = -np.sin(np.radians(2.0 * d_theta)) * RC

    termL = dLp / SL
    termC = dCp / SC
    termH = dHp / SH
    return np.sqrt(termL * termL + termC * termC + termH * termH + RT * termC * termH)


def compute_ssim(img1: np.ndarray, img2: np.ndarray) -> float:
    """Global luminance/patch SSIM using 11x11 uniform window."""
    # Convert to luminance Y in [0, 255]
    y1 = 0.299 * img1[..., 0] + 0.587 * img1[..., 1] + 0.114 * img1[..., 2]
    y2 = 0.299 * img2[..., 0] + 0.587 * img2[..., 1] + 0.114 * img2[..., 2]
    # Use 8x8 block strided local SSIM for speed & accuracy without scipy
    h, w = y1.shape
    bh, bw = h // 8, w // 8
    y1 = y1[: bh * 8, : bw * 8].reshape(bh, 8, bw, 8).transpose(0, 2, 1, 3).reshape(bh * bw, 64)
    y2 = y2[: bh * 8, : bw * 8].reshape(bh, 8, bw, 8).transpose(0, 2, 1, 3).reshape(bh * bw, 64)
    mu1 = y1.mean(axis=1)
    mu2 = y2.mean(axis=1)
    s1 = y1.var(axis=1)
    s2 = y2.var(axis=1)
    s12 = ((y1 - mu1[:, None]) * (y2 - mu2[:, None])).mean(axis=1)
    C1 = (0.01 * 255.0) ** 2
    C2 = (0.03 * 255.0) ** 2
    ssim_map = ((2.0 * mu1 * mu2 + C1) * (2.0 * s12 + C2)) / ((mu1 ** 2 + mu2 ** 2 + C1) * (s1 + s2 + C2))
    return float(ssim_map.mean())


def compare_pair(path_a: str, path_b: str) -> dict:
    a = np.asarray(Image.open(path_a).convert("RGB"))
    b = np.asarray(Image.open(path_b).convert("RGB"))
    h = min(a.shape[0], b.shape[0])
    w = min(a.shape[1], b.shape[1])
    a = a[:h, :w]
    b = b[:h, :w]
    ssim_full = compute_ssim(a, b)
    # Sample interior glass ROI (avoiding outer 12px border and card blocks) and top chrome strip
    lab_a = srgb_to_lab(a)
    lab_b = srgb_to_lab(b)
    de_full = ciede2000(lab_a, lab_b)
    # Top toolbar strip (backdrop visible between search/tabs/cards)
    y0, y1 = min(14, h - 1), min(68, h)
    x0, x1 = min(16, w - 1), max(17, w - 16)
    de_chrome = ciede2000(lab_a[y0:y1, x0:x1], lab_b[y0:y1, x0:x1])
    # Bottom status strip
    by0, by1 = max(0, h - 36), max(1, h - 8)
    de_bottom = ciede2000(lab_a[by0:by1, x0:x1], lab_b[by0:by1, x0:x1])
    return {
        "ssim": round(ssim_full, 5),
        "mean_de00_full": round(float(de_full.mean()), 4),
        "p95_de00_full": round(float(np.percentile(de_full, 95)), 4),
        "mean_de00_top_glass": round(float(de_chrome.mean()), 4),
        "mean_de00_bottom_glass": round(float(de_bottom.mean()), 4),
    }


def main():
    if len(sys.argv) < 4:
        print("Usage: compare_screenshots.py <baseline_dir> <candidate_dir> <output_json> [prefix_filter]")
        sys.exit(2)
    base_dir, cand_dir, out_json = sys.argv[1], sys.argv[2], sys.argv[3]
    prefix = sys.argv[4] if len(sys.argv) > 4 else ""
    report = {}
    for fn in sorted(os.listdir(base_dir)):
        if not fn.endswith(".png") or (prefix and not fn.startswith(prefix)):
            continue
        pa = os.path.join(base_dir, fn)
        pb = os.path.join(cand_dir, fn)
        if os.path.isfile(pb):
            report[fn] = compare_pair(pa, pb)
    with open(out_json, "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=2)
    print(f"Compared {len(report)} pairs -> {out_json}")
    for k, v in report.items():
        print(f"  {k}: SSIM={v['ssim']} full_dE00={v['mean_de00_full']} top_dE00={v['mean_de00_top_glass']} bottom_dE00={v['mean_de00_bottom_glass']}")


if __name__ == "__main__":
    main()
