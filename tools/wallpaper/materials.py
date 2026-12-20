"""Offline utilities. Photo coordinates are physical pixels, RGB, origin at top left."""
from pathlib import Path

import cv2 as cv
import numpy as np

output = Path(__file__).resolve().parents[2] / 'alextjy.luna/wallpaper'


def image(values):
    return np.clip(np.rint(values), 0, 255).astype(np.uint8)


def save(name, pixels):
    data = image(pixels)
    if data.ndim == 3:
        data = cv.cvtColor(data, cv.COLOR_RGBA2BGRA if data.shape[2] == 4 else cv.COLOR_RGB2BGR)
    options = [cv.IMWRITE_WEBP_QUALITY, 95] if name.endswith('.webp') else []
    if not cv.imwrite(str(output / name), data, options):
        raise IOError(name)


def save_periodic(name, pixels):
    # Qt image samplers clamp by default. Include both neighbours for
    # bilinear filtering across the boundary, matching periodicUV in GLSL.
    assert pixels.shape[:2] == (768, 768)
    save(name, cv.copyMakeBorder(pixels, 1, 1, 1, 1, cv.BORDER_WRAP))


def blur(values, sigma):
    return cv.GaussianBlur(values, (0, 0), sigma)


def ramp(a, b, values):
    f = np.clip((values - a) / (b - a), 0., 1.)
    return f * f * (3 - 2 * f)


def polygon(mask, points, value=1):
    cv.fillPoly(mask, [np.int32(points)], value)


def fill_holes(photo, holes):
    # A normalized convolution pyramid propagates the nearest known colours
    # through occlusions. Each finer level overrides the coarser estimate.
    valid = 1 - holes.astype('f')
    layer = np.dstack((photo * valid[:, :, None], valid))
    pyramid = [layer]
    for _ in range(9):
        layer = cv.pyrDown(layer)
        pyramid.append(layer)
    for src in reversed(pyramid[:-1]):
        layer = src + (1 - src[:, :, 3:]) * cv.pyrUp(layer, dstsize=src.shape[1::-1])
    return layer[:, :, :3] / np.maximum(layer[:, :, 3:], 1e-6)


def composite(dst, src, alpha):
    dst[:] = image(dst + alpha[:, :, None] * (src.astype('f') - dst))


def samples(count, rows):
    # Column-major attributes, one texel per instance and attribute. GridMesh
    # is a strip on the GPU. The vertex program looks up the matching column.
    return np.zeros((rows, count, 3), 'f')


def positions(data, x, y):
    ix, iy = np.rint(x).astype(int), np.rint(y).astype(int)
    data[0] = np.stack((ix % 256, iy % 256, ix // 256 + 16 * (iy // 256)), axis=1)
