// Original 64-unit icon masters. The same objects are used by the desktop,
// the navigation controls and the contact sheet. Each composition has its own silhouette.
const iconLibrary = (() => {
    const paints = {
        pearl: 'ffffff eef5ff c2d4f1 8aa2d0 536aa2',
        steel: 'f3ffff b2cbeb 849ac5 435789 282d60',
        rim: '273777 6285b6 cbe3ff ffffff',
        blue: 'e0ffff 75d6ff 3188f4 1456ce 172883',
        screen: '142986 094ebf 198ff8 6adeff cfffff',
        ocean: 'e8ffff 48dcff 1284f2 0b3bb8 071c68',
        leaf: 'faffb0 acee56 57bf2d 2c9715 155118',
        green: 'e6ff9f 8ee835 39ae1e 008236 005638',
        gold: 'ffffdf fff188 ffd250 ffaf24 db7408',
        tan: 'fff494 ffd540 e58d0d a44a06',
        red: 'ffe7b8 ffaf63 fb5925 d82c0d 831319',
        aqua: 'e6ffff 94fff0 19caca 087e99 154282',
        violet: 'f6ecff cdcaff 878cee 505bbd 3c3889',
        paper: 'ffffff ffffff f5f8ff d5e2f2 a0b5d6',
        ink: 'cde6ff 577399 415574 1e2b4b 070f21',
        wood: 'ffe6a9 fbae51 d07629 a94918 6a2911',
        shine: 'ffffffd6 ffffff66 ffffff00'
    }
    function gradient([name, colors]) {
        const values = colors.split(' ')
        const stops = values.map((v,i) => `<stop offset="${i/(values.length-1)}" stop-color="#${v}"/>`).join('')
        if (['ocean', 'green', 'violet'].includes(name)) {
            return `<radialGradient id="${name}" cx=".3" cy=".2" r=".86">${stops}</radialGradient>`
        }
        return `<linearGradient id="${name}" x2="${name==='shine'?0:'.36'}" y2="1">${stops}</linearGradient>`
    }
    const paint = name => name.startsWith('#') || name === 'none' ? name : `url(#${name})`
    const edge = '#344980'
    const attrs = (f,s,w) => `fill="${paint(f)}" stroke="${s}" stroke-width="${w}"`
    const path = (d,f='none',s=edge,w=1.4) => `<path d="${d}" ${attrs(f,s,w)}/>`
    const line = (d,s='#fff',w=1.6) => path(d,'none',s,w)
    const box = (x,y,w,h,r,f,s=edge,sw=1.4) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" ${attrs(f,s,sw)}/>`
    const oval = (x,y,a,b,f,s='none',sw=1.4) => `<ellipse cx="${x}" cy="${y}" rx="${a}" ry="${b}" ${attrs(f,s,sw)}/>`
    const group = (transform,body) => `<g transform="${transform}">${body}</g>`
    const dots = (x,y,n,color='#74ff34') => Array.from({length:n},(_,i)=>oval(x+6*i,y,2,1.7,color,'#365266',.9)).join('')
    const glass = oval(26,17,16,10,'shine') + oval(18,14,5,2.5,'#ffffffba')
    const object = {}
    const use = (key,x=0,y=0,size=64,angle=0) =>
        `<g transform="translate(${x} ${y}) scale(${size/64}) rotate(${angle} 32 32)">${object[key]}</g>`
    object.globe = oval(32,32,29,29,'ocean','#123c85') +
        path('M5 23Q9 9 26 5L29 9 22 13 21 18 15 18 14 23 20 25 24 22 28 28 35 32 31 41 26 44 23 55 20 48 20 40 15 36 16 30 9 28Z M36 6Q51 8 57 22L52 26 48 19 43 21 46 25 54 29 50 36 44 35 43 45 36 51 35 42 31 37 36 29 42 28 39 24 34 24 31 19 38 14 34 11Z','leaf','#499131',.9) +
        line('M6 32Q31 38 58 29M32 4Q8 33 32 59M32 4Q55 33 32 59','#e6ffff70',1) +
        line('M6 28Q9 10 26 6','#ebffff',2.2) + glass
    // A landmark and skyline distinguish destinations even in the compact route picker.
    function skyline(sky,landmark) {
        return oval(32,32,30,30,sky,'#42507f')+
            path('M6 45V38H11V32H16V41H22V35H39V40H45V30H50V37H57V46Q33 69 6 45Z','#14265952','none')+
            landmark+path('M6 45Q32 40 58 45Q32 78 6 45Z','screen','#163b82',1)+
            line('M17 48H39M36 51H46M22 53H31','#d3f5ff',1.1)+glass
    }
    object.tokyo = skyline('blue',line('M32 7V18M22 43Q31 34 32 16Q34 34 42 43M26 37H38M27 31H37','#92341b',3.6)+
        line('M32 7V18M22 43Q31 34 32 16Q34 34 42 43M26 37H38M27 31H37','#ff7527',2)+
        line('M25 29H39M29 20H35','#fff',3))
    object.hk = skyline('violet',path('M20 43V22L34 12V25L43 32V43Z','aqua',edge)+
        line('M21 22L42 42M34 12V43M34 25L21 40M34 10V6M29 13V9','#f1ffff',1.8))
    object.osaka = skyline('aqua',box(23,22,18,21,0,'paper')+
        path('M15 40L24 32H40L49 40ZM17 31L26 23H38L47 31ZM20 22L32 12L44 22Z','green','#0d5c55')+
        line('M25 16L21 12M39 16L43 12','#ffdd43',3))
    object.sg = skyline('gold',path('M15 43L18 23H24L21 43M28 43L31 22H36L35 43M41 43L43 21H48L48 43','pearl')+
        path('M11 19Q33 20 53 15L49 23L14 25Z','aqua',edge))
    object.sea = skyline('ocean',line('M32 8V43M25 43L32 21L39 43','#e8f6ff',3)+
        oval(32,22,15,5,'pearl')+oval(32,19,11,3,'gold','#bd6d11',1))
    object.de = skyline('leaf',path('M15 43V24H22V43M25 43V13H33L38 20V43M41 43V28H49V43','blue',edge)+
        line('M29 18V39M32 23H36M32 29H36M18 27V38M45 31V39','#dbf8ff',1.8))
    const panel = box(8,10,45,33,3,'rim') + box(10,12,41,29,2,'screen','#132775',1.2) +
        path('M11 27V13H49Q30 16 11 27','shine','none') + line('M15 16H27M15 19H23','#fff9',1.2)
    object.pc = path('M17 44L9 53 10 58 44 61 54 55 52 51 39 47Z','steel') +
        path('M20 43L15 54 43 56 48 52 43 42Z','pearl') +
        path('M7 8L18 2 56 3Q62 4 62 10V35L53 49 8 43Z','steel') +
        path('M7 8L18 2 56 3 51 9Z','pearl') +
        group('matrix(1 .07 0 1 -3 -1)',box(6,6,50,42,5,'pearl')+panel+dots(46,45,1))
    object.lcd = path('M26 40H39L41 51 54 55 52 59H11L10 56 24 51Z','steel') +
        line('M14 56H50') + box(2,5,60,43,4,'pearl') + box(5,8,54,35,2,'screen','#253863',2) +
        path('M6 34V9H57Q25 14 6 34','shine','none') + dots(55,45,1)
    object.laptop = group('matrix(.88 0 .12 1 -1 -2)',box(3,6,58,41,4,'steel')+box(6,9,52,35,2,'screen')+
        path('M8 34V10H58Q28 14 8 34','shine','none')) +
        path('M7 44H58L63 55 60 59H6L2 55Z','pearl') +
        line('M10 47H55M9 50H56M27 54H37','#5a6899',2) + dots(51,56,2)
    object.tower = path('M11 10L26 2 55 5 55 51 41 61 11 58Z','steel') +
        path('M11 10L26 2 55 5 41 13Z','paper') +
        path('M11 10L41 13V61L11 58Z','pearl') +
        line('M16 17L36 19M16 24L36 26M16 49L36 51M16 53L36 55','#54689c',2.7) +
        oval(26,37,5,5,'green',edge) + dots(36,31,1)
    object.drive = path('M4 38L17 13Q18 10 22 10H50Q54 10 55 14L61 38 60 52 5 52Z','pearl') +
        box(3,37,58,17,4,'steel')+box(6,40,52,10,2,'ink') +
        line('M10 43H36','#a9c6e6',2)+dots(47,46,2) +
        oval(34,24,16,9,'rim','#7996b9')+oval(34,24,5,3,'steel')+line('M9 34L19 15H32')
    object.router = line('M13 36L8 6M53 36L56 6','#273969',5) +
        line('M12 34L7 6M52 36L55 6','#a5bcdd',1.7) +
        path('M3 39L15 24H52L61 39V51H3Z','pearl') +
        box(3,37,58,17,5,'blue') + line('M8 40H56','#defaff')+dots(13,46,4)+box(44,44,11,4,1,'ink')
    object.phone = box(15,2,34,60,7,'ink') + box(18,9,28,44,2,'screen') +
        path('M19 37V10H45Z','shine','none') + line('M28 6H36M30 57H34','#eff9ff',2)
    object.plug = line('M19 58Q29 48 32 40','#303559',10)+line('M19 56L32 39','#8bbcfd',4)+
        path('M10 17H19V6H45V17H54V44H10Z','aqua')+box(15,23,34,12,1,'pearl')+
        line('M23 9V16M29 9V16M35 9V16M41 9V16','#cb8007',3)
    object.disc = oval(32,32,28,28,'rim',edge) +
        path('M13 12L32 32 48 55 57 44 32 32 24 6Z','#ebffff','none') +
        path('M5 34L32 32 57 22 53 14 32 32 6 44Z','#64daec','none') +
        oval(32,32,10,10,'pearl','#647aaa')+oval(32,32,5,5,'steel',edge)
    object.sheet = path('M10 3H40L55 18V61H10Z','paper') +
        path('M40 3V18H55Z','pearl') + line('M18 26H46M18 33H46M18 40H46M18 47H37','#5487bc',2.4)
    object.folder = path('M3 52V11Q3 7 7 7H22L28 14H54Q58 14 58 19V52Z','tan','#a95507') +
        path('M8 16H55V48H8Z','paper','#ac8b37')+
        path('M3 53L9 24Q10 20 14 20H59Q63 20 62 24L56 53Q55 57 51 57H7Q3 57 3 53Z','gold','#ae640c')+
        line('M6 50L12 23H59','#ffffe7',2.5)+line('M15 27H37','#fff8b7',2)
    object.photo = box(3,7,58,50,2,'paper')+box(7,11,50,41,1,'blue') +
        oval(42,21,6,6,'gold') + path('M8 45L21 25 39 45 49 34 56 41V51H8Z','leaf','#248353',1)+
        path('M16 33L21 25 28 33 21 31Z','#fff','none')
    object.book = box(9,6,48,55,5,'paper')+box(7,3,48,53,4,'blue')+
        line('M15 6V53','#0f419e',3)+box(22,14,26,16,1,'paper')+line('M26 20H43M26 24H38','#5475a5',1.4) +
        path('M40 45H49V61L44 57 40 61Z','red','#923e12',1)
    object.pad = box(7,6,50,55,5,'wood','#70410d') +box(11,10,42,46,1,'paper') +
        box(20,3,24,11,3,'steel')+line('M24 7H40')+line('M17 22H46M17 30H46M17 38H46M17 46H36','#679bcb',2)
    object.pen = path('M3 61L8 42 46 4Q50 0 57 7Q64 14 60 18L22 56Z','gold','#83400e')+
        line('M14 44L48 10','#fffbc8',3)+path('M3 61L8 42 22 56Z','paper','#93450c')+
        path('M3 61L6 52 12 58Z','ink','#2d2c4e')+path('M40 10L46 4Q51 0 58 7Q64 13 60 18L54 24Z','red','#904118')+
        line('M40 12L52 24','#526797',5)+line('M39 11L49 21','#fff',2)
    object.palette = path('M32 4C15 3 2 14 2 34S22 63 38 59Q48 56 43 45Q37 35 53 33C71 31 59 6 32 4Z','pearl') +
        oval(31,42,5,6,'steel',edge) +
        [[14,37,'red'],[16,22,'gold'],[30,14,'green'],[46,19,'blue']].map(([x,y,p])=>
            oval(x,y,6,6,p,'#60608a',1)+oval(x-1,y-2,3,1.6,'#fff9')).join('')
    object.brush = path('M12 45L51 4Q56 -1 59 6L26 52Z','wood','#7c3421')+
        path('M12 44L24 30 35 40 24 53Z','pearl')+
        path('M1 61Q8 57 8 50Q10 38 21 45Q31 54 17 59Z','blue','#233e70')+line('M11 55Q12 47 16 48')
    object.lens = line('M39 39L57 57','#273966',12)+line('M39 38L57 56','#3d80db',8)+
        line('M43 40L57 54','#b3edff',2)+oval(25,25,23,23,'steel',edge)+oval(25,25,19,19,'aqua','#34598f')+
        oval(23,22,15,15,'#cafbffcc')+line('M12 23Q14 13 25 12','#fff',3)
    object.star = path('M32 2L41 22 62 24 47 39 51 60 32 50 13 60 17 39 2 24 23 22Z','gold','#ad5a01',2)+
        path('M32 7V33L8 26 25 25Z','#fffce0','none')+path('M32 33L48 55 45 38 57 26Z','tan','none')
    object.play = path('M11 5Q11 1 16 4L58 28Q64 32 58 36L16 60Q11 63 11 58Z','leaf','#135207',2.4) +
        path('M15 10L49 30 15 37Z','shine','none')
    object.arrow = path('M3 24H33V7L61 32 33 57V41H3Z','leaf','#1d5a16',2)+line('M7 28H37V16L54 31','#f5ffdf',2.4)
    object.bolt = path('M28 3H55L36 25H54L10 62 23 35H8Z','gold','#b95a04',2)+line('M15 31L31 7H47','#fff9c5',2.6)
    object.check = line('M7 33L24 52 57 10','#156024',14)+line('M7 32L24 51 57 9','#4dc42e',10)+line('M7 29L24 47 57 6','#ccff91',3)
    object.menu = box(4,5,56,54,5,'blue')+box(7,16,50,36,1,'paper')+box(10,8,6,5,1,'gold','none')+
        line('M23 24H47M23 33H42M23 42H47','#4973b3',3)+[24,33,42].map(y=>oval(15,y,3,3,'green')).join('')
    object.window = box(3,7,58,50,4,'blue')+box(6,17,52,37,1,'paper')+box(50,9,8,7,1,'red','white',.8)+
        path('M7 18H21V53H7Z','pearl','none')+line('M26 24H51M26 31H46M26 38H48','#77a0cb',2)
    object.gear = Array.from({length:8},(_,i)=>group(`rotate(${45*i} 32 32)`,box(26,2,12,22,2,'steel'))).join('') +
        oval(32,32,23,23,'pearl',edge)+oval(32,32,13,13,'rim')+oval(32,32,9,9,'blue',edge)
    object.clock = oval(32,32,29,29,'blue',edge)+oval(32,32,24,24,'paper',edge)+
        line('M32 14V32L45 37','#223d7a',4)+oval(32,32,3,3,'red')+glass
    object.mouse = box(13,3,38,58,18,'pearl')+line('M14 24H50M32 4V22','#576490',2)+box(29,8,6,13,3,'steel')
    object.keys = box(2,13,60,38,5,'pearl') + [20,27,34].map(y=>Array.from({length:8},(_,i)=>box(6+i*6.7,y,5,5,1,'steel','none')).join('')).join('')+box(17,41,30,5,1,'steel','none')
    object.speaker = path('M3 25H16L36 8V56L16 39H3Z','gold','#895a13',2)+line('M43 22Q53 32 43 42M51 13Q68 32 51 51','#214db2',4)
    object.bin = path('M9 13L55 13 49 56Q32 64 15 56Z','pearl')+oval(32,13,23,9,'rim',edge)+oval(32,13,19,6,'steel')+
        line('M23 43L32 29 41 43H23','#308b20',4)+line('M16 25L20 53','#ffffffbb',3)
    object.lock = path('M15 32V23A17 17 0 1 1 49 23V32','none','#344980',10)+
        path('M15 32V23A17 17 0 1 1 49 23V32','none','#dcecff',6)+box(8,25,48,35,6,'gold','#a4620b')+oval(32,40,5,5,'ink')+line('M32 41V50','#213554',4)
    object.power = box(5,5,54,54,10,'red','#862111',2)+oval(32,34,16,17,'none','white',5)+
        line('M32 12V33','#f95e32',10)+line('M32 12V33','white',5)
    object.music = path('M17 45V12L54 4V46H48V17L23 22V48Z','blue')+oval(14,49,10,8,'violet',edge)+oval(45,44,10,8,'violet',edge)
    object.signal = [0,1,2,3].map(i=>box(5+i*14,46-i*12,10,12+i*12,1,'leaf','#26612f')).join('')
    object.pin = path('M20 6H48L43 14V30L54 40H12L22 30V14Z','red','#a82d14')+path('M30 40H36L32 62Z','steel')+line('M26 13V28','#ffe1bc',3)
    object.back = oval(32,32,29,29,'green','#326a15')+path('M29 14L10 32 29 50V39H53V25H29Z','#fff','none')+glass
    object.next = use('back',0,0,64,180)
    object.calendar = box(5,8,54,51,3,'paper')+box(5,8,54,14,2,'red','#bc4127')+line('M16 4V13M48 4V13','#475e89',4) +
        [27,37,47].map(y=>[12,23,34,45].map(x=>box(x,y,7,6,0,x===12?'red':'steel','none')).join('')).join('')
    object.toolbox = box(18,6,28,17,6,'steel')+box(3,16,58,40,5,'red','#862111')+line('M4 32H60','#903312',3)+box(24,25,16,15,2,'pearl')
    object.cabinet = box(7,5,50,54,4,'steel')+[8,32].map(y=>box(9,y,46,23,2,'pearl')+box(23,y+4,18,6,0,'paper')+line(`M26 ${y+16}H38`,'#31446c',3)).join('')
    object.card = box(3,9,58,46,4,'gold','#a05f10')+box(8,15,48,34,2,'paper')+line('M13 23H49M13 32H49M13 40H40','#5e7fae',2.5)
    object.ball = oval(32,32,29,29,'ocean',edge)+glass
    object.button = oval(32,32,30,30,'rim',edge)+oval(32,32,26,26,'green',edge)+glass
    object.ring = group('rotate(-25 32 32)',oval(32,32,33,12,'none','#a95c00',5)+oval(32,31,33,12,'none','#ffdc43',3))
    object.box = path('M4 14L29 4 60 13 59 48 35 61 5 50Z','tan','#90531e')+path('M4 14L35 24V61L5 50Z','gold','#9b5818')+path('M4 14L29 4 60 13 35 24Z','paper','#9b5818')+path('M14 11L45 20V33L52 30V17L23 8Z','#d0882f','#9b5818',.8)
    object.violetBall = oval(32,32,29,29,'violet',edge)+glass
    function compose(...layers) {
        return layers.map(layer => Array.isArray(layer) ? use(...layer) : use(layer)).join('')
    }
    const families = {
        // Six columns always follow the app switcher.
        A: [
            compose(['palette',0,0,56],['brush',12,12,52,-7]),
            compose(['tower',25,0,45],['pc',0,10,54]),
            compose(['globe',0,0,46],['lcd',20,23,44]),
            compose(['globe',18,0,44],['router',0,13,55]),
            compose(['pad',-2,0,62,-6],['pen',19,15,46,-7]),
            compose(['menu',0,0,56],['play',27,25,38])
        ],
        B: [
            compose(['folder',1,0,59],['palette',15,16,47]),
            compose(['folder',0,0,58],['lcd',11,16,52]),
            compose(['folder',0,1,56],['globe',20,18,44]),
            compose(['folder',0,0,56],['plug',15,14,48,31]),
            compose(['sheet',4,0,48,12],['folder',-1,10,53],['pen',25,12,40]),
            compose(['folder',0,1,62],['star',21,20,41])
        ],
        C: [
            compose(['ball',0,0,57],['brush',14,10,52]),
            compose(['lcd',0,0,59,-5],['disc',29,29,35]),
            compose(['globe',2,2,58],['ring',1,7,60]),
            compose(['ball',0,1,56],['bolt',15,6,48,7]),
            compose(['violetBall',0,0,54],['sheet',17,15,46,7]),
            compose('button',['play',12,12,40])
        ],
        D: [
            compose(['book',0,0,60,-9],['palette',23,22,40]),
            compose(['cabinet',0,0,57],['drive',18,23,46]),
            compose(['cabinet',0,0,57],['globe',24,21,40]),
            compose(['cabinet',0,0,54],['signal',21,19,42]),
            compose(['book',-1,0,61,-7],['pen',22,11,43]),
            compose(['cabinet',1,0,58],['play',25,21,39])
        ],
        E: [
            compose(['window',0,0,60],['gear',26,24,38]),
            compose(['pc',0,0,60],['lens',23,22,42]),
            compose(['globe',0,0,54],['lens',23,23,42]),
            compose(['router',0,0,53],['lens',21,19,43]),
            compose(['pad',0,0,58],['lens',22,22,42]),
            compose(['menu',0,0,58],['lens',22,22,42])
        ],
        F: [
            compose(['gear',0,0,55],['bolt',18,10,48]),
            compose(['laptop',0,1,60],['bolt',27,4,38]),
            compose(['globe',0,0,56],['arrow',21,24,43,-28]),
            compose(['plug',0,1,57,16],['bolt',21,15,45]),
            compose(['sheet',0,0,58,-10],['arrow',18,22,46]),
            compose(['button',0,0,57],['bolt',12,4,51])
        ],
        G: [
            compose(['photo',0,0,46,-11],['window',19,14,45,7],['brush',27,25,38]),
            compose(['lcd',0,0,44],['laptop',18,20,46]),
            compose(['lcd',0,0,42],['lcd',23,19,41],['globe',1,30,30]),
            compose(['plug',-3,0,44,-28],['plug',21,15,45,35]),
            compose(['book',0,0,54,-12],['pad',17,12,47,9]),
            compose(['menu',0,1,45,-7],['menu',17,15,47,8],['star',32,30,32])
        ],
        H: [
            compose(['toolbox',0,6,59],['brush',20,0,46,-24]),
            compose(['box',0,0,56],['lcd',20,20,44]),
            compose(['box',0,1,56],['globe',22,19,42]),
            compose(['box',0,2,53],['router',16,18,48]),
            compose(['box',0,5,55],['pen',17,-1,48,-20]),
            compose(['toolbox',0,0,60],['play',23,20,42])
        ],
        I: [
            compose(['phone',-8,0,63,-10],['gear',25,23,39]),
            compose(['laptop',0,3,62,-5],['star',33,30,31]),
            compose(['globe',0,0,51],['phone',19,10,53,10]),
            compose(['phone',-8,0,62,-9],['signal',22,20,41]),
            compose(['card',-1,0,59,-10],['pin',23,9,43,27]),
            compose(['phone',-7,0,61,-8],['play',19,16,45])
        ],
        J: [
            compose(['photo',0,0,58,5],['brush',15,13,50]),
            compose(['lcd',0,0,61],['photo',20,21,44,8]),
            compose(['globe',7,2,49],['pc',-1,26,36],['phone',31,23,38,8]),
            compose(['globe',1,1,50],['signal',18,15,45]),
            compose(['photo',0,0,49,-8],['card',12,17,49,9],['pin',31,4,35,30]),
            compose(['photo',0,0,59],['button',25,24,39],['play',33,32,23])
        ]
    }
    const apps = ['theme','files','network','proxy','shelf','start']
    for (const [key, family] of Object.entries(families)) {
        apps.forEach((app,i)=>object[key + '-' + app]=family[i])
    }
    object.documents = compose(['sheet',13,-2,48],['folder',0,10,55],['sheet',25,23,39,6])
    object.pictures = compose(['folder',0,0,58],['photo',18,18,45,9])
    object.download = compose(['folder',0,0,58],['arrow',18,12,47,90])
    object.audio = compose(['folder',0,0,59],['music',23,14,41])
    object.video = compose(['folder',0,0,57],['play',19,15,45])
    object.home = compose(['folder',0,0,61],['star',23,18,39])
    object.widgets = compose(['window',0,0,58],['clock',25,25,39])
    object.touch = compose(['mouse',-7,2,60],['arrow',22,12,42,-46])
    object.tasks = compose(['pad',0,0,61],['check',22,17,42])
    object.apps = compose(['window',0,1,55],['box',28,28,35])
    object.remote = compose(['drive',0,-2,56],['globe',25,27,37])
    object.thumb = compose(['drive',0,2,58],['plug',29,22,34])
    object.edit = compose(['sheet',0,0,61],['pen',16,15,48])
    object.copy = compose(['sheet',-3,0,50],['sheet',16,14,50])
    object.help = object.ball + path('M23 22C23 10 45 10 43 22C42 30 32 29 32 39M32 49H32.1','none','#fff',6)
    object.close = line('M12 12L52 52M52 12L12 52','#a1300e',12)+line('M12 10L52 50M52 10L12 50','#ff5d24',8)
    object.ok = object.button + line('M17 33L27 43 47 19','#fff',6)
    const masters = Object.entries(object).map(([name,body]) =>
        `<symbol id="ico-${name}" viewBox="0 0 64 64" stroke-linecap="round" stroke-linejoin="round">${body}</symbol>`).join('')
    document.querySelector('#symbols').innerHTML = `<svg xmlns="http://www.w3.org/2000/svg"><defs>${Object.entries(paints).map(gradient).join('')}${masters}</defs></svg>`
    return {apps, keys:Object.keys(families)}
})()
function icon(name, size=20, style=state.variant) {
    if (name==='omarchy') return `<img class="icon" width="${size}" height="${size}" src="../../alextjy.luna/art/omarchy.png" alt="">`
    const id = iconLibrary.apps.includes(name) ? style + '-' + name : name
    return `<svg class="icon" width="${size}" height="${size}" aria-hidden="true"><use href="#ico-${id}"/></svg>`
}
