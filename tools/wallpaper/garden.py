"""Anchor and pigment data for live vegetation, in the 4K camera plane."""
import cv2 as cv
import numpy as np
from materials import blur, composite, fill_holes, image, polygon, positions, ramp, samples, save


def geranium(view, rng):
    plants = view[1200:1572, 890:1605]
    red, green, blue = cv.split(plants.astype('f'))
    blooms = np.zeros_like(red)
    # Trace the joints from the inflorescence to the first occluding leaf.
    stems = [((81,130), (111,269), 10), ((191,115),(223,220), 4),
             ((324,107),(312,210), 8), ((374,84),(330,222),5),
             ((487,116),(454,205),4), ((610,265),(559,334),5)]
    boxes = [(58,102,101,141), (125,47,255,140), (285,88,345,170),
             (312,20,445,123), (460,55,511,131), (550,201,679,307)]
    stems_mask = np.zeros_like(blooms)
    for (tip, root, width), (x1,y1,x2,y2) in zip(stems, boxes):
        cv.line(stems_mask, tip, root, 1, width+5)
        blooms[y1:y2, x1:x2] = 1
    # The wall contains no green, and its red-blue difference is much
    # smaller than on the open flowers.
    key = np.maximum.reduce((ramp(46, 8, red-green), ramp(67, 100, red-blue),
                             ramp(68, 37, green)))
    key = np.maximum(key, ramp(138, 102, red))
    # Remove isolated flecks of stucco and anchor the small side bud.
    _, labels, stats, _ = cv.connectedComponentsWithStats((key*blooms>.36).astype(np.uint8))
    keep = stats[:, cv.CC_STAT_AREA] > 190
    keep[0] = False
    opacity = blur(key * blooms * keep[labels], .6)
    # The live stem reaches the calyx. Remove any short length of stem
    # that would otherwise rotate with the flower and split into two.
    for a, b in [((192,119),(201,145)), ((373,88),(362,128)),
                 ((599,284),(584,309)), ((83,136),(89,149))]:
        cv.line(opacity, a, b, 0, 10)
    cv.line(opacity, (299,158), (321,162), .88, 3)
    pigment = plants.copy()
    cv.line(pigment, (299,158), (321,162), (62,63,41), 2, cv.LINE_AA)
    cv.line(pigment, (317,112), (321,162), (116,109,69), 3, cv.LINE_AA)
    cv.line(opacity, (317,112), (321,162), .87, 3)
    save('flowers.png', np.dstack((pigment * (opacity > 0)[:, :, None], opacity*255)))
    holes = cv.dilate((key*blooms>.36).astype(np.uint8), np.ones((5,5), np.uint8))
    holes[stems_mask>0] = 1
    wall = fill_holes(plants, holes)
    wall += rng.normal(0, 2.3, (len(wall), wall.shape[1], 1)).astype('f')
    composite(plants, wall, blur(holes.astype('f'), .9))


def home(view, name, rng):
    geranium(view, rng)
    # Isolate the exposed leaves of the geranium. Each blade has a flexible
    # petiole and a broad, heavier lamina that turns towards the light.
    pot = view[1370:1656, 890:1506]
    red, green, blue = cv.split(pot.astype('f'))
    leaves = np.zeros_like(red)
    for points in [
        [(12,112),(29,86),(63,94),(97,108),(80,143),(19,119)],
        [(117,64),(167,46),(191,72),(185,82),(140,79)],
        [(185,47),(196,33),(229,44),(250,72),(238,78),(210,73)],
        [(246,61),(259,41),(293,29),(318,55),(317,66),(259,65)],
        [(349,54),(368,12),(394,15),(440,53),(439,64),(387,62)],
        [(463,87),(509,76),(539,95),(553,127),(495,119)],
        [(23,220),(44,197),(108,191),(119,215),(74,237),(14,243)],
    ]:
        polygon(leaves, points)
    mask = blur(leaves*ramp(56,13,red-green), 1.1)
    clean = fill_holes(pot, cv.dilate((mask>.22).astype(np.uint8), np.ones((4,4),np.uint8)))
    save('geranium.png', np.dstack((pot*(mask>.001)[:,:,None], mask*255)))
    composite(pot, clean, mask)
    # Separate upright herbs by their main shoot. A distinct, branching
    # foreground grows in front of each group in the vertex shader.
    region = view[1400:, :2536]
    red, green, blue = cv.split(region.astype('f'))
    mask = np.zeros_like(red)
    polygon(mask, [(0,215),(50,200),(271,45),(655,0),(702,102),(855,126),
                   (902,276),(1073,602),(1086,760),(0,760)])
    polygon(mask, [(1330,760),(1361,468),(1467,292),(1532,137),(1608,86),
                   (1821,38),(2022,42),(2424,194),(2536,484),(2536,760)])
    y, x = np.indices(red.shape, dtype='f')
    visible = mask * ramp(58, 6, red - green) * ramp(620, 337, y)
    visible *= np.where(x < 1150, ramp(350, 194, y), 1)
    visible *= np.where(x < 1150, ramp(905, 765, x), ramp(1452, 1552, x))
    visible *= ramp(2540, 2428, x)
    wall = fill_holes(region, cv.dilate((visible>.24).astype(np.uint8), np.ones((5,5), np.uint8)))
    opacity = blur(visible, .6)
    pigment = wall + (region - wall) / np.maximum(.6, opacity[:, :, None])
    save('herbs.png', np.dstack((pigment*(opacity>.002)[:, :, None], opacity*255)))
    composite(region, wall, ramp(0, .76, opacity))
    # Retain a local colour sample for each new shoot. Reject plaster and
    # anything on the pot, ladder or window.
    select = (mask>0) & (red < green+9) & ((x<905) | (x>1510)) & (green>60)
    select &= ((x < 790) | (x > 1584) | (y > 280))
    yy, xx = np.nonzero(select)
    pick = rng.integers(0, len(xx), 3500)
    xx, yy = xx[pick], yy[pick]
    herbs = samples(len(xx), 3)
    positions(herbs, xx, yy+1400)
    herbs[1] = np.stack([red, green, blue], 2)[yy, xx]
    herbs[2] = rng.uniform(0,255,herbs[2].shape)
    save('sprigs.png', herbs)


def leaf_materials(rng):
    # Model the silhouette and veins of four different maple leaves.
    tiles = []
    tips = np.array([[0,46],[-4,22],[-29,30],[-25,20],[-48,3],[-39,0],
                     [-43,-18],[-21,-13],[-20,-23],[-10,-19],[0,-51],
                     [10,-19],[21,-25],[20,-12],[41,-22],[39,-2],[49,2],
                     [25,19],[30,30],[4,22],[0,46]])
    for _ in range(4):
        tile = np.zeros((128, 128), 'f')
        points = tips+[64,64]+rng.uniform(-5,5,tips.shape)
        polygon(tile, points, 192)
        # The branching pattern and weathering vary from leaf to leaf.
        centre = np.array([64,81])
        for tip in points[[2,4,6,10,14,16,18]]:
            cv.line(tile, tuple(centre), tuple(tip.astype(int)), 231, 2)
            axis = tip - centre
            side = np.array([-axis[1],axis[0]])*.13
            for length in (.24,.43,.68):
                start = centre + length*axis
                for sign in (-1,1):
                    end = start+.14*axis+sign*side
                    cv.line(tile, tuple(start.astype(int)), tuple(end.astype(int)), 226, 1)
        cv.line(tile, (64,81), (64,122), 223, 3)
        material = blur(tile, 1.65)
        blemishes = cv.resize(rng.uniform(.65,1.22,(12,12)), tile.shape, interpolation=cv.INTER_CUBIC)
        material *= blemishes + rng.normal(0, .039, tile.shape)
        tiles.append(material)
    save('maple.png', np.hstack(tiles))


def autumn(view, name, rng):
    leaf_materials(rng)
    red, green, blue = cv.split(view[:1540].astype('f'))
    foliage = (red > 85) & (green > 29) & (red > blue*2.2) & (green > blue*1.2)
    canopy = np.zeros_like(red, np.uint8)
    polygon(canopy, np.array([(0,0),(960,0),(960,280),(790,310),(679,326),
                              (564,305),(470,270),(385,286),(340,320),(295,301),
                              (237,364),(151,370),(38,285),(0,293)])*4)
    foliage &= canopy.astype(bool)
    # Seed around contrast boundaries, where individual twigs are resolved.
    edge = cv.dilate((~foliage).astype(np.uint8), np.ones((21,21), np.uint8))
    yy, xx = np.nonzero(foliage & (edge>0))
    pick = rng.integers(0, len(xx), 2200)
    xx, yy = xx[pick], yy[pick]
    order = np.argsort(np.abs(xx-1900))
    xx, yy = xx[order], yy[order]
    samples_rgb = blur(view[:1540], 1.4)[yy,xx]
    # Two leaves and a short twig share each attachment. Store them in
    # one row of attributes so one contiguous mesh draws the entire crown.
    branches = samples(len(xx), 3)
    positions(branches, xx, yy)
    branches[1] = samples_rgb
    branches[2] = rng.uniform(0, 255, branches[2].shape)
    save('twigs.png', branches)
    # Choose overhanging branch tips, including depth and the landing point
    # on the lane. Use measured colours from the corresponding twig.
    origins = [(760,1080),(2333,1002),(1548,806),(2040,958),(1265,786),(2908,946),
               (1690,1030),(1077,890),(2297,650),(1942,932),(2576,1011),(1190,750),
               (1358,870),(749,1298),(1879,729),(2860,916),(1660,831),(2229,1050),
               (1294,1140),(2737,786),(917,910),(2375,811),(1564,938),(2058,1138)]
    fallen = samples(len(origins), 3)
    pick = [np.argmin((xx-a)**2 + (yy-b)**2) for a,b in origins]
    fallen[:] = branches[:, pick]
    save('fall.png', fallen)
