"""Inverse lighting for cloud columns, turf and the red dune."""
import cv2 as cv
import numpy as np
from materials import blur, composite, image, positions, ramp, samples, save


def horizon(name, view):
    if name == 'azul':
        return np.full(3840, 1600)
    if name == 'stonehenge':
        # The stone silhouettes sit below the upper layer of cirrus.
        return np.full(3840, 1152)
    red, green, blue = cv.split(view[1080:1512].astype('f'))
    hit = (green > blue + 24) | (blue < 133)
    # Reject isolated compression specks above the skyline. Require a
    # sustained change of material over several adjacent scan lines.
    hit = cv.morphologyEx(hit.astype(np.uint8), cv.MORPH_OPEN, np.ones((7, 5), np.uint8))
    edge = np.where(hit.any(0), 1080 + hit.argmax(0), 1512).astype('f')
    edge = np.median(np.lib.stride_tricks.sliding_window_view(np.pad(edge,15,mode='edge'),31),1)
    # The distant mountains are blue as well.
    ridge = np.interp(np.arange(3840), [0, 56, 3460, 3514, 3558, 3629, 3707, 3784, 3839],
                      [1226, 1240, 1404, 1402, 1386, 1367, 1391, 1399, 1396])
    return np.minimum(np.maximum(edge, 1157), ridge)


def cloud_bank(layers):
    # Diffuse the measured density into the unseen space beyond each
    # edge. Replace fine structure with new turbulence at the same scale.
    rows, width = len(layers), layers.shape[1] // 8
    x = np.arange(width, dtype='f')[None,:,None]
    distance = np.minimum(x, width-1-x)
    sides = np.concatenate((layers[:, -1:], layers[:, :1]), axis=1)
    blend = ramp(0, width-1, x)
    # Extend the actual structure of each bank out of frame. Carry the
    # outermost columns through the seam instead of stretching them.
    bank = layers[:, :-width-1:-1]*(1-blend) + layers[:, width-1::-1]*blend
    turbulence = np.zeros((rows,width), 'f')
    rng = np.random.default_rng(2853)
    for radius in (4, 12, 36, 72):
        edges = cv.GaussianBlur(sides, (1, 6*radius+1), radius*.5)
        smooth = edges[:, :1]*(1-blend) + edges[:, 1:]*blend
        bank += (smooth-bank)*ramp(0, radius*1.5, distance)*.22
        field = rng.standard_normal((rows//radius+2, width//radius+2), dtype='f')
        turbulence += cv.resize(field, (width,rows), interpolation=cv.INTER_CUBIC) * radius**.34
    noise = turbulence[:,:,None]*ramp(0, 31, distance)
    bank += .102*noise*bank*(1-bank)
    # Break up the mirrored silhouettes away from either join.
    yy, xx = np.indices((rows, width), dtype='f')
    displacement = noise[:,:,0] * ramp(0, 86, distance[:,:,0])
    bank = cv.remap(bank, xx+1.7*displacement, yy+2.8*displacement,
                    cv.INTER_LINEAR, borderMode=cv.BORDER_REFLECT)
    return np.clip(bank, 0, 1)


def sunlight(column):
    # Integrate the incident ray once in cloud coordinates. The shadow
    # travels with the mass, including the two columns across the join.
    rows, width = column.shape
    y, x = np.indices((rows, width), dtype='f')
    step = column + .32
    optical = np.zeros_like(column)
    for distance, weight in [( .5, .15), (1., .27), (1.5, .23),
                             (2., .16), (2.6, .12), (3.2, .07)]:
        u = x - (.006*width*distance)*step
        v = np.maximum(0, y - (.024*rows*distance)*step)
        optical += weight * cv.remap(column, u, v, cv.INTER_LINEAR, borderMode=cv.BORDER_WRAP)
    return optical


def atmosphere(view, name, rng):
    # Estimate clear-sky radiance and optical depth independently. Scatter
    # into two altitude bands, so their density and illumination can evolve
    # independently while the mountains and the ground occlude both.
    edge = horizon(name, view)
    height = dict(bliss=1472, stonehenge=1152, azul=1600)[name]
    columns, rows = 3072, round(height * .8)
    x, y = np.meshgrid(np.linspace(0, 1, columns, dtype='f'),
                       np.linspace(0, 1, rows, dtype='f'))
    sky = view[:height]
    light = cv.resize(sky, (columns, rows), interpolation=cv.INTER_AREA).astype('f')
    boundary = cv.resize(edge.astype('f')[None, :], (columns, 1))
    visible = ramp(0, 3, boundary - y*height)
    if name == 'stonehenge':
        visible *= ramp(1, .86, y)
        clear = [90 + 58*y + 69*(1-x), 132 + 51*y + 53*(1-x), 184 + 38*y + 41*(1-x)]
        sun = np.float32([252, 252, 255])
    elif name == 'bliss':
        visible *= ramp(1, .975, y)
        clear = [30+138*y**1.65+58*(1-x)**3, 91+100*y**1.42+50*(1-x)**3,
                 232+6*y+10*(1-x)**3]
        sun = np.float32([248, 247, 249])
    else:
        clear = [6+51*y+14*x, 105+33*y+10*x, 151+18*y+6*x]
        sun = np.float32([241, 248, 247])
    clear = np.stack(clear, 2)
    # Fit the bare sky to the new exposure, using clear lines of sight.
    # This removes the colour jump between the rest pose and live scattering.
    delta = light - clear
    mask = visible * ramp(54, 5, delta.mean(2))
    def ambient(values):
        return blur(cv.resize(values, (96, 36), interpolation=cv.INTER_AREA), 4.)
    residual = ambient(delta * mask[:, :, None]) / (.14 + ambient(mask)[:, :, None])
    clear += cv.resize(np.clip(residual, -24, 24), (columns, rows), interpolation=cv.INTER_CUBIC)
    diff = np.maximum(sun - clear, 5)
    depth = np.sum((blur(light, .62)-clear)*diff, 2) / np.sum(diff*diff, 2)
    # Continue the air behind the hill before advecting it. The silhouettes
    # of terrain and clouds must never move across the sky together.
    depth = np.clip(depth, 0, .992)
    if name == 'bliss':
        # A stationary silhouette at 1/4 pixel precision occludes both
        # moving layers. One row replaces a full resolution coverage map.
        skyline = np.rint(boundary*4)
        save('ridge.png', cv.merge((skyline//256, skyline%256, np.zeros_like(skyline))))
        line = np.arange(rows)[:, None]
        limit = (boundary * rows / height).astype(int) - 5
        behind = np.maximum(line-limit, 0)
        # Diffuse the boundary values out under the hill, avoiding a second
        # silhouette of the same cloud at the bottom of the volume.
        clamped = depth[line-behind, np.arange(columns)]
        continuation = blur(clamped, 12)
        blend = ramp(-14, 5, line - limit).astype('f')
        depth = (clamped*(1-blend) + continuation*blend)*ramp(110,0,behind).astype('f')
    # Remove camera vignetting and local blue gradients from the moving mass.
    low = cv.resize(depth, (120, height//32), interpolation=cv.INTER_AREA)
    floor = blur(cv.erode(low, np.ones((9, 17), np.uint8)), 4.8)
    floor = cv.resize(np.minimum(floor, .045), depth.shape[1::-1])
    # Invert atmospheric transmittance. Dense cumulus must leave clear
    # sky when it moves away from its original column.
    depth = np.maximum(0, (depth - floor)/(1 - floor))
    if name == 'stonehenge':
        depth = blur(depth, 2.8)
    # Thin streaks are carried by the upper winds. Keep the bright core
    # and its softer perimeter in the same volume to avoid a second image.
    base = blur(depth, 12)
    veil = np.minimum(depth, .32 * base * (1 - ramp(.05,.38,base)))
    puff = (depth-veil) / (1 - veil)
    layers = cv.merge((puff, veil))
    volume = np.hstack((layers, cloud_bank(layers)))
    volume = np.dstack((volume, sunlight(volume[:,:,0])))
    save(name + '-sky.png', np.pad(volume, ((0,0),(1,1),(0,0)), mode='wrap') * 255)
    # Infer the colour transmitted through the air. Stable grain stays at
    # the sensor plane. Fill in the clear sky behind optically thick clouds.
    clear += floor[:, :, None] * diff
    background = cv.resize(clear, (3840, height), interpolation=cv.INTER_CUBIC)
    background += rng.normal(0, .82, (height, 3840, 1)).astype('f')
    composite(sky, background, cv.resize(visible, (3840, height)))


def sward(turf, rng):
    # Clumps grow from a common crown. Sort the roots from the stones to
    # the camera so nearer blades occlude the lower sections of older rows.
    rows, columns = 13, 4000
    count = rows * columns
    clumps = count // 5
    x = rng.uniform(-16, 3856, clumps).repeat(5)
    y = rng.uniform(0, len(turf) + 40, clumps).repeat(5)
    size = (y+230) / 670
    x += rng.normal(0, 11, count)*size
    y += rng.normal(0, 5, count)*size
    x = np.mod(x, 3840)
    y = np.clip(y, 3, 480)
    height = rng.normal(.083, .016, clumps).repeat(5) + rng.normal(0, .022, count)
    data = samples(count, 3)
    positions(data, x, y+1720)
    # Retain only broad variations in soil colour and exposure. Blade
    # length, growth direction, thickness and pigmentation are procedural.
    ground = blur(turf, 2.3)
    data[1] = ground[np.minimum(y.astype(int),len(turf)-1), x.astype(int)]
    data[2,:,0] = np.clip(height,.027,.165) * 1500
    data[2,:,1:] = rng.uniform(0, 255, (count,2))
    data = data[:, np.argsort(y)].reshape(3,rows,columns,3)
    save('sward.png', data.transpose(1,0,2,3).reshape(rows*3,columns,3))
    # Between the clumps, short undergrowth is below the resolving power
    # of the camera. Match the spatial grain of the surrounding turf.
    grain = rng.standard_normal(turf.shape[:2], dtype='f')
    fine = 4*grain + 16*blur(grain, 1.4)
    soil = ground + fine[:,:,None] * np.float32([.87,1.,.72])
    composite(turf, soil, .32 * ramp(0, 84, np.arange(len(turf))[:,None]))


def meadow(view, name, rng):
    atmosphere(view, name, rng)
    if name == 'stonehenge':
        sward(view[1720:], rng)
        return
    turf = view[1940:]
    n = 130000
    x = rng.integers(0, 3840, n)
    y = rng.integers(2, len(turf), n)
    size = .57 * (y / len(turf))**1.4
    length = rng.uniform(2, 19, n)*size + 1
    sway = rng.normal(.16, .39, n) * length
    shade = rng.normal(0, 13, n)[:, None]*np.array([.87, 1, .56])
    colours = image(blur(turf, 2)[y, x] + shade)
    for a, b, c, d, rgb in zip(x, y, x + sway.astype(int), y - length.astype(int), colours.tolist()):
        cv.line(turf, (a, b), (c, d), rgb, 1, cv.LINE_AA)


def dunes(view, name, rng):
    # Heights of the crest and the local aspect of the leeward slopes.
    red, green, blue = cv.split(view.astype('f'))
    ridge = (red[464:1170] > blue[464:1170]).argmax(0) + 464
    ridge[:1240] = np.interp(np.arange(1240), [0, 445, 912, 1240], [1102, 986, 850, 758])
    ridge = cv.GaussianBlur(ridge.astype('f')[None], (19, 1), 3)[0]
    y = np.arange(2160)[:, None]
    ground = ramp(1, 12, y - ridge)
    # Microfacets reflect more on the sunward face of each ripple.
    light = red*.6 + green*.4
    exposure = ramp(18, 178, light)
    ripple = np.maximum(light - blur(light, 9), 0)
    solar = np.clip(.24 * exposure + .9 * ramp(1, 30, ripple), 0, 1)
    # Encode the skyline at quarter-pixel precision. Blue gives the fraction
    # of exposed grains in each footprint of the wind field.
    h = np.rint((ridge[::2]-440) * 4)
    slopes = cv.resize((solar*ground).astype('f'), (1920, 540), interpolation=cv.INTER_AREA)
    high, low, density = np.broadcast_arrays(h//256, h%256, slopes)
    save('saltation.png', np.stack((high, low, density*255), 2))
