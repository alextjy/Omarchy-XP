"""Separated rig, clean horizon, shallow-water lighting and palm crowns."""
import cv2 as cv
import numpy as np
from landscape import atmosphere
from materials import blur, composite, fill_holes, image, polygon, ramp, save


def boat(view):
    # Separate the rig and hull at the deck. The sails are curved surfaces,
    # with a shared attachment at the mast and independently tensioned sheets.
    region = view[1260:1660, 490:840]
    sails = np.zeros(region.shape[:2], 'f')
    polygon(sails, [(76,303),(77,239),(85,168),(100,116),(119,74),(135,52),
                    (145,190),(131,296),(153,311)])
    polygon(sails, [(144,86),(183,183),(233,328),(123,295),(147,189)])
    cv.line(sails, (134, 50), (161, 330), 1, 5)
    cv.line(sails, (71, 301), (158, 314), 1, 4)
    hull = np.zeros_like(sails)
    polygon(hull, [(30,358),(50,338),(39,324),(70,320),(78,312),(115,312),
                   (161,311),(224,326),(242,321),(269,337),(268,358)])
    red, green, blue = cv.split(region.astype('f'))
    edge = cv.dilate(sails, np.ones((10,10),np.uint8))
    alpha = blur(np.maximum(hull, edge*ramp(126, 88, blue-red)), .74)
    save('rig.png', np.dstack((region * (alpha > 0)[:, :, None], alpha*255)))
    # A separate depth profile for each sail. The boom, mast and boat are rigid.
    y, x = np.indices(sails.shape, dtype='f')
    port = ramp(69, 112, x)*ramp(151, 99, x)*ramp(60, 166, y)*ramp(300, 203, y)
    starboard = ramp(147, 193, x)*ramp(228, 180, x)*ramp(160, 272, y)*ramp(318, 282, y)
    save('canvas.png', (port + starboard)*sails*255)
    # Replace the boat, reflection and wake in the radiance field.
    rows = view[1260:1660, 386:860]
    mean = (rows[:, :30].astype('f').mean(1) + rows[:, -30:].astype('f').mean(1)) / 2
    area = np.zeros_like(rows[:, :, 0], 'f')
    area[37:395, 73:401] = 1
    area[333:390, 35:381] = 1
    composite(rows, mean[:, None, :], blur(area, 5))


def palms(view):
    area = view[1134:1638, 2118:3098]
    red, green, blue = cv.split(area.astype('f'))
    # A chromatic key preserves the open spaces between the pinnate leaflets.
    mask = np.zeros_like(red)
    for x, y, radius in [(194, 228, 186), (550, 236, 164), (763, 184, 178)]:
        cv.circle(mask, (x, y), radius, 1, -1)
    mask[399:] = 0
    opacity = np.maximum(ramp(149, 102, blue), ramp(48, 4, blue-red)*ramp(178, 128, green))*mask
    # Sunlit bark is much brighter than the leaflets. Track it separately
    # so that holes in a moving frond never cut through the rigid trunk.
    trunks = np.zeros_like(red)
    polygon(trunks, [(176,285),(207,272),(337,504),(274,504)])
    polygon(trunks, [(532,262),(575,262),(578,504),(536,504)])
    polygon(trunks, [(763,217),(795,217),(715,504),(686,504),(701,398)])
    wood = ramp(96, 48, blue-red)*trunks
    wood[459:] = ramp(74, 25, (blue-red)[459:])*trunks[459:]
    opacity = np.maximum(opacity, cv.morphologyEx(wood, cv.MORPH_CLOSE, np.ones((3,3), np.uint8)))
    holes = cv.dilate((opacity>.08).astype(np.uint8), np.ones((9,9), np.uint8))
    clean = fill_holes(area, holes)
    # Clear colour spill on thin frond tips.
    pigment = clean + (area - clean) / np.maximum(.5, opacity[:, :, None])
    save('fronds.png', np.dstack((pigment*(opacity>.002)[:, :, None], opacity*255)))
    composite(area, clean, blur(holes.astype('f'), .95))
    # Fill to the horizon across the entire trunk width so even bright
    # highlights on the sunward edge cannot enter the cloud field.
    strip = area[357:466]
    for left, right in [(202,328),(516,602),(667,776)]:
        near = strip[:,left-10:left].mean(1)
        far = strip[:,right:right+10].mean(1)
        strip[:,left:right] = image(cv.resize(np.stack((near,far),1), (right-left,len(strip))))


def island(view, name, rng):
    boat(view)
    palms(view)
    atmosphere(view, name, rng)
    sea = view[1584:]
    y, x = np.indices(sea.shape[:2], dtype='f')
    # Projected boundary of the submerged sand shelf. Include the trunks
    # and the island in the dry-land stencil.
    red, green, blue = cv.split(sea.astype('f'))
    dry = ((red > 102) & (red > blue*.82) | (blue < 69)) & (x > 2000) & (x < 3650) & (y < 102)
    for center in (2423, 2668, 2823):
        dry |= (np.abs(x-center) < 39) & (red > 35) & (y < 72)
    height = 17 + np.sin(x*.0011)*4
    wet = blur((~dry).astype('f') * ramp(height+2, height+12, y), 1.4)
    save('lagoon.png', cv.resize(wet, (1920, 288), interpolation=cv.INTER_AREA)*255)
    # The remaining radiance estimates the bottom, independent of the waves.
    bottom = cv.GaussianBlur(sea.astype('f'), (0, 0), 26, sigmaY=5)
    composite(sea, bottom, wet)
