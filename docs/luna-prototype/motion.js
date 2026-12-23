// The original set stays available through its M01–M10 links.
const originalMotionStyles=[
    {id:'M01',name:'轻启',open:135,close:100,small:85,curve:'cubic-bezier(.18,.72,.22,1)',
        note:'原位淡入，只有几像素的位移。频繁操作时视线留在原处。'},
    {id:'M02',name:'贴边',open:205,close:150,small:125,curve:'cubic-bezier(.14,.78,.22,1)',
        note:'面板从所在的屏幕边缘滑入，收起时沿原路返回。'},
    {id:'M03',name:'舒展',open:220,close:155,small:145,curve:'cubic-bezier(.21,.74,.19,1)',
        note:'从中心轻轻放大，四周同时就位，适合窗口和图片预览。'},
    {id:'M04',name:'跟随',open:245,close:185,small:150,curve:'cubic-bezier(.16,.76,.24,1)',
        note:'从触发图标或选中项展开，缩回时能看清窗口去了哪里。'},
    {id:'M05',name:'平推',open:210,close:165,small:145,curve:'cubic-bezier(.28,.06,.15,1)',
        note:'新旧内容沿同一方向交接，返回时反向移动，方便辨认层级。'},
    {id:'M06',name:'浮起',open:235,close:160,small:145,curve:'cubic-bezier(.16,.82,.26,1)',
        note:'窗口从稍低处浮起，阴影随高度加深，突出当前操作层。'},
    {id:'M07',name:'回稳',open:285,close:165,small:170,curve:'cubic-bezier(.18,.85,.26,1)',
        note:'起步快，抵达后只回收一次极小的位移，保留轻微弹性。'},
    {id:'M08',name:'分层',open:260,close:180,small:155,curve:'cubic-bezier(.2,.72,.16,1)',
        note:'先出现窗框，再让内容跟上。短暂的时间差帮助定位标题和正文。'},
    {id:'M09',name:'揭开',open:240,close:175,small:155,curve:'cubic-bezier(.32,.05,.15,1)',
        note:'沿边缘逐渐露出内容，文字保持原有大小，适合密集列表。'},
    {id:'M10',name:'经典',open:255,close:195,small:135,curve:'cubic-bezier(.25,.58,.22,1)',
        note:'蓝色标题栏先到位，窗口随即展开。最小化时标题栏落到任务栏。'}
]
// Durations are in milliseconds at 1×. Rebound is the peak travel in CSS pixels.
// The M04B reference keeps M04 travel, M07 settling and M10 caption timing.
const followStyles=[
    {id:'M04A',name:'轻触',open:195,close:135,small:110,minimize:145,restore:190,
        scale:.84,peak:.70,rebound:.70,drive:2.6,curve:'cubic-bezier(.16,.8,.24,1)',
        note:'从点击处短距离展开，标题栏迅速归位，适合连续切换窗口。'},
    {id:'M04B',name:'均衡',open:245,close:185,small:150,minimize:195,restore:255,
        scale:.72,peak:.69,rebound:1.35,drive:2.35,curve:'cubic-bezier(.16,.76,.24,1)',
        note:'保留跟随的行程和回稳的力度，标题栏按经典节奏往返。'},
    {id:'M04C',name:'轻弹',open:285,close:170,small:155,minimize:175,restore:280,
        scale:.69,peak:.57,rebound:3.20,drive:2.85,curve:'cubic-bezier(.14,.84,.26,1)',
        note:'快速抵达，越过落点再回收一次。窗口贴靠和还原时触感最清晰。'},
    {id:'M04D',name:'弧线',open:275,close:185,small:160,minimize:210,restore:280,
        scale:.72,peak:.72,rebound:1.65,drive:2.15,curve:'cubic-bezier(.24,.7,.25,1)',
        arc:true,note:'图标到窗口、标题栏到任务栏都走浅弧线，视线更容易跟上长距离移动。'},
    {id:'M04E',name:'柔落',open:325,close:210,small:180,minimize:225,restore:335,
        scale:.76,peak:.76,rebound:1.05,drive:1.95,curve:'cubic-bezier(.23,.63,.25,1)',
        trailing:true,note:'位置先到，宽度随后舒展。标题栏引出正文，收尾更柔和。'}
]
// Travel multiplies the original M04 distances for each surface. All five
// profiles use M10's timing curve for the trip to and from the taskbar.
const follow=originalMotionStyles.find(item=>item.id==='M04')
const classic=originalMotionStyles.find(item=>item.id==='M10')
const directStyles=[
    {id:'M04F',name:'原速',open:follow.open,close:follow.close,small:follow.small,
        minimize:classic.close,restore:classic.open,travel:1,curve:follow.curve,
        note:'保留原版的行程和速度，方便看清窗口从哪里展开、收到哪里。'},
    {id:'M04G',name:'轻快',open:185,close:130,small:105,minimize:155,restore:190,
        travel:1,curve:follow.curve,
        note:'沿原路更快到位，切换窗口时仍能看清图标和窗口的对应关系。'},
    {id:'M04H',name:'短程',open:165,close:115,small:90,minimize:145,restore:175,
        travel:.5,curve:'cubic-bezier(.2,.68,.28,1)',
        note:'展开行程减半，文字更早接近原尺寸，适合连续浏览文件。'},
    {id:'M04I',name:'快收',open:205,close:95,small:100,minimize:115,restore:200,
        travel:1,curve:follow.curve,exitCurve:'cubic-bezier(.25,.08,.65,.48)',
        note:'打开时留出定位时间，关闭和最小化更快，方便接着操作桌面。'},
    {id:'M04J',name:'即达',open:130,close:90,small:75,minimize:125,restore:150,
        travel:.75,curve:'cubic-bezier(.15,.62,.26,1)',exitCurve:'cubic-bezier(.22,.06,.64,.5)',
        note:'缩短四分之一行程，窗口和菜单迅速就位，适合高频键鼠操作。'}
]
const motionStyles=[originalMotionStyles,followStyles,directStyles].find(group=>
    group.some(item=>item.id===params.get('motion'))
)||zoomStyles
const zoomStudy=motionDemo&&motionStyles===zoomStyles
const refining=motionStyles!==originalMotionStyles
const springStudy=motionStyles===followStyles
const motion=motionDemo?createMotion():null

function createMotion() {
    const preference=matchMedia('(prefers-reduced-motion: reduce)')
    const active=new Set()
    const interrupted=new Map()
    let reduced=preference.matches
    let style=motionStyles.find(item=>item.id===params.get('motion'))||motionStyles[0]
    let rate=1
    let origin=null
    let dialogOrigin=null
    const flyoutOrigins=new WeakMap()

    // Every animation is disposable. The active DOM always represents the new state.
    function surfaceKey(el) {
        if(zoomStudy&&el.matches('.frame')) return 'frame:'+el.classList[1]
        if(zoomStudy&&el.matches('dialog')) return 'dialog'
        if(zoomStudy&&el.matches('.motion-flyout')) return el.classList[1]
        if(el.matches('.shelf,.start-menu,.frame')) return el.classList[0]
    }
    function play(el,frames,duration,options={}) {
        if(!el||reduced||document.hidden) return
        const key=surfaceKey(el)
        const previous=interrupted.get(key)
        if(previous&&!previous.zoom&&previous.width===el.offsetWidth&&previous.height===el.offsetHeight) {
            // A quick reversal starts from the last painted pose, even after the DOM was replaced.
            frames=[previous.frame,frames.at(-1)]
            duration*=Math.max(.32,previous.progress)
            interrupted.delete(key)
        }
        const animation=el.animate(frames,{duration:duration/rate,easing:style.curve,...options})
        active.add(animation)
        const forget=()=>active.delete(animation)
        animation.onfinish=forget
        animation.oncancel=forget
        return animation
    }
    function settle(continueMotion=false,only=null) {
        interrupted.clear()
        for(const animation of active) {
            const el=animation.effect.target
            if(only&&el!==only) continue
            if(continueMotion&&el.id==='feedback') continue
            const key=surfaceKey(el)
            if(continueMotion&&refining&&el.matches('.travelling-caption')&&el.isConnected) {
                interrupted.set('caption',{
                    box:el.getBoundingClientRect(),
                    opacity:Number(getComputedStyle(el).opacity),
                    controls:Number(getComputedStyle(el.querySelector('button')).opacity)
                })
            }
            if(continueMotion&&key&&el.isConnected&&animation.playState!=='finished') {
                const css=getComputedStyle(el)
                const frame={opacity:css.opacity,transform:css.transform}
                if(css.clipPath!=='none') frame.clipPath=css.clipPath
                const progress=animation.effect.getComputedTiming().progress||0
                const zoom=el.hasAttribute('data-zoom')&&css.transform!=='none'&&currentZoom(el,css)
                interrupted.set(key,{frame,progress,zoom,width:el.offsetWidth,height:el.offsetHeight})
            }
            animation.cancel()
            active.delete(animation)
        }
        if(!only) document.querySelectorAll('[data-leaving]').forEach(el=>el.remove())
    }
    function removeAfter(el,animation) {
        if(!animation) return el.remove()
        el.dataset.leaving=''
        el.inert=true
        animation.finished.then(()=>el.remove(),()=>el.remove())
    }
    function center(el) {
        const rect=el?.getBoundingClientRect()
        return rect?.width?{x:rect.x+rect.width/2,y:rect.y+rect.height/2}:null
    }
    function offset(el,source,amount) {
        const midpoint=center(el)
        if(!midpoint||!source) return {x:0,y:8}
        return {x:(source.x-midpoint.x)*amount,y:(source.y-midpoint.y)*amount}
    }
    function baseTransform(el) {
        const transform=getComputedStyle(el).transform
        return transform==='none'?'':transform
    }
    function pose(el) {
        const base=baseTransform(el)
        return (x=0,y=0,sx=1,sy=sx)=>`${base} translate3d(${x}px,${y}px,0) scale(${sx},${sy})`
    }
    function edgeFor(kind,direction) {
        if(kind==='shelf'||kind==='lock'||kind==='picker') return [0,-1]
        if(kind==='start'||kind==='task'||kind==='tray') return [0,1]
        if(kind==='notice') return [1,0]
        if(kind==='content'||kind==='workspace') return [direction,0]
        return [0,1]
    }
    function reveal(x,y) {
        if(y===1) return 'inset(100% 0 0 0)'
        if(y===-1) return 'inset(0 0 100% 0)'
        return x===1?'inset(0 100% 0 0)':'inset(0 0 0 100%)'
    }
    // Sample the approach once. The compositor interpolates between poses and
    // runs the final, single return from rest to rest without a per-frame timer.
    function approach(draw,settle=true) {
        const frames=[]
        const peak=settle?style.peak:1
        const samples=24
        for(let i=0;i<=samples;i++) {
            const time=i/samples
            const progress=settle?1-(1-time)**style.drive:time*time*(3-2*time)
            const beyond=settle?progress*style.rebound:0
            frames.push({...draw(progress,beyond),offset:time*peak})
        }
        if(settle) {
            frames.at(-1).easing='cubic-bezier(.32,0,.3,1)'
            frames.push(draw(1,0))
        }
        return frames
    }
    function widthProgress(progress) {
        return style.trailing?progress-.72*progress*(1-progress):progress
    }
    function lift(progress,distance) {
        return style.arc?Math.min(32,distance*.09)*4*progress*(1-progress):0
    }
    function followSurface(el,kind,enter,source,direction,local,duration,move) {
        const shelf=kind==='shelf'
        const windowLike=kind==='window'||kind==='dialog'
        const depth=(1-style.scale)*(local ? .21 : windowLike ? 1 : .5)
        const from=offset(el,source,depth)
        if(kind==='workspace') {
            from.x=direction*(enter?1:-1)*el.offsetWidth*depth
            from.y=0
        }
        const width=el.offsetWidth, height=el.offsetHeight
        const span=Math.max(width,height,1)
        const distance=Math.hypot(from.x,from.y)
        const frames=approach((value,beyond)=>{
            const progress=enter?value:1-value
            const opacity=Math.min(1,progress*1.55)
            const rebound=beyond*(local ? .42 : 1)
            if(shelf) {
                // Anchor the top edge and both sides even at maximum extension.
                const y=-(1-progress)*height*depth*1.85+rebound/2
                return {opacity,transform:move(0,y,1,1+rebound/height)}
            }
            const arc=lift(progress,distance)
            const travel=1-progress-rebound/Math.max(16,distance)
            const scale=1-depth*(1-widthProgress(progress))+rebound/span
            return {opacity,transform:move(from.x*travel,from.y*travel-arc,scale)}
        },enter)
        return play(el,frames,duration,{easing:'linear'})
    }
    // The frame itself crosses the taskbar, with its layout fixed at the final size.
    function zoom(el,small,enter,duration,profile=style) {
        if(reduced||document.hidden||!small?.width||!small.height) return
        const key=surfaceKey(el)
        const previous=interrupted.get(key)?.zoom
        interrupted.delete(key)
        const large=el.getBoundingClientRect()
        if(!large.width||!large.height) return
        if(previous) {
            const end=enter?large:small
            const distance=Math.max(...['top','bottom'].map(side=>{
                const edge=previous[side]
                return Math.max(Math.abs(end.left-edge.x),Math.abs(end[side]-edge.y),Math.abs(end.width-edge.width))
            }))
            duration*=Math.min(1,Math.max(.24,Math.sqrt(distance/Math.max(large.width,large.height))))
        }
        const path=zoomFrames(el,small,large,profile,enter,previous)
        el.dataset.zoom=''
        const easing=enter?style.curve:'cubic-bezier(.31,.08,.43,.98)'
        const animation=play(el,path,duration,{easing,fill:'backwards'})
        const cleanup=()=>{
            if(!el.getAnimations().length) delete el.dataset.zoom
        }
        animation.finished.then(cleanup,cleanup)
        return animation
    }
    // Windows, panels and local navigation use the same vocabulary at different distances.
    function surface(el,kind,enter=true,direction=1,source=origin) {
        if(!el||reduced||document.hidden) return
        const local=['content','selection','task','notice'].includes(kind)
        const duration=local?style.small:enter?style.open:style.close
        const move=pose(el)
        if(zoomStudy&&el.matches('.motion-flyout,#feedback')) {
            if(enter) flyoutOrigins.set(el,source)
            else source=flyoutOrigins.get(el)
        } else if(refining&&kind==='dialog') {
            if(enter) dialogOrigin=source
            else source=dialogOrigin
        }
        if(zoomStudy) {
            if(wholeStudy&&(kind==='start'||kind==='shelf')) {
                const y=kind==='start'?el.offsetHeight+$('.taskbar').offsetHeight:-el.offsetHeight
                const poses=[{transform:move(0,y)},{transform:move()}]
                const easing=enter?'cubic-bezier(.16,.72,.27,1)':'cubic-bezier(.33,.06,.61,.96)'
                return play(el,enter?poses:poses.reverse(),enter?style.slideIn:style.slideOut,{easing,fill:'backwards'})
            }
            if(kind==='shelf'||kind==='lock') {
                const poses=[{transform:move(0,-el.offsetHeight)},{transform:move()}]
                return play(el,enter?poses:poses.reverse(),duration)
            }
            if(kind==='workspace') {
                const delta=direction*(enter?1:-1)*el.offsetWidth
                return play(el,enter?[{transform:move(delta)},{transform:move()}]:
                    [{transform:move()},{transform:move(delta)}],style.open)
            }
            if(kind==='content'||kind==='selection') {
                const offset=kind==='selection'?move(0,5):move(8*direction,0)
                return play(el,[{transform:offset},{transform:move()}],duration)
            }
            if(!source?.width) {
                const anchor=kind==='window'?$('.task'):$('.tray')
                source=anchor?.getBoundingClientRect()
            }
            return zoom(el,source,enter,duration)
        }
        if(springStudy) return followSurface(el,kind,enter,source,direction,local,duration,move)
        const [dx,dy]=edgeFor(kind,direction)
        const shelf=kind==='shelf'
        const distance=local?13:kind==='workspace'?60:28
        const rest={opacity:1,transform:move()}
        let start={opacity:0,transform:move(dx*3,dy*3)}
        let middle
        switch(motionStyles===directStyles?'M04':style.id) {
            case 'M02': {
                const full=['shelf','start','tray','notice'].includes(kind)
                const amount=full?(dy?el.offsetHeight:el.offsetWidth):distance*1.7
                start={opacity:full ? .74 : 0,transform:move(dx*amount,dy*amount)}
                break
            }
            case 'M03':
                if(shelf) {
                    start.clipPath='inset(0 0 34% 0)'
                    rest.clipPath='inset(0 0 0 0)'
                } else start.transform=move(0,0,local ? .98 : .925)
                break
            case 'M04': {
                const travel=style.travel??1
                const depth=local ? .06 : ['window','dialog'].includes(kind) ? .28 : .14
                const from=offset(el,source,depth*travel)
                if(refining&&kind==='workspace') {
                    from.x=direction*(enter?1:-1)*el.offsetWidth*depth*travel
                    from.y=0
                }
                start.transform=shelf?move(0,-el.offsetHeight*.26*travel):move(from.x,from.y,1-depth*travel)
                break
            }
            case 'M05':
                start.transform=shelf?move(0,-distance*2):move(direction*(enter?1:-1)*distance*1.8,0)
                break
            case 'M06':
                start.transform=shelf?move(0,-distance):move(0,distance,local ? .996 : .979)
                if(['window','dialog','tray','start'].includes(kind)) {
                    const shade=getComputedStyle(el).boxShadow
                    if(shade!=='none') {
                        start.boxShadow='0 2px 3px #00184d0d'
                        rest.boxShadow=shade
                    }
                }
                break
            case 'M07':
                start.transform=shelf?move(0,-distance*2):move(dx*distance,dy*distance,local ? .989 : .965)
                if(enter) {
                    const settleBy=local ? .6 : 1.35
                    const overshoot=shelf?move(0,0,1,1.004):move(-dx*settleBy,-dy*settleBy,1.002)
                    middle={opacity:1,transform:overshoot,offset:.69,
                        easing:'cubic-bezier(.3,0,.3,1)'}
                    start.easing='cubic-bezier(.16,.68,.32,1)'
                }
                break
            case 'M08': {
                start.transform=move(dx*distance*.55,dy*distance*.55,local||shelf?1:.988)
                const body=el.querySelector('.client,.menu-columns,.shelf-columns,.dialog-body,.flyout-body,.files-view,.connections')
                if(body&&enter) {
                    play(body,[{opacity:.16,translate:'0 7px'},{opacity:1,translate:'0 0'}],
                        duration*.83,{delay:duration*.17/rate,fill:'backwards'})
                }
                break
            }
            case 'M09':
                start={opacity:.68,clipPath:reveal(kind==='notice'?-1:dx,dy)}
                rest.clipPath='inset(0 0 0 0)'
                break
            case 'M10': {
                const title=el.querySelector('.caption,.start-bar,.shelf-bar,.flyout-title')
                const cropped=title?Math.max(0,el.offsetHeight-title.offsetHeight-3):0
                if(title) {
                    start={opacity:.42,clipPath:`inset(0 0 ${cropped}px 0)`,transform:move(0,-5)}
                    rest.clipPath='inset(0 0 0px 0)'
                } else start.transform=move(dx*8,dy*8,.994)
                break
            }
        }
        const frames=middle?[start,middle,rest]:[start,rest]
        const paired=kind==='content'||kind==='workspace'
        const exit=style.exitCurve||'cubic-bezier(.4,0,.76,.42)'
        const easing=middle?'linear':enter||paired?style.curve:exit
        return play(el,enter?frames:frames.reverse(),duration,{easing})
    }
    function followCaption(el,task,restore) {
        const title=el.querySelector('.caption')
        const bounds=title.getBoundingClientRect()
        const previous=interrupted.get('caption')
        const frame=interrupted.get('frame')
        interrupted.delete('frame')
        interrupted.delete('caption')
        const begin=previous?.box||(restore?task:bounds)
        const end=restore?bounds:task
        const dx=end.left-begin.left
        const dy=end.top+end.height/2-begin.top-begin.height/2
        const distance=Math.hypot(dx,dy)
        const range=Math.hypot(task.left-bounds.left,task.top-bounds.top)
        const fraction=previous?Math.min(1,distance/Math.max(1,range)):1
        const duration=(restore?style.restore:style.minimize)*Math.max(.32,fraction)
        const bar=title.cloneNode(true)
        bar.classList.add('travelling-caption')
        const y=begin.top+(begin.height-bounds.height)/2
        Object.assign(bar.style,{left:begin.left+'px',top:y+'px',width:begin.width+'px'})
        document.body.append(bar)
        const initialOpacity=previous?.opacity??(restore ? .82 : 1)
        const targetOpacity=restore?1:.82
        function captionPose(progress,beyond=0) {
            const travel=progress+beyond*fraction*(restore?1:.4)/Math.max(1,distance)
            const width=begin.width+(end.width-begin.width)*widthProgress(progress)
            const x=dx*travel
            const y=dy*travel-lift(progress,distance)
            return {
                transform:`translate3d(${x}px,${y}px,0)`,width:width+'px',
                opacity:initialOpacity+(targetOpacity-initialOpacity)*progress
            }
        }
        const path=springStudy?approach(captionPose):[captionPose(0),captionPose(1)]
        // Record the bar first so settle() can sample the controls before cancelling them.
        const easing=springStudy?'linear':classic.curve
        removeAfter(bar,play(bar,path,duration,{easing}))
        const controls=previous?.controls??Number(!restore)
        for(const button of bar.querySelectorAll('button')) {
            play(button,[{opacity:controls},{opacity:Number(restore)}],duration,
                {easing:springStudy?style.curve:classic.curve})
        }
        // Keep the client at native size while the caption travels. During a
        // reversal continue from the visible opacity instead of flashing a window.
        const opacity=Number(frame?.frame.opacity??!restore)
        // With the same easing, the offsets track distance along the caption's path.
        const reveal=springStudy?style.peak*(style.trailing?1:.81):.92
        const client=`inset(${bounds.height}px 0 0 0)`
        const fromClient={opacity,clipPath:client}
        const toClient={opacity:Number(restore),clipPath:client}
        const fade=restore?[fromClient,{...fromClient,offset:reveal},toClient]:
            [fromClient,{...toClient,offset:.27},toClient]
        return play(el,fade,duration,{easing})
    }
    function resize(el,from,to,enter=true,minimize=false) {
        const move=pose(el)
        const x=from.x+from.width/2-to.x-to.width/2
        const y=from.y+from.height/2-to.y-to.height/2
        const sx=from.width/to.width, sy=from.height/to.height
        const duration=enter?style.open:style.close
        if(zoomStudy) {
            if(minimize) return zoom(el,from,enter,enter?style.restore:style.minimize)
            if(wholeStudy) {
                // Reflow the client when the aspect ratio changes. Its glyphs keep their shape.
                const area=el.parentElement.getBoundingClientRect()
                const bounds=box=>({
                    transform:'none',right:'auto',left:(box.left-area.left)+'px',top:(box.top-area.top)+'px',
                    width:box.width+'px',height:box.height+'px'
                })
                return play(el,[bounds(from),bounds(to)],style.open,{fill:'backwards'})
            }
            return zoom(el,from,enter,duration,{axis:0})
        }
        if(refining&&minimize) return followCaption(el,from,enter)
        if(springStudy) {
            const distance=Math.hypot(x,y)
            const span=Math.max(1,to.width,to.height)
            const path=approach((progress,beyond)=>{
                const travel=1-progress-beyond/Math.max(1,distance)
                const scale=1-widthProgress(progress)-beyond/span
                return {transform:move(x*travel,y*travel-lift(progress,distance),
                    1+(sx-1)*scale,1+(sy-1)*scale)}
            })
            return play(el,path,duration,{easing:'linear'})
        }
        if(minimize&&style.id==='M10') {
            const title=el.querySelector('.caption').getBoundingClientRect()
            const bar=el.querySelector('.caption').cloneNode(true)
            bar.classList.add('travelling-caption')
            Object.assign(bar.style,{left:title.left+'px',top:title.top+'px',width:title.width+'px'})
            document.body.append(bar)
            const deltaY=from.y+from.height/2-title.y-title.height/2
            const end={transform:`translate(${from.x-title.x}px,${deltaY}px)`,width:from.width+'px',opacity:.82}
            const begin={transform:'translate(0,0)',width:title.width+'px',opacity:1}
            for(const button of bar.querySelectorAll('button')) {
                play(button,enter?[{opacity:0},{opacity:1}]:[{opacity:1},{opacity:0}],duration)
            }
            removeAfter(bar,play(bar,enter?[end,begin]:[begin,end],duration))
            const fade=enter?[{opacity:0},{opacity:0,offset:.64},{opacity:1}]:[{opacity:1},{opacity:0,offset:.28},{opacity:0}]
            return play(el,fade,duration)
        }
        const end={transform:move(),opacity:1}
        const start={transform:move(x,y,sx,sy),opacity:minimize?0:1}
        const path=[start,end]
        if(minimize) {
            if(style.id==='M01') start.transform=move(0,9,.99)
            if(style.id==='M02') start.transform=move(0,y,1,.86)
            if(style.id==='M03') start.transform=move(0,0,.82)
            if(style.id==='M05') start.transform=move(x*.68,0,.96)
            if(style.id==='M06') start.transform=move(0,48,.93)
            if(style.id==='M08') start.transform=move(x*.36,y*.36,.68)
            if(style.id==='M09') {
                start.transform=move()
                start.clipPath=reveal(0,1)
                end.clipPath='inset(0 0 0 0)'
            }
            if(['M04','M07'].includes(style.id)) {
                path.splice(1,0,{offset:.42,opacity:.88,transform:move(x*.42,y*.56,.62,.59)})
            }
        } else if(style.id==='M07') {
            path.splice(1,0,{offset:.76,transform:move(-Math.sign(x),-Math.sign(y),1.001),opacity:1})
        } else if(style.id==='M08') {
            const client=el.querySelector('.client')
            play(client,[{opacity:.55,translate:'0 7px'},{opacity:1,translate:'0 0'}],duration)
        } else if(style.id==='M09'||style.id==='M10') {
            // Uncover the new bounds from the original rectangle with text at native size.
            if(sx<=1&&sy<=1) {
                start.transform=move()
                const top=from.top-to.top, left=from.left-to.left
                start.clipPath=`inset(${top}px ${to.right-from.right}px ${to.bottom-from.bottom}px ${left}px)`
                end.clipPath='inset(0px 0px 0px 0px)'
            }
        }
        return play(el,enter?path:path.reverse(),duration)
    }
    function highlight(el) {
        if(!el) return
        play(el,[{boxShadow:'inset 0 0 0 1px #186ecc',backgroundColor:'#b9dcff'},
                 {boxShadow:getComputedStyle(el).boxShadow,backgroundColor:getComputedStyle(el).backgroundColor}],style.small)
    }
    function remember(cmd,source) {
        const target=source?.closest('button')||stage.firstElementChild?.querySelector(`[data-cmd="${CSS.escape(cmd)}"]`)
        if(zoomStudy) {
            // The same app can be opened from different desktop and tray icons.
            const [action,app]=cmd.split(':')
            if((action==='app'||action==='page')&&!panel(app)&&(state.closed||state.minimized||app!==state.base)) {
                const button=`[data-cmd="${CSS.escape(cmd)}"]`
                const area=target?.matches('.shortcut')?'.shortcut':target?.closest('.tray')?'.tray ':''
                state.launchers[app]=area?area+button:''
            }
            const file=cmd.startsWith('open:')&&fileTarget(`.file-tile[data-cmd="select:files:${CSS.escape(cmd.slice(5))}"]`)
            if(file&&review.busy()) file.scrollIntoView({block:'nearest',inline:'nearest'})
            origin=sourceBounds(file||target)||sourceBounds(fileTarget('.file-tile[aria-pressed=true]'))||
                sourceBounds($('#apps .app[aria-pressed=true]'))
        } else origin=center(target)||center($('.file-tile[aria-pressed=true]'))
    }
    return {
        play,surface,resize,highlight,center,settle,removeAfter,remember,preference,
        get style(){return style},set style(value){style=value},
        get rate(){return rate},set rate(value){rate=value},
        get reduced(){return reduced},set reduced(value){reduced=value;settle()}
    }
}

function captureDesktop(cmd) {
    const root=stage.firstElementChild
    const frame=root?.querySelector('.workarea>.frame')
    const rect=frame?.getBoundingClientRect()
    motion.settle(true)
    if(!root||!cmd||motion.reduced||document.hidden) return
    if(zoomStudy&&frame&&state.minimized) {
        state.minimizedScroll=Array.from(frame.querySelectorAll('.scroll'),node=>[node.scrollLeft,node.scrollTop])
    }
    const panel=root.querySelector('.start-menu,.shelf')
    const overview=root.querySelector('.fly-overview')
    const preview=overview?.querySelector(`[data-app="${CSS.escape(cmd.split(':')[1])}"] .mini-window`)
    return {
        root,frame,rect,cmd,panel,overview,preview:preview?.getBoundingClientRect(),
        menu:root.querySelector('.start-menu'),
        shelf:root.querySelector('.shelf'),
        content:frame?.querySelector('.content'),
        task:root.querySelector('.task')?.getBoundingClientRect(),
        taskApp:root.querySelector('.task')?.dataset.app,
        scroll:[...root.querySelectorAll('.scroll')].map(el=>[el,el.scrollLeft,el.scrollTop])
    }
}

function transitionDesktop(old) {
    if(!old) return
    const {root,frame,rect,cmd}=old
    const current=stage.firstElementChild
    const find=selector=>current.querySelector(selector)
    const next=find('.frame')
    const menu=find('.start-menu')
    const shelf=find('.shelf')
    const action=cmd.split(':')[0]
    const source=zoomStudy?find('.green').getBoundingClientRect():motion.center(find('.green'))
    const direction=action==='back'||cmd==='page:start:root'?-1:1
    // Keep one inert outgoing subtree only for its exit. Reuse its original layout and scroll.
    function leave(el,kind,target,sign=direction) {
        root.classList.add('departure')
        el.classList.add('departing')
        stage.append(root)
        for(const [node,x,y] of old.scroll) { node.scrollLeft=x; node.scrollTop=y }
        let anchor=kind==='start'?source:undefined
        if(refining&&kind==='window'&&action==='close') {
            const launcher=state.launchers[state.base]
            const icon=(launcher&&find(launcher))||find(`.shortcut[data-cmd="app:${state.base}"]`)
            const tab=$(`#apps [data-cmd="app:${state.base}"]`)
            anchor=zoomStudy?sourceBounds(icon||tab):motion.center(icon)||motion.center(tab)
            if(wholeStudy&&!anchor) anchor=sourceBounds(find('.green'))
        }
        const animation=target?motion.resize(el,target,rect,false,true):
            motion.surface(el,kind,false,sign,anchor)
        motion.removeAfter(root,animation)
    }
    if(root.style.backgroundImage!==current.style.backgroundImage) {
        const wall=document.createElement('div')
        wall.className='previous-wall'
        wall.style.backgroundImage=root.style.backgroundImage
        current.prepend(wall)
        motion.removeAfter(wall,motion.play(wall,[{opacity:1},{opacity:0}],motion.style.open*1.4))
    }
    if(menu&&!old.menu) motion.surface(menu,'start',true,1,source)
    else if(old.menu&&!menu) leave(old.menu,'start')
    else if(menu&&cmd.startsWith('page:start:')) motion.surface(find('.omarchy-menu'),'content',true,direction)
    if(shelf&&!old.shelf) motion.surface(shelf,'shelf',true,1,motion.center(find('.tray button')))
    else if(old.shelf&&!shelf&&!old.menu) leave(old.shelf,'shelf')
    if(action==='pin') motion.highlight(find('.shelf-pin'))
    if(!frame&&next) {
        if(zoomStudy&&old.taskApp===state.base&&(action==='task'||action==='app')) {
            next.querySelectorAll('.scroll').forEach((node,i)=>{
                const point=state.minimizedScroll[i]
                if(point) [node.scrollLeft,node.scrollTop]=point
            })
        }
        const restore=action==='task'||refining&&!zoomStudy&&old.taskApp===state.base
        if(restore&&old.task) motion.resize(next,old.task,next.getBoundingClientRect(),true,true)
        else motion.surface(next,'window')
        return
    }
    if(frame&&!next&&!old.menu) {
        const task=action==='close'?null:find('.task')?.getBoundingClientRect()
        leave(frame,'window',task)
        return
    }
    if(!next||!frame) return
    const content=find('.content')
    if(action==='pick'&&old.preview) {
        if(!zoomStudy) leave(old.overview,'window')
        if(['M01','M05','M09','M10'].includes(motion.style.id)) motion.surface(next,'window')
        else if(zoomStudy) motion.surface(next,'window',true,1,old.preview)
        else motion.resize(next,old.preview,next.getBoundingClientRect())
    } else if(action==='workspace') {
        leave(frame,'workspace')
        motion.surface(next,'workspace')
    } else if(frame.getAttribute('aria-label')!==next.getAttribute('aria-label')) {
        motion.surface(next,'window')
    } else if(action==='max'||action==='align'||root.classList.contains('docked')!==current.classList.contains('docked')) {
        const to=next.getBoundingClientRect()
        motion.resize(next,rect,to)
    } else if(['display','split'].includes(action)) {
        if(action==='split') {
            const panes=current.querySelectorAll('.file-pane')
            // Animate the viewport as a whole when grids get large.
            if(panes.length>6) motion.surface(content,'content')
            else panes.forEach((el,i)=>motion.surface(el,'content',true,i%2?1:-1))
        } else motion.surface(content,'content')
    } else if(content?.dataset.section!==old.content?.dataset.section) {
        const columns=find('.browser-columns')
        if(columns) {
            const before=root.querySelectorAll('.directory').length
            const after=current.querySelectorAll('.directory').length
            motion.surface(find('.directory:last-of-type'),'content',true,after<before?-1:1)
        } else {
            const index=node=>[...node.querySelectorAll('.rail-link')].findIndex(el=>el.getAttribute('aria-pressed')==='true')
            const sign=index(current)<index(root)?-1:direction
            if(motion.style.id==='M05'&&!old.panel) leave(old.content,'content',null,sign)
            motion.surface(content,'content',true,sign)
        }
    } else if(['select','switch','pane','latency','favorite','star','clear'].includes(action)) {
        const selected=find(`[data-cmd="${CSS.escape(cmd)}"]`)
        motion.highlight(selected)
        if(find('.file-inspect')) motion.surface(find('.file-inspect'),'content')
        if(!root.querySelector('.selection-bar')) motion.surface(find('.selection-bar'),'selection')
        if(action==='latency') motion.highlight(find('.selection-bar'))
    }
}
