"""Offline, registered 4K reconstruction of seven Magpie GPT Image renders."""
import argparse
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

import cv2 as cv
import numpy as np

from materials import blur, image, ramp


def reconstruct(sensor, program, work):
    height, width = sensor.shape[:2]
    if width >= 3840 and height >= 2160:
        return cv.resize(sensor, (3840, 2160), interpolation=cv.INTER_AREA).astype('f')
    step, margin = 320, 40
    source = work / 'input'
    target = work / 'output'
    source.mkdir()
    target.mkdir()
    tiles = []
    for row in range(0, height, step):
        for col in range(0, width, step):
            x, y = max(0, col-margin), max(0, row-margin)
            right = min(width, col+step+margin)
            bottom = min(height, row+step+margin)
            name = f'{row}-{col}.png'
            if not cv.imwrite(str(source / name), sensor[y:bottom, x:right]):
                raise IOError(name)
            tiles.append((name, x, y, right, bottom))

    # Run one inference per expanded tile. Joining the engine's internal
    # tiles directly can leave rectangular changes of texture on fish scales.
    subprocess.run([str(program), '-m', str(program.parent / 'models'),
                    '-n', 'realesrgan-x4plus', '-s', '4', '-t', str(step + 2*margin),
                    '-j', '1:1:1', '-i', str(source), '-o', str(target), '-f', 'png'],
                   check=True)
    colour = np.zeros((2160, 3840, 3), 'f')
    weight = np.zeros((2160, 3840), 'f')
    sx, sy = 3840 / width, 2160 / height

    def window(start, end, limit, scale):
        indices = np.arange(end-start, dtype='f') + .5
        left = indices if start else np.inf
        right = end-start-indices if end < limit else np.inf
        return np.broadcast_to(ramp(8*scale, (2*margin-8)*scale, np.minimum(left, right)), indices.shape)

    for name, x, y, right, bottom in tiles:
        patch = cv.imread(str(target / name))
        if patch is None or patch.shape[:2] != (4*(bottom-y), 4*(right-x)):
            raise ValueError(f'Invalid reconstruction for {name}')
        x, right = round(x*sx), round(right*sx)
        y, bottom = round(y*sy), round(bottom*sy)
        patch = cv.resize(patch, (right-x, bottom-y), interpolation=cv.INTER_AREA)
        mask = np.outer(window(y, bottom, 2160, sy), window(x, right, 3840, sx))
        colour[y:bottom, x:right] += patch * mask[:, :, None]
        weight[y:bottom, x:right] += mask
    return colour / weight[:, :, None]


def finish(render, recovered, reference, number):
    # Keep GPT Image's precise geometry, colours and resolved texture. Use
    # only the extra frequencies above the input sampling limit from SR.
    base = cv.resize(render.astype('f'), (3840, 2160), interpolation=cv.INTER_LANCZOS4)
    high = recovered - base
    restored = base + .74 * (high - blur(high, 1.64))
    # Estimate the broad colour cast per surface. Downsample the reference
    # before the fit. None of its edges or texture enter the reconstruction.
    small = (96, 54)
    original = cv.resize(reference, small, interpolation=cv.INTER_AREA).astype('f')
    sample = cv.resize(render, small, interpolation=cv.INTER_AREA).astype('f')
    bias = original - sample
    # Reject misregistered edges, especially where sea meets the white sand.
    weight = 1. / (1 + np.mean(bias**2, 2, keepdims=True)/625)
    bias = blur(bias * weight, 2.2) / (blur(weight, 2.2)[:, :, None] + .018)
    restored += cv.resize(bias, (3840, 2160), interpolation=cv.INTER_CUBIC)
    # Subtle monochrome dither suppresses banding in the 8-bit gradients.
    grain = np.random.default_rng(2001+number).standard_normal(restored.shape[:2], dtype='f')
    return image(restored + .7*grain[:, :, None])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('renders', type=Path, help='GPT Image PNGs with matching stems')
    parser.add_argument('references', type=Path, help='Colour reference WebPs')
    parser.add_argument('program', type=Path, help='Path to realesrgan-ncnn-vulkan')
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.references.resolve() == args.output.resolve():
        parser.error('Use a separate output directory to preserve the references')
    cv.setNumThreads(4)
    args.output.mkdir(parents=True, exist_ok=True)
    for number in range(1, 8):
        path, = args.references.glob(f'{number:02}-*.webp')
        print(path.name, flush=True)
        reference = cv.imread(str(path))
        if reference is None or reference.shape != (2160, 3840, 3):
            raise ValueError(f'Expected a 3840 × 2160 reference at {path}')
        render = cv.imread(str(args.renders / (path.stem + '.png')))
        if render is None or abs(render.shape[1] / render.shape[0] - 16/9) > .005:
            raise ValueError(f'Expected a widescreen render for {path.name}')
        with TemporaryDirectory(dir=args.output) as temporary:
            work = Path(temporary)
            developed = reconstruct(render, args.program.resolve(), work)
            result = finish(render, developed, reference, number)
            if not cv.imwrite(str(work / path.name), result, [cv.IMWRITE_WEBP_QUALITY, 98]):
                raise IOError(path.name)
            (work / path.name).replace(args.output / path.name)


if __name__ == '__main__':
    main()
