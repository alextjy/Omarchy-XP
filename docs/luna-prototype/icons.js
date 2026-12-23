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
    const keys=['B3A1','B3A2','B3A3']
    function material(family) {
        const metal=family==='B3A2'
        const glass=family==='B3A3'
        function stops(values) {
            return values.map((value,i)=>`<stop offset="${i/(values.length-1)}" stop-color="${value}"/>`).join('')
        }
        const linear=(id,values,x=.15,y=1)=>`<linearGradient id="${family}-${id}" x2="${x}" y2="${y}">${stops(values)}</linearGradient>`
        const sphere=(id,values)=>`<radialGradient id="${family}-${id}" cx="33%" cy="24%" r="78%">${stops(values)}</radialGradient>`
        const paints=Object.entries(colors).map(([name,tones])=>{
            const [light,mid,dark]=tones
            if(glass) return linear(name,[light,mid,dark,mid],0)
            if(metal) return linear(name,[light,mid,light,mid,dark],.4)
            return linear(name,[light,light,mid,dark])
        }).join('')
        return paints+[
            linear('casing',metal?['#637d9b','#e1efff','#97aec4','#f7ffff','#718cb1']:glass?
                ['#cceffc','#ffffff','#6faeed','#2672c1']:['#ffffff','#f4f7fd','#d7e3f0','#a0b3c9'],.23),
            linear('trim',['#5c84b5','#243b66','#0a204c','#1e3561'],.8),
            linear('sun',['#fffece','#ffed86','#f9be34','#df7a0c']),
            linear('envelope',['#fffeca','#ffdf77','#ffbf32','#f3a425']),
            linear('sky',['#0857cc','#198ff5','#52c6ff','#cbffff']),
            linear('grass',['#d3f950','#7fce27','#329a14','#107c26'],.15),
            linear('polish',['#ffffffeb','#ffffff48','#ffffff09'],.25),
            linear('chrome',['#243b66','#719ed1','#ebf5ff','#426aaf','#142f63'],1,0),
            linear('edge',['#f9e5a0','#dc8114','#a44909']),
            sphere('ocean',glass?['#d5fcff','#5ddcfd','#128df4','#004dd2','#002374']:['#b4f9ff','#50c4ff','#1387ed','#074cc4','#032c89']),
            sphere('land',['#e6ff79','#b5ed5b','#6ace27','#248515']),
            sphere('sapphire',['#b8f7ff','#52dbff','#008bfd','#024ba9']),
            sphere('cherry',['#ffb092','#ff673c','#bf200b']),
            sphere('lime',['#f2ffcf','#adf64a','#5bcc1d','#1c8e13','#096323']),
            sphere('shade',['#1a264951','#1b315400'])
        ].join('')
    }

    const fill=name=>`url(#luna-${name})`
    const oval=(cx,cy,rx,ry,color)=>`<ellipse cx="${cx}" cy="${cy}" rx="${rx}" ry="${ry}" fill="${paint(color)}"/>`
    const shadow=oval(36,58,28,6,fill('shade'))
    const shine=path('M10 23C13 2 46 0 53 16Q27 13 10 32Z',fill('polish'))
    const orb=(tone,rim)=>dot(32,33,29,tone,rim,1.5)+shine
    const skew=art=>group('transform="matrix(.89 -.1 0 .92 2 6)"',art)
    function objects(family) {
        const metal=family==='B3A2', glass=family==='B3A3'
        const edge=metal?'#34527e':clear
        const rim=metal?'#305378':'#6789b7'
        const o={}
        o.sheet=path('M11 9Q11 4 17 4H39L53 18V55Q53 60 48 60H16Q11 60 11 55Z','paper',rim)+
            path('M39 4V15Q39 19 43 19H53Z','cyan',edge)+line('M20 30H43M20 39H43M20 48H34','#628bc0',3.5)
        const tab=path('M4 51V13Q4 8 10 8H23Q26 8 30 13H51Q57 13 57 19V51Z',fill('sun'),'#bb6b06',1.5)
        const flap=path('M3 28Q3 23 9 23H56Q62 23 61 29L58 51Q57 56 52 56H11Q6 56 6 51Z',
            glass?'cyan':fill('envelope'),glass?'#115cbb':'#da8307',1.5)
        const sheets=rect(8,17,45,25,2,'paper','#c48325',1)+line('M10 20H51','#b9d6f2',1.5)
        const front=group('transform="translate(0 2)"',flap)+flap+line('M8 26H56',glass?'#e4ffff':'#fff9bc',2)+
            path('M7 29H57L56 36Q27 30 7 46Z',glass?fill('polish'):'#ffffff36')+
            (glass?line('M9 50Q9 53 14 53H48','#a5f7ff',1.4):'')
        o.folder=shadow+(metal?skew(tab+sheets)+group('transform="matrix(.94 -.09 -.12 1 9 3)"',front):tab+sheets+front)
        o.photo=rect(4,10,56,47,6,'navy')+rect(4,7,56,47,6,fill('sky'),'#426896',1.8)+dot(43,22,7,fill('sun'))+
            path('M5 43L22 26Q24 24 27 27L42 41 50 34 59 42V49Q59 53 54 53H10Q5 53 5 49Z',fill('grass'))+
            path('M7 12Q7 9 11 9H55Q58 9 58 14V19L7 30Z',fill('polish'))
        if(metal) o.photo=turn(-8,rect(3,4,58,56,3,'paper',rim,1.5)+inset(o.photo,3,2,58))
        o.lcd=monitor(family,false)
        o.laptop=rect(8,9,48,38,5,'navy',edge)+rect(12,13,40,29,2,'blue')+
            path('M8 46H56L62 52Q62 56 56 56H8Q2 56 2 52Z','steel',edge)+line('M26 50H38',white,2)
        o.tower=rect(14,3,36,58,6,'navy',edge)+rect(19,9,26,8,2,'steel')+
            line('M21 24H43','#7194ce',3)+dot(32,46,5,'green')
        o.phone=rect(14,2,36,60,8,'navy',edge)+rect(18,7,28,49,5,'cyan')+
            path('M18 41L46 20V51Q46 56 41 56H23Q18 56 18 51Z','blue')+line('M28 8H36',ink,3)
        o.drive=path('M4 39L12 15Q13 10 18 10H46Q51 10 52 15L60 39Z','steel',edge)+
            rect(4,33,56,21,5,'navy',edge)+line('M13 43H31','#a6ccff',4)+dot(49,43,3.5,'green')
        o.globe=earth(family)
        o.plug=path('M14 34V9H23V4H41V9H50V35L40 44H24Z','cyan',edge)+
            rect(12,27,40,12,3,'blue',edge)+line('M23 13V21M32 13V21M41 13V21','#fff0a5',4)+
            line('M32 44V50Q32 57 23 57H15',ink,6)
        o.router=router(family)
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
        o.star=path(starShape,'amber','#d68500',2.5)
        o.play=path('M13 10Q13 4 19 7L56 28Q62 32 56 36L19 57Q13 60 13 54Z','green',edge)
        o.arrow=path('M4 24H33V8L60 32 33 56V40H4Z','green',edge)
        o.check=line('M9 32L25 48 55 14','#269838',9)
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
        o.pin=line('M32 34L32 60',ink,4)+path('M18 6H46L42 14V30Q52 34 53 42H11Q12 34 22 30V14Z',fill('cherry'),'#962313',1.6)+
            oval(32,7,14,4,'coral')+line('M26 14V28M17 38H33','#ffcaab',3)
        o.up=turn(-90,o.arrow)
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
        o.palette=palette(family,true)
        if(metal) {
            o.sheet=skew(o.sheet)
            o.phone=skew(o.phone)
            o.bin=skew(o.bin)
            o.copy=skew(o.copy)
            o.edit=skew(o.edit)
            o.laptop=skew(o.laptop)
            o.drive=skew(o.drive)
        }
        if(glass) {
            o.bin=path('M10 17H54L49 54Q48 59 42 59H22Q16 59 15 54Z','cyan','#1562a8',1.6)+
                path('M14 22H49Q22 29 17 48Z',fill('polish'))+line('M26 27L27 48M38 27L37 48','#d8ffff',4)+
                rect(23,5,18,8,4,'navy')+rect(6,12,52,8,3,fill('casing'),'#38638b',1.6)
            o.lens=line('M39 40L56 57',fill('chrome'),10)+dot(25,25,20,fill('sapphire'),'#0642a7',2.5)+inset(shine,-2,-1,54)
            o.star=orb(fill('sun'),'#ce7610')+inset(path(starShape,white),10,10,44)
            o.copy=rect(5,4,39,44,7,'blue','#004a98',1.5)+tint(.9,rect(19,18,39,43,7,'cyan','#007abe',1.5))+
                line('M26 26H49M26 35H45',white,3)
            o.phone=rect(14,2,36,60,9,'navy')+rect(17,5,30,54,8,fill('sapphire'))+
                path('M17 13Q17 5 24 5H40Q47 5 47 13L17 40Z',fill('polish'))+line('M26 54H38',white,2.6)
            o.drive=rect(3,18,58,35,8,'navy')+rect(3,10,58,29,8,'cyan',ink,1.5)+
                path('M6 22Q6 13 12 13H53Q37 14 6 33Z',fill('polish'))+line('M12 45H30','#adf6ff',3)+dot(49,45,3,'green')
        }
        o.pc=o.lcd
        o.remote=inset(o.drive,0,0,56)+inset(o.globe,28,28,36)
        o.thumb=inset(o.drive,0,0,56)+inset(o.plug,28,24,36)
        o.resources=rect(3,9,58,46,7,'steel',rim)+rect(7,13,50,37,4,'navy')+
            line('M11 33H20L25 20L34 44L40 28L45 33H53','#9dfb7f',4)
        o.vault=inset(o.drive,0,6,60)+inset(o.lock,18,-2,46)
        o.sharing=inset(o.globe,0,0,53)+inset(o.arrow,19,24,46)
        o.privacy=inset(o.folder,0,-2,56)+inset(o.lock,22,17,43)
        o.archive=inset(o.box,0,1,59)+inset(o.gear,31,31,32)
        o.bluetooth=dot(32,32,29,'blue',ink,2)+line('M18 19L44 43L30 54V10L44 21L18 45',white,4)
        o.wifi=line('M5 21Q32 -1 59 21M13 31Q32 15 51 31M21 41Q32 32 43 41',fill('sapphire'),7)+dot(32,51,5,'blue')
        o.storage=inset(o.drive,0,1,60)+inset(o.lens,26,16,40)
        makePlaces(o,edge)
        return o
    }

    function makePlaces(o,edge) {
        const badges={documents:o.sheet,pictures:o.photo,download:turn(90,o.arrow),audio:o.music,video:o.play}
        for(const [name,art] of Object.entries(badges)) {
            o[name]=inset(o.folder,0,-1,57)+inset(art,18,16,46)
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

    function monitor(family,small) {
        const metal=family==='B3A2', glass=family==='B3A3'
        const base=oval(33,56,19,4.6,fill('trim'))+oval(33,54,18,4.3,fill('casing'))+
            path('M26 40H39L41 54Q34 57 24 54Z',fill('chrome'))
        const body=rect(3,6,57,43,6,fill('trim'),ink,1.4)+rect(3,4,57,42,6,glass?'navy':fill('casing'),glass?'#00277b':'#59759d',1.4)+
            line('M7 7H54',glass?'#75c8ff':'#ffffffcc',1.6)
        const display=rect(7,9,49,31,3,fill('sky'),ink,1.9)+
            path('M8 31Q20 20 38 27T55 24V37Q55 39 52 39H11Q8 39 8 36Z',fill('grass'))+
            path('M8 34Q44 26 55 32V36Q55 39 52 39H11Q8 39 8 36Z','#247e125c')
        const glassTop=path(glass?'M8 13Q8 10 12 10H52Q55 10 55 13V19Q30 19 8 33Z':'M8 13Q8 10 12 10H48L8 24Z',fill('polish'))
        const details=small?'':line('M12 19H18M16 17H23M32 17H35','#ffffffc7',2)+dot(51,43,1.6,'#2cb538')+
            line('M9 43H17',glass?'#6586ac':'#a0adbd',1.6)
        const face=body+display+glassTop+details
        const side=path('M53 5L60 9Q62 11 62 15V41L55 46Z',fill('trim'),ink,1)
        return shadow+base+(metal?side+skew(face):face)
    }
    function earth(family) {
        const land=path('M9 20Q16 8 31 6L35 10 27 14 28 18 21 21 18 27 25 27 31 32 36 33 32 42 27 45 26 55 21 47 20 36 12 33Z M38 7Q52 10 58 26L51 22 47 24 42 20 37 18 41 13Z M47 26L59 30Q60 43 48 52L43 41 38 37 40 30Z',fill('land'),'#238f4c',.8)
        const globe=dot(32,32,28,fill('ocean'),'#1454aa',1.7)+land
        const latitude=line('M6 23Q31 33 58 23M7 40Q32 48 57 40M30 5Q5 28 26 58M35 5Q56 25 39 57','#fbffff66',1)
        const rim=line('M16 14Q24 6 36 7','#ffffffbb',2)+line('M48 51Q39 59 26 57','#78c6ffb0',1.7)
        if(family==='B3A2') return shadow+inset(globe+latitude+rim,2,1,59)+
            turn(-24,path('M3 25C-2 54 66 49 61 24C76 58 -11 64 3 25Z',fill('chrome'),ink,1.4))+dot(53,34,4,fill('sun'))
        return shadow+globe+(family==='B3A3'?latitude+shine+rim:rim+tint(.65,shine))
    }
    function palette(family,small) {
        const glass=family==='B3A3'
        const body='M35 5C17 5 4 17 4 33S18 59 36 56Q46 55 42 44Q39 36 51 34Q63 32 58 20Q52 5 35 5Z'
        const base=path(body,glass?fill('casing'):fill('envelope'),glass?'#4d77a6':'#bc7318',1.5)
        const paintDrops=[[15,32,'sapphire'],[24,19,'cherry'],[43,17,'lime'],[29,43,'edge']].map(([x,y,color])=>
            dot(x,y+1,6.8,'#58392f45')+dot(x,y,6.3,fill(color))+oval(x-1.7,y-2.5,2.7,1.2,'#ffffffa8')).join('')
        const art=group('transform="translate(0 3)"',path(body,glass?'navy':fill('edge')))+base+
            line('M10 22Q19 5 39 9','#fffdf3b0',2)+paintDrops
        const brush=turn(family==='B3A2'?9:-6,path('M31 45L53 10Q58 4 62 12L39 49Z',fill('sapphire'),ink,1.4)+
            path('M31 42Q18 42 15 58Q30 62 38 49Z',fill('trim'))+
            path('M30 43L38 31 46 37 38 49Z',fill('chrome'))+line('M41 31L56 11','#adf4ff',1.5))
        return small?art:shadow+inset(art,0,0,58)+brush
    }
    function router(family) {
        const metal=family==='B3A2', glass=family==='B3A3'
        const radio=line('M12 15Q32 -2 52 15M20 23Q32 13 44 23',glass?'#0e74ca':'#1458a8',6)+
            line('M12 13Q32 -3 52 13M20 21Q32 11 44 21','#76dfff',2)+dot(32,28,4,fill('lime'))
        const box=path('M3 43L10 34Q12 32 17 32H47Q53 32 54 35L61 43Z',fill('casing'),'#3469a7',1.5)+
            rect(3,40,58,17,5,metal?fill('trim'):'blue','#073c8e',1.6)+
            line('M8 42H56','#9ceaff',1.6)+dot(13,49,2.7,fill('lime'))+dot(22,49,2.7,fill('sun'))+
            rect(41,47,12,4,2,fill('casing'))
        return shadow+radio+(metal?skew(box):box)+(glass?path('M6 46Q6 42 10 42H58L6 51Z',fill('polish')):'')
    }
    function entrances(o,family,small) {
        const metal=family==='B3A2', glass=family==='B3A3'
        const note=rect(8,8,45,52,6,glass?fill('trim'):fill('edge'))+rect(8,4,45,53,5,glass?'blue':fill('sun'),metal||glass?ink:'#b6791c',1.6)+
            rect(14,10,34,42,2,fill('casing'))+rect(14,8,34,41,2,'paper')+
            [15,27,39].map(y=>rect(4,y,14,5,2.5,fill('chrome'),ink,1)).join('')+
            line('M23 19H41M23 27H38M23 35H32','#6688b7',2.6)+
            (glass?path('M11 13Q11 7 17 7H50Q18 15 11 37Z',fill('polish')):'')
        const pencil=turn(metal?8:-8,inset(o.pen,18,13,51))
        let start=orb(fill('lime'),'#236d09')
        if(metal) start=dot(32,32,30,fill('chrome'),ink,1)+inset(start,4,4,56)
        if(glass) start+=oval(31,15,16,7,fill('polish'))+line('M14 49Q33 64 50 49','#b3ff84',2)
        const play='M23 19Q23 15 27 17L48 30Q51 32 48 34L27 47Q23 49 23 45Z'
        start+=group('transform="translate(0 2)"',path(play,'#0956169e'))+path(play,white)
        return {
            theme:palette(family,small), files:monitor(family,small), network:o.globe, proxy:o.router,
            shelf:shadow+(metal?skew(note):note)+(small?'':pencil),start
        }
    }
    function symbols(key) {
        const common=objects(key)
        const large=entrances(common,key,false)
        const compact=entrances(common,key,true)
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
