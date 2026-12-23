// Original Luna studies on a 64-unit grid. Large shapes carry the meaning at 16 px.
const iconLibrary = (() => {
    const apps = ['theme','files','network','proxy','shelf','start']
    const colors = {
        blue:   ['#5fc9ff','#1876ee','#1051c9'],
        cyan:   ['#98f8ff','#13bfed','#0078d2'],
        green:  ['#b5ef6c','#5dc831','#22973b'],
        teal:   ['#81f3dc','#00c3ad','#038394'],
        amber:  ['#fff197','#ffbf31','#ed8214'],
        coral:  ['#ffb491','#ff6648','#d7352b'],
        violet: ['#c0b7ff','#8866f6','#5131be'],
        paper:  ['#ffffff','#f6faff','#d6e5f9'],
        steel:  ['#dfedff','#a5bfdf','#6285b7'],
        navy:   ['#497aba','#274e89','#143674']
    }
    const ink='#173f77'
    const white='#ffffff'
    const clear='none'
    const starShape='M32 3L41 21 61 24 46 38 50 58 32 49 14 58 18 38 3 24 23 21Z'
    const paint=name=>name in colors?`url(#luna-${name})`:name
    function path(d,fill,stroke=clear,width=2.5) {
        return `<path d="${d}" fill="${paint(fill)}" stroke="${paint(stroke)}" stroke-width="${width}"/>`
    }
    const line=(d,color=white,width=4)=>path(d,clear,color,width)
    function rect(x,y,w,h,r,fill,stroke=clear,width=2.5) {
        return `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${paint(fill)}" stroke="${paint(stroke)}" stroke-width="${width}"/>`
    }
    function dot(x,y,r,fill,stroke=clear,width=2.5) {
        return `<circle cx="${x}" cy="${y}" r="${r}" fill="${paint(fill)}" stroke="${paint(stroke)}" stroke-width="${width}"/>`
    }
    const group=(attrs,body)=>`<g ${attrs}>${body}</g>`
    const turn=(angle,body,x=32,y=32)=>group(`transform="rotate(${angle} ${x} ${y})"`,body)
    const inset=(body,x,y,size)=>group(`transform="translate(${x} ${y}) scale(${size/64})"`,body)
    const tint=(opacity,body)=>group(`opacity="${opacity}"`,body)
    function material(family) {
        // Each palette has its own local paint servers, also used in side-by-side views.
        return Object.entries(colors).map(([color,tones])=>{
            const [light,mid,dark]=tones
            let stops=tones
            if(family==='B3B') stops=[mid,mid,dark]
            if(family==='B3D') stops=[light,light,mid]
            if(family==='B3E') stops=[mid,mid]
            const ramp=stops.map((value,i)=>`<stop offset="${i/(stops.length-1)}" stop-color="${value}"/>`).join('')
            return `<linearGradient id="${family}-${color}" x1="0" y1="0" x2="0.24" y2="1">${ramp}</linearGradient>`
        }).join('')
    }

    // The same landscape, folded page and pencil recur in the Start menu and file views.
    function objects(family) {
        const outline=family==='B3D'
        const edge=outline?ink:clear
        const rim=outline?ink:'#6789b7'
        const glint=family==='B3A'||family==='B3C'
        const o={}
        o.sheet=path('M11 9Q11 4 17 4H39L53 18V55Q53 60 48 60H16Q11 60 11 55Z','paper',rim)+
            path('M39 4V15Q39 19 43 19H53Z','cyan',edge)+line('M20 30H43M20 39H43M20 48H34','#628bc0',3.5)
        o.folder=path('M4 49V15Q4 9 10 9H25L31 15H54Q60 15 60 21V49Z','#e68a15',edge)+
            rect(8,18,48,25,4,'paper',edge)+
            path('M3 27Q3 23 8 23H56Q61 23 61 27L58 51Q57 56 52 56H12Q7 56 6 51Z','amber',edge)+
            (glint?line('M7 27H56','#fff6c4',2):'')
        o.photo=rect(4,9,56,46,6,'blue',edge)+dot(43,23,7,'amber')+
            path('M5 43L22 26Q24 24 27 27L42 41 50 34 59 42V50Q59 54 54 54H10Q5 54 5 50Z','green',edge)+
            (outline?'':rect(4,9,56,46,6,clear,'#326096',1.4))
        o.lcd=rect(26,41,12,14,2,'steel',edge)+rect(16,53,32,5,2.5,'navy',edge)+
            rect(3,6,58,42,6,'navy',edge)+rect(7,10,50,32,3,'blue')+
            path('M7 39Q19 26 37 31T57 32V40Q57 42 54 42H10Q7 42 7 39Z','green')+
            (glint?line('M11 15H34','#a3ecff',2):'')
        o.laptop=rect(8,9,48,38,5,'navy',edge)+rect(12,13,40,29,2,'blue')+
            path('M8 46H56L62 52Q62 56 56 56H8Q2 56 2 52Z','steel',edge)+line('M26 50H38',white,2)
        o.tower=rect(14,3,36,58,6,'navy',edge)+rect(19,9,26,8,2,'steel')+
            line('M21 24H43','#7194ce',3)+dot(32,46,5,'green')
        o.phone=rect(14,2,36,60,8,'navy',edge)+rect(18,7,28,49,5,'cyan')+
            path('M18 41L46 20V51Q46 56 41 56H23Q18 56 18 51Z','blue')+line('M28 8H36',ink,3)
        o.drive=path('M4 39L12 15Q13 10 18 10H46Q51 10 52 15L60 39Z','steel',edge)+
            rect(4,33,56,21,5,'navy',edge)+line('M13 43H31','#a6ccff',4)+dot(49,43,3.5,'green')
        o.globe=dot(32,32,28,'blue',edge)+path('M10 21Q17 10 31 8L27 17 21 20 21 27 30 31 36 39 26 53 22 38 12 33Z M36 7Q53 10 58 30L52 28 48 21 39 20 36 16Z M48 28L58 34Q55 45 46 50L42 40 39 37Z','green')+
            (glint?line('M15 17Q20 11 28 10','#edfffb',2.6):'')
        o.plug=path('M14 34V9H23V4H41V9H50V35L40 44H24Z','cyan',edge)+
            rect(12,27,40,12,3,'blue',edge)+line('M23 13V21M32 13V21M41 13V21','#fff0a5',4)+
            line('M32 44V50Q32 57 23 57H15',ink,6)
        o.router=rect(3,36,58,20,6,'blue',edge)+line('M12 46H17M25 46H30','#d7ff62',4)+dot(50,46,4,white)+
            line('M13 16Q32 0 51 16M21 24Q32 15 43 24',outline?ink:'#007ccf',5)+dot(32,30,3,'green',edge)
        o.pen=turn(40,rect(24,2,16,45,4,'amber',edge)+rect(24,3,16,10,3,'coral',edge)+
            path('M24 46H40L32 62Z','#ffd59b',edge)+path('M28 54H36L32 62Z',ink)+line('M28 17V42',white,2))
        o.pad=rect(10,6,44,54,6,'amber',edge)+rect(14,11,36,44,3,'paper',edge)+rect(21,3,22,13,4,'navy',edge)+
            line('M21 26H42M21 35H39M21 44H34','#7ca2ce',3)
        o.book=rect(8,5,48,55,6,'blue',edge)+rect(12,48,43,9,3,'paper',edge)+
            line('M17 8V45','#90dcff',3)+rect(24,16,24,12,2,'paper',edge)
        o.menu=rect(4,7,56,50,7,'blue',edge)+rect(8,19,48,33,3,'paper',edge)+
            line('M17 28H45M17 36H39M17 44H32','#6087b9',3)
        o.window=rect(4,8,56,48,6,'blue',edge)+rect(9,21,46,30,3,'paper',edge)+dot(50,14,3,'coral',edge)
        o.lens=line('M39 40L56 57',ink,9)+dot(25,25,18,'cyan',ink,4)+line('M15 23Q17 16 24 15',white,4)
        o.star=path(starShape,'amber',outline?ink:'#d68500',2.5)
        o.play=path('M13 10Q13 4 19 7L56 28Q62 32 56 36L19 57Q13 60 13 54Z','green',edge)
        o.arrow=path('M4 24H33V8L60 32 33 56V40H4Z','green',edge)
        o.check=line('M9 32L25 48 55 14',outline?ink:'#269838',9)
        o.back=dot(32,32,28,'green',edge)+line('M29 18L15 32 29 46M16 32H48',white,6)
        o.next=turn(180,o.back)
        o.refresh=line('M53 24A22 22 0 1 0 51 44',ink,6)+path('M33 28L58 29 57 4Z','blue',edge)
        o.gear=Array.from({length:8},(_,i)=>turn(45*i,rect(26,3,12,15,2,'navy'))).join('')+
            dot(32,32,22,'steel',ink,3)+dot(32,32,9,'paper',ink,3)
        o.clock=dot(32,32,27,'paper',ink,4)+line('M32 14V32L44 40',ink,5)+dot(32,32,4,'coral')
        o.mouse=rect(13,3,38,58,18,'paper',rim)+line('M14 28H50M32 4V22',rim,3)+rect(28,11,8,14,4,'blue')
        o.keys=rect(2,13,60,38,5,'navy',edge)+[20,29].map(y=>[9,19,29,39,49].map(x=>rect(x,y,6,6,1,'paper')).join('')).join('')+rect(18,40,28,5,2,'paper')
        o.speaker=path('M4 24H17L34 9V55L17 40H4Z','amber',edge)+line('M43 22Q51 32 43 42M51 14Q66 32 51 50',ink,4)
        o.bin=path('M10 17H54L49 54Q48 59 42 59H22Q16 59 15 54Z','paper',rim)+rect(6,12,52,8,3,'steel',edge)+
            rect(23,5,18,7,3,'navy',edge)+line('M26 28L27 48M38 28L37 48','#5c87b6',4)
        o.lock=path('M17 30V21A15 15 0 1 1 47 21V30',clear,ink,6)+rect(8,24,48,35,7,'amber',edge)+line('M32 38V47',ink,6)
        o.power=rect(5,5,54,54,13,'coral',edge)+line('M21 21A17 17 0 1 0 43 21M32 14V32',white,6)
        o.music=path('M17 44V13L53 5V46H46V21L24 26V48Z','blue',edge)+dot(15,48,10,'blue',edge)+dot(44,44,10,'blue',edge)
        o.signal=[0,1,2,3].map(i=>rect(5+i*14,44-i*13,10,13+i*13,3,'green',edge)).join('')
        o.pin=path('M20 6H44L41 15V30L52 41H12L23 30V15Z','coral',edge)+line('M32 42V59',ink,4)
        o.calendar=rect(6,9,52,49,6,'paper',rim)+rect(6,9,52,14,4,'coral',edge)+line('M18 5V14M46 5V14',ink,5)+
            rect(16,30,12,10,2,'blue')+line('M36 34H47M17 47H47','#6d95bd',3)
        o.toolbox=rect(20,8,24,18,5,clear,ink,5)+rect(4,18,56,37,6,'coral',edge)+line('M6 34H58',ink,3)+rect(26,29,12,11,2,'amber',edge)
        o.card=rect(4,10,56,44,6,'paper',rim)+dot(21,27,7,'blue')+path('M10 45Q12 30 21 34Q30 30 32 45Z','blue')+line('M38 25H50M38 35H48',rim,3)
        o.box=path('M5 15L32 4 59 15V48L32 60 5 48Z','amber',edge)+path('M32 26L59 15V48L32 60Z','#ee9019',edge)+
            path('M5 15L32 4 59 15 32 26Z','#ffdc83',edge)+path('M16 11L24 7 50 18V31L42 35V22Z','#fff4ce')
        o.shield=path('M32 3Q44 10 58 10V27Q56 49 32 61Q8 49 6 27V10Q20 10 32 3Z','green',edge)+line('M19 30L29 40L45 22',white,6)
        o.widgets=rect(4,4,26,31,5,'blue',edge)+rect(34,4,26,20,5,'amber',edge)+rect(4,39,26,21,5,'teal',edge)+rect(34,28,26,32,5,'green',edge)
        o.touch=inset(o.mouse,0,1,56)+inset(turn(-43,o.arrow),24,11,41)
        o.tasks=o.pad+inset(o.check,22,15,43)
        o.apps=o.widgets
        o.edit=inset(o.sheet,-2,0,60)+inset(o.pen,18,12,48)
        o.copy=rect(6,5,36,43,6,'blue',edge)+rect(21,19,37,40,5,'paper',rim)+line('M30 32H48M30 41H44','#6c92bd',3)
        o.help=dot(32,32,28,'blue',edge)+line('M21 23C21 10 43 10 43 23C43 31 32 30 32 38M32 48V49',white,6)
        o.close=line('M12 12L52 52M52 12L12 52','#da4524',9)
        o.ok=dot(32,32,28,'green',edge)+line('M17 32L27 43 47 20',white,6)
        o.palette=path('M34 5C17 5 4 16 4 33S21 61 37 58Q47 57 42 45Q38 36 51 34Q63 32 58 20Q52 5 34 5Z','#ffe5ac',outline?ink:'#ac631d')+
            dot(17,34,6,'blue')+dot(25,19,6,'coral')+dot(43,18,6,'green')+dot(32,44,5,'#a1652d')
        if(family==='B3B') paperDetails(o)
        if(family==='B3C') glassDetails(o)
        if(family==='B3E') flatDetails(o)
        o.pc=o.lcd
        o.remote=inset(o.drive,0,0,56)+inset(o.globe,28,28,36)
        o.thumb=inset(o.drive,0,0,56)+inset(o.plug,28,24,36)
        makePlaces(o,family,edge)
        return o
    }

    function paperDetails(o) {
        const crease=path('M4 8H57L4 35Z','#ffffff35')
        o.lcd=rect(25,43,14,10,2,'steel')+path('M19 51H45L51 57H13Z',ink)+
            path('M3 6H61V46H3Z',ink)+path('M7 10H57V39H7Z','blue')+path('M7 38L33 18 56 39H7Z','green')+inset(crease,4,4,57)
        o.laptop=rect(7,8,50,36,3,ink)+rect(11,12,42,28,1,'blue')+path('M11 12H53L11 34Z','#67c8ff')+
            path('M7 44H57L63 55H1Z','steel')+path('M1 55H63L58 59H6Z',ink)+rect(25,47,14,5,1,'paper')
        o.phone=turn(-9,rect(15,3,34,58,5,ink)+rect(18,7,28,46,2,'blue')+path('M18 7H46L18 46Z','#5fe3ff')+dot(32,57,2,white))
        o.router=path('M4 27L35 15 60 25 30 40Z','#ffd254')+path('M4 27L30 36V54L4 45Z','amber')+
            path('M30 36L60 25V43L30 54Z','#df7c0c')+line('M12 28V9M51 25V6',ink,4)+line('M37 42L47 38',white,3)
        o.drive=path('M15 8H50L60 36H4Z','#bbd3ea')+path('M15 8H50L4 36Z','#dfecfc')+
            rect(4,35,56,19,3,'navy')+line('M12 44H30',white,3)+dot(49,44,4,'amber')
        o.photo=turn(-8,rect(6,6,52,53,3,'paper','#7192be',1.6)+rect(10,10,44,38,1,'cyan')+dot(41,20,5,'amber')+
            path('M10 34L22 22 39 38 46 32 54 39V48H10Z','green'))
        o.copy=turn(-12,rect(9,5,33,44,2,'blue'))+turn(7,inset(o.sheet,8,7,57))
        o.edit=turn(6,rect(6,9,45,48,3,'amber')+line('M13 19H32M13 27H25','#9a5405',3))+
            inset(o.pen.replaceAll('luna-amber','luna-blue'),13,9,51)
        o.star=path('M32 3L41 21 62 24 47 39 50 57 32 49 14 57 17 39 2 24 23 21Z','amber')+
            path('M32 3V33L62 24 47 39 50 57 32 33 14 57 17 39 2 24 32 33Z','#ef8414')
        o.lens=line('M38 38L56 56','#df7c0c',12)+dot(25,25,21,'blue')+dot(25,25,15,'paper')+
            path('M10 25A15 15 0 0 1 40 25Z','#9eddff')
        o.gear=o.gear.replaceAll('luna-steel','luna-amber')
        o.bin=path('M11 15H54L48 58H17Z','steel')+path('M11 15H54L17 58Z','paper')+
            rect(7,9,51,9,1,'navy')+rect(24,4,17,7,2,'navy')
    }
    function glassDetails(o) {
        const screen=rect(8,12,48,31,5,'cyan')+path('M8 32Q20 22 36 30T56 23V39Q56 43 52 43H12Q8 43 8 39Z','#147bddd6')
        o.lcd=rect(23,39,18,16,4,'steel')+rect(14,53,36,5,3,'navy')+rect(3,6,58,42,9,'blue')+screen+line('M14 16H35',white,2)
        o.laptop=rect(6,7,52,40,6,'navy')+screen+path('M6 44H58L63 51Q62 56 57 56H7Q2 56 1 51Z','cyan')+line('M25 49H39',white,3)
        o.phone=rect(14,2,36,60,10,'blue')+rect(17,5,30,54,8,'cyan')+
            path('M17 34Q33 42 47 13V51Q47 59 39 59H25Q17 59 17 51Z','#1876eeb0')+line('M28 9H36M28 55H36',white,3)
        o.router=line('M7 21Q32 -1 57 21M15 30Q32 15 49 30M23 39Q32 31 41 39','blue',6)+dot(32,51,7,'green')
        o.drive=rect(8,13,48,42,9,'blue')+tint(.85,rect(5,7,54,39,8,'cyan'))+rect(5,34,54,21,8,'navy')+
            line('M13 15H32',white,2)+line('M14 44H27','#b7eaff',4)+dot(48,44,3,'green')
        o.photo=rect(3,7,58,50,10,'cyan')+dot(42,21,8,'amber')+
            path('M3 38Q16 16 31 35T61 32V47Q61 57 51 57H13Q3 57 3 47Z','teal')+
            path('M6 52Q33 48 61 28V47Q61 57 51 57H13Z','#006dcc99')+line('M12 13H29','#bafaff',2)
        o.copy=rect(6,6,37,39,8,'blue')+tint(.8,rect(21,20,37,39,8,'cyan'))+line('M28 27H49M28 37H42',white,3)
        o.edit=rect(5,9,45,47,9,'cyan')+line('M14 19H33M14 28H26',white,3)+inset(o.pen,14,9,51)
        o.lens=line('M35 36L55 56','#1951a3',10)+tint(.8,dot(26,26,21,'cyan','#2078dc',3))+line('M14 23Q16 14 27 13',white,3.5)
        o.star=dot(32,32,29,'amber')+inset(path(starShape,white),10,10,44)
        o.gear=o.gear.replaceAll('luna-navy','luna-blue').replaceAll('luna-steel','luna-cyan')
        o.bin=path('M10 17H54L49 53Q48 59 41 59H23Q16 59 15 53Z','cyan')+
            rect(6,11,52,10,5,'blue')+rect(22,4,20,8,4,'navy')+line('M22 28L24 48','#bafaff',3)
    }
    function flatDetails(o) {
        o.lcd=path('M26 40H38L43 57H21Z',ink)+rect(3,7,58,41,7,'blue')+
            path('M3 34L61 14V41Q61 48 54 48H10Q3 48 3 41Z','#0658c5')+
            path('M3 34Q27 20 52 48H10Q3 48 3 41Z','green')+rect(15,54,34,5,2,ink)
        o.laptop=rect(8,8,48,37,4,'blue')+path('M8 41L56 12V45H8Z','#124db4')+
            path('M8 45H56L63 54H1Z','steel')+line('M4 55H60',ink,3)
        o.phone=rect(15,2,34,60,8,'blue')+path('M15 9Q15 2 23 2H41Q49 2 49 10V17L15 38Z','#49c9ff')+line('M27 54H37',white,3)
        o.router=path('M2 19Q32 -6 62 19L32 56Z','blue')+path('M2 19Q32 -6 62 19L54 29Q32 11 10 29Z','#70c7ff')+
            path('M19 40Q32 29 45 40L32 56Z','green')
        o.drive=path('M11 11H53L62 39H2Z','blue')+path('M11 11H53L2 39Z','#66c3ff')+
            rect(2,36,60,19,4,'navy')+line('M12 45H32',white,3)+dot(51,45,3,'green')
        o.photo=rect(4,6,56,52,9,'blue')+dot(44,21,8,'amber')+path('M4 39L22 22 58 56 54 58H12Q4 58 4 50Z','green')+
            path('M16 58L45 32 60 46V51Q60 58 52 58Z','#139b57')
        o.copy=rect(5,5,38,41,6,'cyan')+rect(20,19,39,40,6,'blue')+path('M20 25Q20 19 26 19H43V40Q43 46 37 46H20Z','#1256bf')
        o.edit=o.pen
        o.star=path(starShape,'amber')+path('M32 3L41 21 61 24 32 33Z','#fff08a')+path('M32 33L50 58 32 49 14 58Z','#ee8814')
        o.lens=line('M38 38L56 56',ink,10)+dot(25,25,18,clear,'blue',8)
        o.gear=line('M8 18H56M8 46H56',ink,6)+dot(21,18,10,'blue')+dot(42,46,10,'green')
        o.bin=path('M10 19H54L48 58H16Z','steel')+path('M16 58L54 19 48 58Z','#577fa9')+rect(6,8,52,8,2,ink)+rect(22,3,20,6,2,ink)
    }

    function makePlaces(o,family,edge) {
        const badges={documents:o.sheet, pictures:o.photo, download:turn(90,o.arrow), audio:o.music, video:o.play}
        const folderFill={B3C:'cyan',B3D:'paper'}[family]||'amber'
        const folder=o.folder.replace('luna-amber','luna-'+folderFill)
        for(const [name,art] of Object.entries(badges)) {
            if(family==='B3B') {
                o[name]=turn(-8,rect(11,8,44,41,3,'paper','#729cc7',2))+
                    path('M3 20H22L29 27H61L57 56H7Z','amber')+path('M30 27H61L57 56H13Z','#ed8912')+
                    inset(art,20,14,44)
            } else if(family==='B3C') {
                o[name]=tint(.86,inset(folder,1,-2,59))+inset(art,15,15,46)
            } else if(family==='B3E') {
                o[name]=art
            } else {
                o[name]=inset(folder,0,0,57)+inset(art,18,16,46)
            }
        }
        const cities={
            tokyo:['blue',line('M21 47L32 12 43 47M23 37H41M26 27H38',white,3.5)],
            hk:['violet',path('M15 47V28L28 17V47M32 47V10L45 22V47M49 47V30H54V47Z',white)],
            osaka:['teal',path('M14 44L21 34H43L50 44Z M17 31L25 21H39L47 31Z M23 18L32 10 41 18Z',white)],
            sg:['cyan',line('M18 42L21 22M31 42L33 22M45 42L44 22M12 19Q32 23 52 16',white,5)],
            sea:['blue',line('M25 46L32 27 39 46M32 26V10M19 21H45M24 26H40',white,3.5)],
            de:['green',path('M15 44V27H23V44M27 44V18L35 10V44M39 44V23H47V44Z',white)]
        }
        for(const [city,[tone,landmark]] of Object.entries(cities)) {
            o[city]=dot(32,32,28,tone,edge)+landmark+line('M14 46H50',white,3)
        }
    }

    // Soft painted edges, a single specular rim and landscape on the monitor.
    function enamel(o,small) {
        const brush=path('M32 45L52 14Q58 6 62 15L40 49Z','blue',ink,1.5)+
            path('M30 44Q14 44 14 59Q33 63 37 49Z','navy')+line('M32 42L40 48','#d3e3ff',5)
        const monitor=rect(26,41,12,14,1,'steel')+rect(15,52,34,6,3,'navy')+
            rect(3,6,58,42,7,'paper',ink,2)+rect(7,10,50,31,4,'blue')+
            path('M7 35Q20 24 36 29T57 29V38Q57 41 54 41H10Q7 41 7 38Z','green')+
            (small?'':line('M13 18H23M31 22H35','#d6f4ff',3)+dot(51,44,1.8,'#208343'))
        const note=rect(8,6,44,54,6,'amber','#c46d13',1.7)+rect(14,10,34,44,3,'paper')+
            line('M8 18H16M8 30H16M8 42H16',ink,4)+line('M23 21H40M23 29H34','#769cd0',3)
        const start=dot(32,32,29,'green','#21862c',1.7)+line('M13 16Q28 1 47 12','#dcffac',2.5)+
            path('M24 16Q22 15 22 19V45Q22 49 26 47L48 34Q51 32 48 30Z',white)
        return {
            theme:small?o.palette:inset(o.palette,0,0,58)+brush,
            files:monitor, network:o.globe, proxy:o.router,
            shelf:note+(small?'':turn(-10,inset(o.pen,20,14,46))), start
        }
    }
    // Warm matte paper. Folds and offset edges give silhouettes depth.
    function paper(o,small) {
        const fan=color=>path('M8 49V8Q8 4 12 4H24Q28 4 28 8V49A10 10 0 0 1 8 49Z',color,white,1.7)+
            (small?'':line('M12 10H24M9 26H27',white,2.5))
        const swatches=inset(turn(82,fan('blue'),18,49)+turn(41,fan('amber'),18,49)+fan('coral')+dot(18,49,4,white),-3,1,64)
        const folder=path('M3 50V13Q3 9 7 9H24L30 15H53Q57 15 57 19V49Z','#e98c14')+
            turn(-7,rect(9,14,47,31,4,'paper','#6996be',1.6)+rect(12,17,41,20,2,'blue'))+
            path('M3 55L8 26H61L56 55Z','amber')+path('M3 55L61 26 56 55Z','#ed9215')+
            (small?'':line('M15 34H29',white,3))
        const map=path('M3 16L22 8 42 16 61 8V48L42 56 22 48 3 56Z','#52c7ee')+
            path('M22 8L42 16V56L22 48Z','#117deb')+path('M3 23L22 12V37L3 46Z','#79cb32')+
            path('M42 39L61 28V48L42 56Z','#39b56f')+
            path('M40 42Q25 25 25 17A15 15 0 0 1 55 17Q55 25 40 42Z','coral',white,2)+dot(40,17,6,white)
        const plug=turn(26,inset(o.plug,0,1,63))+path('M16 29L29 35 21 51Z','amber')
        const memo=turn(-10,rect(7,9,44,48,3,'blue'))+turn(7,rect(13,7,42,48,3,'coral'))+
            path('M10 9H56V42L40 58H10Z','#ffda56')+path('M40 58V42H56Z','#ed8b15')+
            line('M19 22H46M19 31H36','#a75b07',3.5)
        const flag=path('M7 8L59 32 7 56 18 32Z','#73ca30')+path('M18 32L59 32 7 56Z','#1c9637')+
            path('M7 8L18 32H33Z','#a0e054')
        return {theme:swatches,files:folder,network:map,proxy:plug,shelf:memo,start:flag}
    }
    // Transparent overlaps with one polished edge, leaving the center clear.
    function glass(o,small) {
        const lens=(x,y,color)=>tint(.83,dot(x,y,17,color))+line(`M${x-11} ${y-8}q4 -5 11 -5`,'#ffffffcc',2)
        const lenses=lens(32,20,'coral')+lens(20,42,'blue')+lens(44,42,'green')
        const monitor=rect(26,37,12,19,3,'blue')+rect(15,53,34,6,3,'navy')+
            rect(4,6,56,41,8,'blue')+tint(.8,rect(9,10,46,31,5,'cyan'))+
            path('M5 35Q14 22 33 26T59 17V39Q59 46 52 46H12Q5 46 5 39Z','#0075d890')+
            (small?'':line('M12 13H40','#d3fdff',2))
        const links=line('M32 13L13 48H51Z','#2075c3',6)+
            dot(32,15,12,'blue')+dot(14,47,12,'teal')+dot(50,47,12,'green')+
            (small?'':line('M26 11L29 9M8 43L11 41M44 43L47 41','#ffffffb8',3))
        const bolt=dot(32,32,27,'cyan','#108add',2)+path('M36 3L13 36H29L24 61 53 24H37L44 3Z','amber','#ffffffde',2.4)
        const tray=rect(4,14,56,42,8,'blue')+turn(-8,rect(9,7,43,36,5,'paper','#67afe6',1.5))+
            turn(5,rect(15,10,41,35,5,'paper'))+line('M22 19H48M21 27H40','#68a2e1',3)+
            tint(.9,path('M3 27H20L26 35H38L44 27H61V50Q61 58 53 58H11Q3 58 3 50Z','cyan'))+
            (small?'':line('M21 44H43','#e2fbff',3))
        const start=tint(.95,dot(27,34,25,'blue'))+tint(.9,path('M21 10Q21 1 30 6L59 26Q65 30 59 35L30 54Q21 60 21 51Z','green'))+
            line('M26 15V44','#ffffffbd',3)
        return {theme:lenses,files:monitor,network:links,proxy:bolt,shelf:tray,start}
    }
    // One navy keyline around each body, pale fills and a warm point of focus.
    function outlined(o,small) {
        const sliders=rect(5,7,54,50,8,'paper',ink,3)+line('M14 22H50M14 42H50',ink,3.5)+
            dot(24,22,7,'amber',ink,3)+dot(41,42,7,'cyan',ink,3)
        const monitor=rect(25,39,14,15,1,'steel',ink,3)+line('M16 56H48',ink,4)+
            rect(4,6,56,41,7,'paper',ink,3)+rect(10,12,44,28,4,'blue',ink,2.5)+line('M16 24L22 18M21 30L32 19',white,3)
        const grid=dot(30,30,25,'cyan',ink,3)+line('M6 30H54M30 5Q8 30 30 55M30 5Q52 30 30 55',ink,3)+
            (small?'':dot(49,45,10,'amber',ink,3))
        const start=rect(5,5,23,23,5,'cyan',ink,3)+rect(36,5,23,23,5,'amber',ink,3)+
            rect(5,36,23,23,5,'paper',ink,3)+path('M37 34L60 47 37 60Z','green',ink,3)
        return {theme:sliders,files:monitor,network:grid,proxy:o.plug,shelf:o.pad+inset(o.check,14,13,44),start}
    }
    // Broad planes and folded shadows, with no enclosing tile.
    function cutout(o,small) {
        const petal=path('M31 31H23Q5 31 5 13V5H13Q31 5 31 23Z','coral')
        const petals=petal+turn(90,petal.replace('luna-coral','luna-amber'))+
            turn(180,petal.replace('luna-coral','luna-green'))+turn(270,petal.replace('luna-coral','luna-blue'))
        const orbit=dot(32,32,27,'blue')+path('M6 34L13 22 26 17 29 6 42 8 39 19 19 36 15 49Z','#79d443')+
            path('M32 34L50 27 57 41 46 54 34 59 39 45Z','#3dc277')+
            turn(-24,path('M3 22C-6 55 70 55 61 22C76 64 -12 64 3 22Z',white)+line('M4 24C-5 49 69 49 60 24','#043f9e',4))
        const arrows=path('M17 3L1 25H11V50H24V25H34Z','blue')+
            path('M47 61L30 39H40V14H53V39H63Z','green')+
            path('M11 25H24L11 40Z','#0755cd')+path('M53 39H40L53 24Z','#259735')
        const notes=path('M5 15L39 4 57 38 16 52Z','amber')+path('M16 17L56 10 57 49 16 54Z','teal')+
            path('M4 24H24L31 31H60V53Q60 59 54 59H10Q4 59 4 53Z','blue')+path('M4 24L31 31 4 50Z','#1055be')+
            (small?'':line('M25 43H40',white,4))
        const start=path('M6 6L35 32 6 58Z','blue')+path('M29 4L60 32 29 60Z','green')+path('M29 4L60 32 29 35Z','#92df42')
        return {theme:petals,files:o.lcd,network:orbit,proxy:arrows,shelf:notes,start}
    }
    const styles={B3A:enamel,B3B:paper,B3C:glass,B3D:outlined,B3E:cutout}
    const keys=Object.keys(styles)
    function symbols(key) {
        const common=objects(key)
        const draw=styles[key]
        const large=draw(common,false)
        const compact=draw(common,true)
        const symbol=(name,art)=>`<symbol id="ico-${key}-${name}" viewBox="0 0 64 64" stroke-linecap="round" stroke-linejoin="round">${art.replaceAll('url(#luna-',`url(#${key}-`)}</symbol>`
        return material(key)+Object.entries({...common,...large}).map(([name,art])=>symbol(name,art)).join('')+
            apps.map(name=>symbol(name+'-small',compact[name])).join('')
    }
    document.querySelector('#symbols').innerHTML=`<svg xmlns="http://www.w3.org/2000/svg"><defs>${keys.map(symbols).join('')}</defs></svg>`
    return {apps,keys}
})()
function icon(name,size=20,style=state.variant) {
    if(name==='omarchy') return `<img class="icon" width="${size}" height="${size}" src="../../alextjy.luna/art/omarchy.png" alt="">`
    const compact=iconLibrary.apps.includes(name)&&size<=22?'-small':''
    return `<svg class="icon" width="${size}" height="${size}" aria-hidden="true"><use href="#ico-${style}-${name}${compact}"/></svg>`
}
