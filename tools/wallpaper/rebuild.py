"""Reconstruct the seven camera views and the material/geometry inputs for Qt."""
from hashlib import sha256
import sys

import cv2 as cv
import numpy as np

from materials import output, save, save_periodic
import landscape
import garden
import reef
import coast


def spectrum(rng):
    # A periodic box of correlated turbulence, short wind waves, and broad
    # swells. Store the derivatives of the latter two for specular lighting.
    n = 768
    fy, fx = np.meshgrid(np.fft.fftfreq(n), np.fft.fftfreq(n), indexing='ij')
    k = np.hypot(fx, fy)
    k[0, 0] = 1

    def field(power, low, high):
        amplitudes = k**(-power) * np.exp(-(low / k)**2 - (k / high)**2)
        return np.fft.fft2(rng.standard_normal((n, n))) * amplitudes

    def normal(values):
        a = np.fft.ifft2(values).real
        return a / a.std()

    # Resolve the dominant short waves over many texels. The two shorter
    # trains sample this slope field at higher frequencies in the lagoon.
    waves = field(2.1, .014, .085)
    save_periodic('weather.png', cv.merge([normal(field(1.52, .006, .26)) * 43 + 128,
                                          normal(waves * fx * 1j) * 42 + 128,
                                          normal(waves * fy * 1j) * 42 + 128]))


def main():
    cv.setNumThreads(4)
    output.mkdir(exist_ok=True)
    selected = {int(index) for index in sys.argv[1:]}
    if not selected or 0 in selected:
        spectrum(np.random.default_rng(2026))
    recipes = [landscape.meadow, garden.home, landscape.dunes,
               landscape.meadow, reef.school, garden.autumn, coast.island]
    manifest = output / 'images.sha256'
    hashes = {}
    if selected and manifest.exists():
        for line in manifest.read_text().splitlines():
            digest, file = line.split('  ')
            hashes[file] = digest
    for number, render in enumerate(recipes, 1):
        if selected and number not in selected:
            continue
        path, = (output.parents[1] / 'backgrounds').glob(f'{number:02}-*.webp')
        print(path.name, flush=True)
        data = path.read_bytes()
        view = cv.imdecode(np.frombuffer(data, np.uint8), cv.IMREAD_COLOR)
        if view is None or view.shape != (2160, 3840, 3):
            raise ValueError(f'Expected 4K image: {path}')
        view = cv.cvtColor(view, cv.COLOR_BGR2RGB)
        rng = np.random.default_rng(2001 + number)
        name = path.stem[3:]
        render(view, name, rng)
        # These two scenes never uncover hidden surfaces. Render directly
        # against the selected 4K still instead of decoding a second copy.
        if name not in ('autumn', 'red-moon-desert'):
            save(name + '.webp', view)
        hashes[path.name] = sha256(data).hexdigest()
    manifest.write_text(''.join(f'{hashes[name]}  {name}\n' for name in sorted(hashes)))


if __name__ == '__main__':
    main()
