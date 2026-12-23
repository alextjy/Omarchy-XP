// All ten studies share B3A1. Durations are in ms at normal speed.
const motionStyles=[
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
const motion=motionDemo?createMotion():null

function createMotion() {
    const preference=matchMedia('(prefers-reduced-motion: reduce)')
    const active=new Set()
    const interrupted=new Map()
    let reduced=preference.matches
    let style=motionStyles.find(item=>item.id===params.get('motion'))||motionStyles[0]
    let rate=1
    let origin=null

    // Every animation is disposable. The active DOM always represents the new state.
    function surfaceKey(el) {
        if(el.matches('.shelf,.start-menu,.frame')) return el.classList[0]
    }
    function play(el,frames,duration,options={}) {
        if(!el||reduced||document.hidden) return
        const key=surfaceKey(el)
        const previous=interrupted.get(key)
        if(previous&&previous.width===el.offsetWidth&&previous.height===el.offsetHeight) {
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
    function settle(continueMotion=false) {
        interrupted.clear()
        for(const animation of active) {
            const el=animation.effect.target
            if(continueMotion&&el.id==='feedback') continue
            const key=surfaceKey(el)
            if(continueMotion&&key&&el.isConnected&&animation.playState!=='finished') {
                const css=getComputedStyle(el)
                const frame={opacity:css.opacity,transform:css.transform}
                if(css.clipPath!=='none') frame.clipPath=css.clipPath
                const progress=animation.effect.getComputedTiming().progress||0
                interrupted.set(key,{frame,progress,width:el.offsetWidth,height:el.offsetHeight})
            }
            animation.cancel()
            active.delete(animation)
        }
        document.querySelectorAll('[data-leaving]').forEach(el=>el.remove())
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
    // Windows, panels and local navigation use the same vocabulary at different distances.
    function surface(el,kind,enter=true,direction=1,source=origin) {
        if(!el||reduced||document.hidden) return
        const local=['content','selection','task','notice'].includes(kind)
        const duration=local?style.small:enter?style.open:style.close
        const move=pose(el)
        const [dx,dy]=edgeFor(kind,direction)
        const shelf=kind==='shelf'
        const distance=local?13:kind==='workspace'?60:28
        const rest={opacity:1,transform:move()}
        let start={opacity:0,transform:move(dx*3,dy*3)}
        let middle
        switch(style.id) {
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
                const scale=local ? .94 : ['window','dialog'].includes(kind) ? .72 : .86
                const from=offset(el,source,1-scale)
                start.transform=shelf?move(0,-el.offsetHeight*.26):move(from.x,from.y,scale)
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
        const easing=middle?'linear':enter||paired?style.curve:'cubic-bezier(.4,0,.76,.42)'
        return play(el,enter?frames:frames.reverse(),duration,{easing})
    }
    function resize(el,from,to,enter=true,minimize=false) {
        const move=pose(el)
        const x=from.x+from.width/2-to.x-to.width/2
        const y=from.y+from.height/2-to.y-to.height/2
        const sx=from.width/to.width, sy=from.height/to.height
        const duration=enter?style.open:style.close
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
        const target=source?.closest('button')||document.querySelector(`#stage [data-cmd="${CSS.escape(cmd)}"]`)
        origin=center(target)||center(document.querySelector('.file-tile[aria-pressed=true]'))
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
    const panel=root.querySelector('.start-menu,.shelf')
    const overview=root.querySelector('.fly-overview')
    const preview=overview?.querySelector(`[data-app="${CSS.escape(cmd.split(':')[1])}"] .mini-window`)
    return {
        root,frame,rect,cmd,panel,overview,preview:preview?.getBoundingClientRect(),
        menu:root.querySelector('.start-menu'),
        shelf:root.querySelector('.shelf'),
        content:frame?.querySelector('.content'),
        task:root.querySelector('.task')?.getBoundingClientRect(),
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
    const source=motion.center(find('.green'))
    const direction=action==='back'||cmd==='page:start:root'?-1:1
    // Keep one inert outgoing subtree only for its exit. Reuse its original layout and scroll.
    function leave(el,kind,target,sign=direction) {
        root.classList.add('departure')
        el.classList.add('departing')
        stage.append(root)
        for(const [node,x,y] of old.scroll) { node.scrollLeft=x; node.scrollTop=y }
        const animation=target?motion.resize(el,target,rect,false,true):
            motion.surface(el,kind,false,sign,kind==='start'?source:undefined)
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
        if(action==='task'&&old.task) motion.resize(next,old.task,next.getBoundingClientRect(),true,true)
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
        leave(old.overview,'window')
        if(['M01','M05','M09','M10'].includes(motion.style.id)) motion.surface(next,'window')
        else motion.resize(next,old.preview,next.getBoundingClientRect())
    } else if(action==='workspace') {
        leave(frame,'workspace')
        motion.surface(next,'workspace')
    } else if(frame.getAttribute('aria-label')!==next.getAttribute('aria-label')) {
        motion.surface(next,'window')
    } else if(action==='max'||root.classList.contains('docked')!==current.classList.contains('docked')) {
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
