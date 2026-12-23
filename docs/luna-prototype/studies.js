// Review controls live outside the desktop. Each preset uses the very same document and state.
const studies={
    K1:{name:'柔光',slideIn:165,slideOut:125,note:'标准行距，浅蓝选区。双行明细和文件大小一起看，适合日常浏览。'},
    K2:{name:'清锐',slideIn:145,slideOut:110,note:'收紧行距，加深选区边线。菜单快一拍，适合连续处理文件。'},
    K3:{name:'舒展',slideIn:180,slideOut:135,note:'放宽间距，选区留出圆角。较大的点击区域方便触控和长时间阅读。'}
}
const studyTools={}
const studyActions={}
const studyShortcuts=[]
function addTool(key,title,img,pages,view) {
    if(!wholeStudy) return
    apps[key]=title
    sections[key]=pages
    railGroups[key]=[[title,pages.map(([id])=>id)]]
    studyTools[key]={img,view}
    startTargets[key]=[title,img,'app:'+key]
    if(!startGroups.apps.includes(key)) startGroups.apps.push(key)
}
function appIcon(key) {
    return studyTools[key]?.img||key
}
function toolWindow(app,id) {
    const {body,actions='',head=''}=studyTools[app].view(id)
    return `<div class="split split-${app}">${navigation(app)}<section class="pane">
        <header class="pane-head"><h2>${t(section(app,id)[1])}</h2>${head}</header>
        <div class="content scroll" data-section="${id}">${body}</div>
        ${actions?`<div class="selection-bar tool-bar">${actions}</div>`:''}</section></div>`
}
function studyFields(app,id,...fields) {
    return fields.map(entry=>field(app,id,entry)).join('')
}
function studyValue(app,id,label,initial) {
    return state.settings[fieldKey(app,id,label)]??initial
}
function detailRow(name,value) {
    return `<div class="detail-row"><span>${t(name)}</span><strong>${escapeText(t(value))}</strong></div>`
}
function itemRow(cmd,img,name,detail='',status='',active=null) {
    return btn(cmd,icon(img,30)+`<span>${escapeText(t(name))}${detail?`<small>${escapeText(t(detail))}</small>`:''}</span>`+
        (status?`<small>${escapeText(t(status))}</small>`:active===null?'<i class="chevron"></i>':''),
        'item-row','',active)
}
function destinations() {
    const groups=Object.keys(apps).map(key=>{
        if(panel(key)) return [apps[key],[[apps[key],key,'app:'+key]],key]
        return [apps[key],sections[key].map(([id,title,img])=>[title,img,'page:'+key+':'+id]),appIcon(key)]
    })
    return [...groups,...studyShortcuts]
}
function pageDirectory(filter='') {
    const term=filter.trim().toLowerCase()
    const matches=destinations().map(([group,items],index)=>{
        const links=items.filter(([name,,cmd])=>[group,name,cmd].some(s=>t(s).toLowerCase().includes(term)))
        if(!links.length) return ''
        return `<section data-section-index="${index}"><h3>${t(group)}</h3><div>${links.map(([name,img,cmd])=>
            btn(cmd,icon(img,22)+`<span>${t(name)}</span>`,'directory-link')).join('')}</div></section>`
    })
    return matches.join('')||empty()
}
function showDirectory() {
    const groups=destinations().map(([group,links,img],i)=>`<button type="button" data-jump="${i}" class="rail-link">
        ${icon(img||links[0][1],19)}<span>${t(group)}</span></button>`)
    popup('全部页面',`<div class="finder">${icon('lens',18)}<input type="search" data-directory
        placeholder="${t('搜索页面')}" aria-label="${t('搜索页面')}" autocomplete="off"></div>
        <div class="page-browser"><nav class="scroll">${groups.join('')}</nav>
            <div class="catalog scroll">${pageDirectory()}</div></div>`,'')
    dialog.querySelector('[data-directory]').focus()
}
function createStudyReview() {
    const root=document.documentElement
    root.classList.add('motion-review','full-study')
    let selected=Object.hasOwn(studies,params.get('study'))?params.get('study'):'K1'
    const footer=document.querySelector('#variants')
    function update() {
        root.dataset.study=selected
        document.title='Omarchy XP · '+selected+' · '+t(apps[state.app])
        const style=studies[selected]
        motion.style={...zoomStyles[0],...style}
        const choices=Object.entries(studies).map(([id,item])=>
            btn('study:'+id,`<b>${id}</b> ${t(item.name)}`,'study-choice',item.note,id===selected)).join('')
        const speeds=[['1','1×'],['0.5','0.5×'],['0.25','0.25×'],['0','减少动画']]
        footer.innerHTML=`<nav aria-label="${t('方案对照')}">${choices}</nav>
            <div class="study-note"><b>${t(style.note)}</b><small>${t('展开')} 245 ms　${t('滑入')} ${style.slideIn} ms　${t('收起')} ${style.slideOut} ms</small></div>
            <div class="study-play">${quick('replay-window','play','重播窗口动画')}
            <select data-speed aria-label="${t('播放速度')}">${options(speeds,motion.reduced?0:motion.rate)}</select>
            ${quick('reset-demo','back','重置预览')}</div>`
    }
    function locationParams() {
        const app=state.app
        return {study:selected,app,lang:state.lang,...(!panel(app)?{page:page(app)}:{})}
    }
    function choose(id) {
        selected=id
        update()
        setLocation()
        if(!dialog.open&&!document.activeElement.matches('textarea,input,select')) {
            footer.querySelector('[aria-pressed=true]')?.focus({preventScroll:true})
        }
    }
    function init() {
        bindFlyouts()
        const app=params.get('app'), id=params.get('page')
        if(studyTools[app]) activate(app)
        if(!panel(state.app)&&sections[state.app].some(([key])=>key===id)) navigate(state.app,id)
        dialog.addEventListener('click',event=>{
            const button=event.target.closest('[data-jump]')
            if(!button) return
            const section=dialog.querySelector('[data-section-index="'+button.dataset.jump+'"]')
            section.scrollIntoView({block:'start'})
            section.querySelector('button').focus({preventScroll:true})
        })
        dialog.addEventListener('input',event=>{
            if(event.target.hasAttribute('data-directory')) {
                dialog.querySelector('.page-browser nav').hidden=!!event.target.value.trim()
                dialog.querySelector('.catalog').innerHTML=pageDirectory(event.target.value)
                dialog.querySelector('.catalog').scrollTop=0
            }
        })
        document.addEventListener('change',event=>{
            if(event.target.hasAttribute('data-speed')) {
                const speed=Number(event.target.value)
                motion.reduced=!speed
                motion.rate=speed||1
            }
        })
        motion.preference.addEventListener('change',event=>{motion.reduced=event.matches;update()})
        document.addEventListener('visibilitychange',()=>{if(document.hidden) motion.settle()})
        window.addEventListener('resize',()=>motion.settle())
        initSurfaces()
    }
    function keyboard(event) {
        const {key,target}=event
        if(event.altKey&&['1','2','3'].includes(key)) {
            event.preventDefault()
            choose('K'+key)
            return true
        }
        if(dialog.open) {
            if(target.hasAttribute('data-directory')&&['ArrowDown','ArrowUp','Enter'].includes(key)) {
                moveInList(event,[...dialog.querySelectorAll('.directory-link')])
            }
            return true
        }
        if(key==='Escape'&&$('.motion-flyout')) {dismissFlyout();return true}
        if((event.ctrlKey||event.metaKey)&&key==='k') {
            event.preventDefault()
            run('directory')
            return true
        }
        return false
    }
    function topControls() {
        return btn('directory',icon('apps',19)+`<span>${t('全部页面')}</span>`,'small all-pages','全部页面')+languageSelect()
    }
    return {init,update,locationParams,choose,keyboard,topControls,busy:()=>false}
}

function runStudy(cmd,action,a,b,event) {
    if(action==='study') {review.choose(a);return true}
    if(action==='directory') {showDirectory();return true}
    if(action==='replay-window') {
        const kind=state.app==='start'?'start':state.app==='shelf'?'shelf':'window'
        const el=$(kind==='start'?'.start-menu':kind==='shelf'?'.shelf':'.workarea>.frame')
        if(!el) run(state.minimized?'task':'app:'+state.base)
        else {
            motion.settle()
            const icon=$('.shortcut[data-cmd="app:'+state.base+'"]')
            motion.surface(el,kind,true,1,sourceBounds(icon)||$('.task')?.getBoundingClientRect())
        }
        return true
    }
    const handler=studyActions[action]
    if(!handler) return false
    handler(a,b,event)
    return true
}
