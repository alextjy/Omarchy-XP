"""Fit fish cross sections, a pigment field and refracted sunlight."""
import cv2 as cv
import numpy as np
from materials import blur, fill_holes, image, polygon, ramp, save, save_periodic


def body(species, rgb, water, mask):
    striped = species == 'butterfly'
    mask = mask.copy()
    if striped:
        # The fine rays of the caudal fin are nearly transparent.
        polygon(mask, [(93,385),(167,445),(198,481),(178,526),(53,575),
                       (33,546),(47,518),(83,462)])
    else:
        mask[:85, :90] = 0
    contours = cv.findContours(mask, cv.RETR_EXTERNAL, cv.CHAIN_APPROX_SIMPLE)[0]
    mask.fill(0)
    cv.drawContours(mask, [max(contours, key=cv.contourArea)], -1, 1, cv.FILLED)
    h, w = mask.shape
    y, x = np.indices((h, w), dtype='f')
    u, v = x/w, y/h
    # Loft the body between dorsal and ventral profiles. The third channel
    # is the half-breadth at the lateral line, dropping to zero on the tail.
    dorsal = mask.argmax(0)
    ventral = h - mask[::-1].argmax(0)
    valid, = np.where(ventral - dorsal < h)
    arc = np.clip((u[0]-.18) / (.64 if striped else .78), 0, 1)
    breadth = np.maximum(0, np.sin(np.pi*arc))**.77
    profiles = np.stack((dorsal/h, ventral/h, breadth), axis=1)
    profiles[:valid[0]] = profiles[valid[0]]
    profiles[valid[-1]:] = profiles[valid[-1]]
    save(species + '-sections.png', cv.resize(profiles[None].astype('f'), (512, 2),
                                               interpolation=cv.INTER_AREA)*255)
    coverage = blur(cv.erode(mask, np.ones((4, 4), np.uint8)).astype('f'), 1.05)
    if striped:
        coverage *= .46 + .54 * ramp(.04, .18, u)
    # Keep the scale detail from the new exposure and remove water colour
    # from the translucent outer edges.
    pigment = water + (rgb.astype('f') - water) / np.maximum(.55, coverage[:, :, None])
    save(species+'.png', np.dstack((pigment * (coverage > .001)[:, :, None], coverage*255)))


def light(rng):
    # Trace rays refracted by a gravity/capillary surface onto a plane below
    # the water. Wrap both axes to produce a continuous solar concentration field.
    n = 2048
    h = np.zeros((n, n), 'f')
    for grid, size in [(7, 1.), (15, .23), (27, .045), (39, .009)]:
        z = rng.normal(size=(grid, grid)).astype('f')
        a = np.arange(n, dtype='f') * grid/n
        h += size * cv.remap(z, *np.meshgrid(a, a), cv.INTER_CUBIC, borderMode=cv.BORDER_WRAP)
    normal = [(np.roll(h, 1, axis) - np.roll(h, -1, axis))*.5 for axis in (0, 1)]
    y, x = np.indices(h.shape)
    rays = np.zeros((768, 768), 'f')
    hits = tuple(((pos + dn*4800) * 768/n).astype(int) % 768 for pos, dn in zip((y, x), normal))
    np.add.at(rays, hits, 1)
    save_periodic('irradiance.png', blur(np.pad(rays, 10, mode='wrap'), 2.45)[10:-10, 10:-10]*10)


def school(view, name, rng):
    red, green, blue = cv.split(view.astype('f'))
    distance = np.maximum(red - .42*blue, green - .85*blue)
    matte = (distance > -6).astype(np.uint8)
    holes = (distance > -18).astype(np.uint8)
    holes[:480] = 0
    polygon(holes, [(2460, 1050), (2535, 860), (2676, 960), (2592, 1084)])
    # Fit the bulk attenuation of blue light from water between the fish.
    rgb = cv.resize(view, (960, 540), interpolation=cv.INTER_AREA)
    holes = cv.dilate(cv.resize(holes, (960, 540)), np.ones((13, 13), np.uint8))
    clear = fill_holes(rgb, holes)
    water = cv.resize(blur(clear, 15), (3840, 2160), interpolation=cv.INTER_CUBIC)
    for species, x, y, w, h in [('tang', 1730, 1215, 750, 560), ('butterfly', 2440, 500, 980, 910)]:
        area = np.s_[y:y+h, x:x+w]
        body(species, view[area], water[area], matte[area])
    scattering = cv.resize(clear, (3840, 2160), interpolation=cv.INTER_CUBIC)
    grain = rng.standard_normal(red.shape, dtype='f')
    view[:] = image(water*.68 + scattering*.32 + grain[:, :, None]*1.45)
    light(rng)
