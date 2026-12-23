// A step runs after its preceding rest in milliseconds. Named commands use the interactive demo.
const scenes=[
    ['tour','快速体验','files',[
        ...(refining?[[280,'close'],[490,'app:files']]:[]),
        [refining?750:360,'min'],[620,'task'],[620,'app:start'],[690,'dismiss'],
        [530,'app:shelf'],[750,'dismiss'],[540,'display:tiles'],
        [600,'display:list'],[600,'max'],[650,'max']
    ]],
    ['window','打开与关闭','files',[
        [320,'close'],[540,'app:files'],[800,'close'],[600,'app:files']
    ]],
    ['maximize','最大化与还原','files',[
        [400,'max'],[850,'max'],[750,'max'],[800,'max']
    ]],
    ['minimize','最小化与任务栏','files',[
        [320,'min'],[720,'task'],[720,'show:task'],[950,'retract'],[440,'min'],[560,'task']
    ]],
    ['snap','窗口贴靠','files',[
        [350,'align:left'],[820,'align:right'],[820,'align:center']
    ]],
    ['overview','窗口总览','files',[
        [440,'show:overview'],[1100,'pick:network'],[730,'show:overview'],[1000,'pick:files']
    ]],
    ['workspace','切换工作区','files',[
        [420,'space:theme'],[890,'space:network'],[890,'space:files']
    ]],
    ['start','开始菜单与子菜单','files',[
        [370,'app:start'],[780,'page:start:apps'],[740,'page:start:root'],[700,'dismiss']
    ]],
    ['shelf','随手栏与固定','files',[
        [350,'app:shelf'],[800,'pin'],[850,'pin'],[700,'dismiss']
    ]],
    ['tray','Wi-Fi、蓝牙与音量','files',[
        [320,'show:wifi'],[990,'retract'],[400,'show:bluetooth'],[940,'retract'],
        [380,'show:volume'],[660,'level'],[650,'retract']
    ]],
    ['context','右键菜单','files',[
        [360,'show:context'],[840,'retract'],[450,'split-menu'],[870,'split:2:2'],[730,'display:list']
    ]],
    ['columns','逐级分栏','files',[
        [360,'display:columns'],[650,'page:files:trips'],[650,'page:files:coast'],
        [650,'select:files:coast-0'],[810,'back'],[650,'back']
    ]],
    ['views','视图与分屏','files',[
        [380,'display:tiles'],[730,'split:2:2'],[760,'split:2:1'],[760,'split:4:2'],
        [740,'split:5:3'],[820,'display:list']
    ]],
    ['dialog','图片预览与对话框','files',[
        [370,'open:pictures-6'],[1040,'hide'],[530,'rename'],[960,'hide']
    ]],
    ['settings','设置与勾选','theme',[
        [380,'check:large'],[700,'check:large'],[620,'page:theme:track'],
        [800,'page:theme:rules'],[760,'page:theme:desktop']
    ]],
    ['network','设备与节点','network',[
        [320,'select:network:nas'],[650,'info:network:nas'],[900,'hide'],
        [470,'app:proxy'],[700,'switch:sg'],[600,'latency']
    ]],
    ['notice','通知与操作反馈','network',[
        [350,'copy:studio'],[1100,'clear-message'],[440,'show:notice'],[1240,'retract']
    ]],
    ['wall','切换壁纸','theme',[
        [450,'wall:1'],[1050,'wall:2'],[1050,'wall:0']
    ]],
    ['lock','锁屏与返回桌面','files',[
        [450,'show:lock'],[1250,'retract']
    ]]
]

function miniature(app) {
    return `<div class="mini-window" inert>${frame(app,false)}</div>`
}
function flyoutBody(kind) {
    const heading=(title,img)=>`<div class="flyout-title">${icon(img,21)}<b>${t(title)}</b></div>`
    if(wholeStudy&&kind!=='task'&&kind!=='context') return studyFlyout(kind)
    if(kind==='task') return heading(appTitle(state.base),appIcon(state.base))+miniature(state.base)
    if(kind==='overview') {
        const entries=['files','network','theme'].map(app=>`<div class="overview-item" data-app="${app}" aria-current="${state.base===app}">
            ${miniature(app)}<b>${icon(app,20)}${appTitle(app)}</b></div>`)
        return entries.join('')
    }
    if(kind==='lock') return `<time>10:24</time><div>${avatar()} Guest ${icon('lock',21)}</div>`
    if(kind==='notice') return heading('网上邻居','network')+`<div class="flyout-body">${icon('laptop',36)}
        <span><b>studio</b><small>${t('设备已连接')} · 100.80.0.2</small></span></div>`
    if(kind==='context') return fileActions()
    if(kind==='volume') return heading('音量','speaker')+
        `<div class="flyout-body">${icon('speaker',22)}<span class="level-track"><i></i></span><output>42%</output></div>`
    const wifi=kind==='wifi'
    const devices=wifi?['Studio 5G','Luna Guest','Workshop']:['Studio Audio','MX Keys','Pixel 9']
    return heading(wifi?'Wi-Fi':'蓝牙',wifi?'router':'phone')+
        `<div class="flyout-body">${devices.map((name,i)=>`<div>${icon(wifi?'signal':['speaker','keys','phone'][i],21)}
            <span>${name}</span>${i?'':`<small>${t('已连接')}</small>`}</div>`).join('')}</div>`
}

function showFlyout(kind,point) {
    const area=$('.workarea')
    const el=document.createElement('aside')
    el.className='motion-flyout fly-'+kind
    el.dataset.surface=({wifi:'tray',bluetooth:'tray',volume:'tray',context:'dialog',overview:'window'})[kind]||kind
    el.innerHTML=flyoutBody(kind)
    if(kind==='lock') el.style.backgroundImage=`linear-gradient(#113a7280,#00184c99),url(${wall()})`
    area.append(el)
    const anchor=kind==='task'?$('.task'):kind==='context'?fileTarget('.file-tile[aria-pressed=true]'):$('.tray')
    const source=point||motion.center(anchor)
    if(kind==='context') {
        const bounds=area.getBoundingClientRect()
        el.style.left=Math.max(1,Math.min(source.x-bounds.x,area.clientWidth-el.offsetWidth-4))+'px'
        el.style.top=Math.max(1,Math.min(source.y-bounds.y,area.clientHeight-el.offsetHeight-4))+'px'
    }
    if(kind==='task') {
        el.setAttribute('aria-hidden','true')
        el.style.left=Math.max(0,Math.min(anchor.offsetLeft,area.clientWidth-el.offsetWidth))+'px'
    }
    for(const item of el.querySelectorAll('.mini-window')) {
        item.firstElementChild.removeAttribute('style')
        item.style.setProperty('--mini-scale',item.clientWidth/904)
    }
    if(zoomStudy) {
        let origin=anchor?.getBoundingClientRect()
        if(kind==='context') origin=new DOMRect(source.x,source.y,2,2)
        if(kind==='overview') origin=$('.task')?.getBoundingClientRect()
        if(wholeStudy&&point?.width) origin=point
        motion.surface(el,el.dataset.surface,true,1,origin)
    } else motion.surface(el,el.dataset.surface,true,1,kind==='overview'||kind==='lock'?null:source)
    return el
}
function dismissFlyout() {
    const el=$('.motion-flyout:not([data-leaving])')
    if(!el) return
    if(zoomStudy) motion.settle(true,el)
    motion.removeAfter(el,motion.surface(el,el.dataset.surface,false))
}
function bindFlyouts() {
    let hover
    stage.addEventListener('pointerover',event=>{
        const task=event.target.closest('.task')
        if(!task||task.contains(event.relatedTarget)||event.pointerType==='touch') return
        hover=setTimeout(()=>{
            if(task.isConnected&&task.matches(':hover')&&!review.busy()&&!$('.motion-flyout')) showFlyout('task')
        },350)
    })
    stage.addEventListener('pointerout',event=>{
        const task=event.target.closest('.task')
        if(!task||task.contains(event.relatedTarget)) return
        clearTimeout(hover)
        if(!review.busy()&&$('.fly-task')) dismissFlyout()
    })
    stage.addEventListener('contextmenu',event=>{
        const item=event.target.closest('.file-tile[data-cmd^="select:files:"]')
        if(!item||review.busy()||item.closest('[inert]')) return
        event.preventDefault()
        const pane=item.closest('.file-pane')
        if(item.getAttribute('aria-pressed')!=='true'||pane&&!pane.classList.contains('active')) item.click()
        $('.fly-context')?.remove()
        const pointer=event.button===2?{x:event.clientX,y:event.clientY}:null
        const menu=showFlyout('context',pointer)
        if(!pointer) menu.querySelector('button')?.focus({preventScroll:true})
    })
    document.addEventListener('click',()=>{
        if(!review.busy()&&$('.fly-context')) dismissFlyout()
    })
}
function sceneAction(cmd) {
    const [act,value]=cmd.split(':')
    if(act==='show') return showFlyout(value)
    if(act==='retract') return dismissFlyout()
    if(act==='clear-message') return clearMessage()
    if(act==='check') {
        const selector=`[data-field="${fieldKey('theme','desktop','使用大图标')}"]`
        return $(selector).click()
    }
    if(act==='level') {
        const track=$('.level-track')
        track.classList.add('louder')
        $('.fly-volume output').textContent='68%'
        const knob=track.firstElementChild
        motion.play(knob,[{translate:`${-track.clientWidth*.26}px 0`},{translate:'0 0'}],motion.style.small)
        return
    }
    if(act==='align') {
        const el=$('.workarea>.frame')
        const from=el.getBoundingClientRect()
        el.dataset.align=value
        motion.resize(el,from,el.getBoundingClientRect())
        return
    }
    if(act==='space'||act==='pick') {
        activate(value)
        render('',true,act==='space'?'workspace':cmd)
        return
    }
    run(cmd,{detail:1})
}
