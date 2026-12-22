const $ = selector=>document.querySelector(selector)
const stage=$('#stage')
const dialog=$('#details')
const panel=app=>app==='shelf'||app==='start'
function appTitle(app) {
    return app==='theme'?'Omarchy XP '+t('主题设置'):t(apps[app])
}
function setLocation() {
    const url=new URL(location.href)
    url.search=new URLSearchParams({variant:state.variant,app:state.app,lang:state.lang,view:state.mode})
    try { history.replaceState(null,'',url) } catch { /* A local file may have an opaque origin. */ }
}
function tabName(app) {
    const short={theme:'Theme',files:'Files',network:'Network',proxy:'Proxy',shelf:'Shelf',start:'Start'}
    const full=t(apps[app])
    if(state.lang!=='en') return `<span>${full}</span>`
    return `<span class="full-name">${full}</span><span class="short-name">${short[app]}</span>`
}
function appBar() {
    const logo=`<div class="brand">${icon('omarchy',28)}<b>Omarchy</b><em>xp</em></div>`
    const tabs=names.map(app=>btn('app:'+app,tabName(app),'app',apps[app],app===state.app)).join('')
    return logo+`<nav class="app-nav">${tabs}</nav><div class="views">
        ${btn('view:compare',icon('window',21)+`<span>${t('方案对照')}</span>`,'small','方案对照',state.mode==='compare')}
        ${btn('view:icons',icon('palette',21)+`<span>${t('图标图鉴')}</span>`,'small','图标图鉴',state.mode==='icons')}
        ${languageSelect()}</div>`
}
function switcher() {
    const [name,desc,family,why]=variants[state.variant]
    const buttons=letters.map(key=>btn('variant:'+key,key,'choice',variants[key][0],state.variant===key)).join('')
    const arrows=`<nav class="letters">${btn('cycle:-1','‹','arrow','上一套')}${buttons}${btn('cycle:1','›','arrow','下一套')}</nav>`
    const isIcons=state.mode==='icons'
    return arrows+`<div class="rationale"><strong>${state.variant} · ${t(isIcons?family:name)}</strong>
        <span>${t(isIcons?why:desc)}</span></div>`+
        btn('reset-demo',icon('back',19),'small reset','重置预览')
}
function frame(app,inactive) {
    const a=appTitle(app)
    const title=`<div class="caption" data-drag>${icon(app,20)}<b>${a}</b>
        ${btn('min','','win-btn min','最小化')}${btn('max','',state.maximized?'win-btn restore':'win-btn max',state.maximized?'还原':'最大化')}
        ${btn('close','','win-btn close','关闭')}</div>`
    return `<article ${inactive?'inert':''} class="frame ${app} ${inactive?'inactive':''} ${state.maximized?'maximized':''}" aria-label="${a}">
        ${title}<div class="client">${layout(app)}</div></article>`
}
function taskbar() {
    const app=state.base
    return `<div class="taskbar">
        ${btn('app:start',icon('omarchy',27)+t('开始'),'green','',state.app==='start')}
        ${!state.closed&&(!panel(state.app)||state.overlay)?btn('task',icon(app,19)+`<span>${appTitle(app)}</span>`,'task','',!state.minimized&&!panel(state.app)):''}
        <div class="tray">${quick('app:shelf','shelf','随手栏')}${quick('app:network','network','网上邻居')}
            ${quick('page:theme:sounds','speaker','开始菜单和声音')}<time>10:24</time></div>
        </div>`
}
function desktop() {
    const show=state.settings[fieldKey('theme','desktop','显示桌面图标')]!==false
    const size=state.settings[fieldKey('theme','desktop','使用大图标')]?51:41
    const shortcuts=['files','network','proxy','shelf','theme'].map(app=>
        btn('app:'+app,icon(app,size)+`<span>${t(apps[app])}</span>`,'shortcut')).join('')
    return `<div class="desktop v${state.variant}" style="background-image:url(${wall()})">
        <div class="workarea ${panel(state.app)?'under-'+state.app:''}">
        ${show?`<div class="shortcuts">${shortcuts}</div>${btn('page:files:bin',icon('bin',size)+t('回收站'),'shortcut trash')}`:''}
        ${!state.minimized&&!state.closed&&(!panel(state.app)||state.overlay)?frame(state.base,panel(state.app)):''}
        ${state.app==='start'?startMenu():state.app==='shelf'?shelf():''}</div>
        ${taskbar()}</div>`
}
function compare() {
    const saved=state.variant
    const rows=letters.map(key=>{
        state.variant=key
        return `<section class="sample">${btn('choose:'+key,`<strong>${key} · ${t(variants[key][0])}</strong>
            ${icon('next',20)}`,'sample-title','',key===saved)}
            <div class="scaled" data-preview="${key}"><div class="mock" inert>${desktop()}</div></div>
            <p>${t(variants[key][1])}</p></section>`
    })
    state.variant=saved
    const app=state.app
    const pages=[['','首页'],...sections[app]]
    return `<div class="comparison"><div class="compare-tools">
        <label>${t(apps[app])} <select data-compare>${options(pages,state.pages[app]||'')}</select></label>
        </div><div class="gallery scroll"><div class="samples">${rows.join('')}</div></div></div>`
}
function iconsView() {
    const sizes=[16,24,32,48,64]
    return `<div class="gallery scroll"><div class="icon-list"><div class="sizes">
        ${sizes.map(n=>btn('size:'+n,n+' px','cmd','',state.iconSize===n)).join('')}</div>
        <div class="icon-row labels"><b>${t('图标图鉴')}</b>${names.map(app=>'<b>'+tabName(app)+'</b>').join('')}</div>
        ${letters.map(key=>btn('choose:'+key,`<span><b>${key} · ${t(variants[key][2])}</b><small>${t(variants[key][3])}</small></span>`+
            names.map(name=>icon(name,state.iconSize,key)).join(''),'icon-row',variants[key][0],key===state.variant)).join('')}</div></div>`
}
function scaleSamples() {
    if(state.mode!=='compare') return
    document.querySelectorAll('.scaled').forEach(el=>el.style.setProperty('--zoom',el.clientWidth/1200))
}
const initial=structuredClone(state)
function render(focus='',move=false) {
    const previous=document.activeElement
    const keyboard=previous?.matches(':focus-visible')
    const find=previous?.dataset.find
    const pos=previous?.selectionStart
    const origin=previous?.dataset.cmd
    const offsets=new Map()
    const disclosed=move?[]:Array.from(stage.querySelectorAll('details'),part=>part.open)
    if(!move) document.querySelectorAll('.scroll,.app-nav').forEach((part,i)=>{
        offsets.set(i,[part.scrollTop,part.scrollLeft])
    })
    document.documentElement.lang=state.lang
    document.title='Omarchy XP · '+t('布局预览')+' '+state.variant+' · '+t(apps[state.app])
    $('#apps').innerHTML=appBar()
    $('#variants').innerHTML=switcher()
    stage.innerHTML=state.mode==='icons'?iconsView():state.mode==='compare'?compare():desktop()
    scaleSamples()
    stage.querySelectorAll('details').forEach((part,i)=>part.open=!!disclosed[i])
    document.querySelectorAll('.scroll,.app-nav').forEach((part,i)=>{
        if(offsets.has(i)) [part.scrollTop,part.scrollLeft]=offsets.get(i)
    })
    if(find&&!move) {
        const input=$(`[data-find="${find}"]`)
        input?.focus({preventScroll:true})
        if(input) input.setSelectionRange(pos,pos)
    } else if(focus) {
        const target=$(focus)
        if(target?.dataset.field) {
            const group=target.closest('details')
            if(group) group.open=true
            target.scrollIntoView({block:'nearest'})
        }
        target?.focus({preventScroll:true})
    } else if(origin&&keyboard) {
        $(`[data-cmd="${CSS.escape(origin)}"]`)?.focus({preventScroll:true})
    }
    if(move&&state.mode!=='demo') {
        const target=state.mode==='compare'?$('.sample-title[aria-pressed=true]'):$('.icon-row[aria-pressed=true]')
        if(target) {
            const entry=target.closest('.sample')||target
            const gallery=target.closest('.gallery')
            const offset=entry.getBoundingClientRect().top-gallery.getBoundingClientRect().top
            if(offset>gallery.clientHeight/2) gallery.scrollTop=offset-(state.mode==='icons'?76:12)
        }
    }
    if(move&&state.mode==='demo') document.querySelectorAll('.app-nav,.picks').forEach(nav=>{
        const el=nav.querySelector('[aria-pressed=true]')
        if(el) el.scrollIntoView({block:'nearest',inline:'nearest'})
    })
    setLocation()
}
let feedbackTimer
function notify(message) {
    const el=$('#feedback')
    el.textContent=t(message)
    clearTimeout(feedbackTimer)
    feedbackTimer=setTimeout(()=>el.textContent='',2400)
}
function popup(title,body) {
    dialog.innerHTML=`<div class="caption"><b>${escapeText(t(title))}</b>${btn('hide','','win-btn close','关闭')}</div>
        <div class="dialog-body scroll">${body}</div>${foot(command('hide','关闭'))}`
    if(!dialog.open) dialog.showModal()
}
function previewNotice(name) {
    const title=startTargets[name]?.[0]||name
    popup(title,`<div class="sample-message">${icon(startTargets[name]?.[1]||'help',38)}${t('这是布局预览，系统操作仅作演示。')}</div>`)
}
function activate(app,overlay=false) {
    state.browse=''
    state.query['find-'+app]=''
    if(panel(app)) {
        if(app==='start') state.pages.start=undefined
        state.app=state.app===app?state.base:app
        state.overlay=overlay
    } else {
        state.app=state.base=app
        state.closed=state.minimized=false
    }
}
function navigate(app,id) {
    if(app==='files'&&state.pages.files!==id) {
        state.future=[]
        if(id) state.history.push(state.pages.files)
        else state.history=[]
    }
    state.query['find-'+app]=''
    state.browse=''
    state.pages[app]=id
    if(id&&app!=='start') remember(app,id)
    if(app!==state.app) activate(app)
}
function choosePane(app,id,other) {
    const current=other?state.second:state.first
    const opposite=other?state.first:state.second
    const initial=sections[app][0][0]
    if((opposite[app]||initial)===id) opposite[app]=current[app]||initial
    current[app]=id
}
function changeVariant(key,keepPage=false) {
    if(!keepPage&&state.mode==='demo') navigate(state.app,undefined)
    state.variant=key
    state.fold={}
    state.browse=''
    state.query={}
}
function openFile(id) {
    if(section('files',id)) {
        navigate('files',id)
        return
    }
    remember('files',id)
    const [folder,index]=id.split('-')
    const [,name,img,size]=filesIn(folder)[index]
    const content=folder==='pictures'?`<img class="full-photo" src="${wall(+index)}" alt="">${command('wall:'+index,'设为桌面壁纸')}`:
        `<div class="inspector">${icon(img,56)}<h2>${name}</h2>${size}</div>`
    popup(name,content+command('stash:'+id,'加入随手栏','shelf'))
}
function commitFields(action,app,id) {
    const prefix=app+'.'+id+'.'
    if(action==='reset') {
        for(const k of Object.keys(state.settings)) if(k.startsWith(prefix)) delete state.settings[k]
        if(app==='theme'&&id==='desktop') state.wallpaper=0
    }
    for(const [key,val] of Object.entries(state.draft)) {
        if(!key.startsWith(prefix)) continue
        if(action==='apply') state.settings[key]=val
        delete state.draft[key]
    }
    notify(action==='apply'?'已应用到预览':action==='reset'?'已恢复默认值':'已取消')
}
function toggle(list,key) {
    if(list.includes(key)) list.splice(list.indexOf(key),1)
    else list.push(key)
}
function run(cmd) {
    const [action,a,b]=cmd.split(':')
    let move=true, focus=''
    const searchText=state.query['find-'+state.app]?.trim().toLowerCase()
    if(dialog.open) dialog.close()
    switch(action) {
        case 'hide': return
        case 'app':
            if(state.mode==='demo'&&state.app===a&&!panel(a)&&!state.closed&&!state.minimized) navigate(a,undefined)
            else if(state.mode==='demo') activate(a)
            else {
                if(state.app!==a) activate(a)
                if(state.mode==='icons') state.mode='demo'
            }
            break
        case 'page': {
            navigate(a,b)
            if(searchText) {
                const label=fieldsOf(a,b).find(key=>t(key).toLowerCase().includes(searchText))
                if(label) focus=`[data-field="${CSS.escape(fieldKey(a,b,label))}"]`
            }
            break
        }
        case 'browse': case 'find':
            state.query['find-'+a]=''
            state.browse=a
            if(action==='find') focus=`[data-find="find-${a}"]`
            break
        case 'leave-browse': state.query['find-'+state.app]=''; state.browse=''; break
        case 'segment': state.segment[a]=b; break
        case 'fold': state.fold[a]=state.fold[a]===b?'':b; move=false; break
        case 'home': navigate(a,undefined); break
        case 'variant': changeVariant(a); break
        case 'cycle': changeVariant(letters[(letters.indexOf(state.variant)+Number(a)+10)%10]); break
        case 'choose': changeVariant(a,true); state.mode='demo'; break
        case 'view':
            state.mode=state.mode===a?'demo':a
            state.browse=''
            if(state.mode==='compare') {
                state.closed=state.minimized=false
            }
            break
        case 'size': state.iconSize=+a; move=false; break
        case 'reset-demo': {
            const {lang,variant,app,base,mode}=state
            Object.assign(state,structuredClone(initial),{lang,variant,app,base,mode})
            state.stopped=[]
            notify('已重置预览')
            break
        }
        case 'dismiss': state.app=state.base; state.pinned=false; state.browse=''; break
        case 'close': state.closed=true; state.app=state.base; break
        case 'max': state.maximized=!state.maximized; move=false; break
        case 'min': state.minimized=true; break
        case 'task': state.minimized=state.app===state.base&&!state.minimized; state.app=state.base; break
        case 'select': state.selected[a]=b; move=false; break
        case 'list': state.showList=!state.showList; break
        case 'favorite': toggle(state.favorite,a); move=false; notify('收藏夹已更新'); break
        case 'open': openFile(a); if(dialog.open) return; break
        case 'back': case 'forward': {
            const source=action==='back'?state.history:state.future
            const target=action==='back'?state.future:state.history
            if(!source.length) return
            target.push(state.pages.files)
            state.pages.files=source.pop()
            state.browse=''
            state.query['find-files']=''
            break
        }
        case 'connect-drive':
            return popup('连接网络驱动器',groupBox('地址','<input aria-label="SMB" type="text" value="smb://studio/">')+command('page:files:nas','连接'))
        case 'wall': state.wallpaper=+a; remember('theme','desktop'); move=false; break
        case 'apply': case 'cancel': case 'reset': commitFields(action,a,b); move=false; break
        case 'connect': state.connected=!state.connected; state.browse=''; break
        case 'ping': return notify(peers.find(r=>r[0]===a)[5]==='离线'?'设备已离线':'连接正常')
        case 'info': {
            remember(a,b)
            const r=entry(a,b)
            return popup(r[1],objectDetails(a,r,false)+`<div class="actions">${selectionTools(a,r)}</div>`)
        }
        case 'copy':
            remember('network',a)
            state.clipboard=peers.find(r=>r[0]===a)[3]
            if(!state.copied.includes(state.clipboard)) state.copied.push(state.clipboard)
            return notify(t('已复制到预览剪贴板')+' · '+state.clipboard)
        case 'latency': state.measured=!state.measured; notify('测速完成'); move=false; break
        case 'switch': remember('proxy',a); state.node=a; state.selected.proxy=a; notify('已切换节点'); move=false; break
        case 'refresh': return notify('已刷新预览')
        case 'stop': (state.stopped??=[]).push(+a); move=false; break
        case 'tool': return popup('Tailscale',peers.map(r=>`<p>${r[3]}　${r[1]}　${t(r[5])}</p>`).join(''))
        case 'yaml': return popup('载入 YAML','<pre>mixed-port: 7890\nmode: rule\nipv6: true</pre>'+command('sample:Mihomo','替换运行配置'))
        case 'pin': state.pinned=!state.pinned; move=false; break
        case 'add-note': remember('shelf','notes'); state.note=state.notes.push('')-1; focus='[data-notepad]'; break
        case 'star': toggle(state.starred,+a); move=false; break
        case 'stars': state.starredOnly=!state.starredOnly; move=false; break
        case 'clip': state.clipboard=clipboardItems()[a]; return notify('已复制到预览剪贴板')
        case 'stash': {
            const [folder,index]=a.split('-')
            const name=filesIn(folder)[index][1]
            if(!state.files.includes(name)) state.files.push(name)
            state.pages.shelf='temp'
            state.browse=''
            state.app='shelf'
            break
        }
        case 'remove': state.files.splice(+a,1); move=false; break
        case 'sync': return previewNotice('Tailscale')
        case 'sample': return previewNotice(a)
    }
    if(move&&!focus&&state.mode==='demo'&&!state.browse&&(state.variant==='F'||state.app==='start'))
        focus=`[data-find="find-${state.app}"]`
    render(focus,move)
}
document.addEventListener('click',event=>{
    const target=event.target
    const preview=target.closest('[data-preview]')
    if(preview) return run('choose:'+preview.dataset.preview)
    const command=target.closest('[data-cmd]')
    if(command) {
        const cmd=command.dataset.cmd
        if(command.closest('.paired')&&state.app==='files'&&cmd.startsWith('open:')&&section('files',cmd.slice(5))) {
            choosePane('files',cmd.slice(5),!!command.closest('.paired:nth-child(2)'))
            return render('',true)
        }
        if(command.closest('.start-menu')) {
            const launch=Object.keys(startTargets).find(key=>startTargets[key][2]===cmd)
            if(launch) remember('start',launch)
        }
        if(command.closest('.taskbar,.shortcuts')&&cmd.startsWith('app:')&&panel(cmd.slice(4))) {
            activate(cmd.slice(4),true)
            return render('[data-find="find-start"]',true)
        }
        return run(cmd)
    }
    if(target.closest('.workarea')&&!target.closest('.start-menu,.shelf')&&panel(state.app)&&!(state.app==='shelf'&&state.pinned)) run('dismiss')
})
document.addEventListener('dblclick',event=>{
    if(event.target.closest('[data-drag]')) return run('max')
    const cmd=event.target.closest('[data-cmd]')?.dataset.cmd||''
    if(cmd.startsWith('select:network:')) run(cmd.replace('select:','info:'))
    if(cmd.startsWith('select:proxy:')) run(cmd.replace('select:proxy:','switch:'))
})
document.addEventListener('compositionend',event=>{
    if(event.target.dataset.find) {
        state.query[event.target.dataset.find]=event.target.value
        render()
    }
})
document.addEventListener('input',event=>{
    const el=event.target
    if(el.hasAttribute('data-notepad')) {
        state.notes[state.note]=el.value
        remember('shelf','notes')
    }
    if(el.dataset.find) {
        state.query[el.dataset.find]=el.value
        if(!event.isComposing) render()
    }
    if(el.dataset.field) {
        const key=el.dataset.field
        const [app,id]=key.split('.')
        remember(app,id)
        const value=el.type==='checkbox'?el.checked:el.value
        if(deferred(app,id)) state.draft[key]=value
        else state.settings[key]=value
        if(el.type==='range') {
            const out=el.nextElementSibling
            out.textContent=value+' '+out.textContent.split(' ')[1]
        }
        const save=el.closest('.sheet,.paired,.touch-content')?.querySelector('.save-actions')
        if(save) save.hidden=false
    }
})
document.addEventListener('change',event=>{
    const el=event.target
    if(el.hasAttribute('data-compare')) {
        navigate(state.app,el.value||undefined)
        render('',true)
        return
    }
    if(el.dataset.page) {
        choosePane(el.dataset.page,el.value,el.dataset.other==='1')
        render('',true)
        return
    }
    if(el.hasAttribute('data-language')) state.lang=el.value
    else if(el.hasAttribute('data-proxy-mode')) state.settings[fieldKey('proxy','general','代理模式')]=el.value
    else if(el.hasAttribute('data-note')) state.note=+el.value
    else if(el.hasAttribute('data-status')) state.statusFilter=el.value
    else if(el.hasAttribute('data-task')) toggle(state.done,+el.dataset.task)
    else if(el.hasAttribute('data-field')) {
        if(!el.dataset.field.startsWith('theme.desktop.')) return
    } else if(el.hasAttribute('data-notepad')) {
        const label=noteValue().split('\n')[0]||t('未命名')
        document.querySelectorAll('[data-note]').forEach(s=>s.selectedOptions[0].textContent=label)
        return
    } else return
    const focus=el.dataset.field ? `[data-field="${el.dataset.field}"]` : ''
    render(focus)
})
document.addEventListener('submit',event=>{
    event.preventDefault()
    const value=event.target.elements.task.value.trim()
    if(value) {
        state.tasks.push(value)
        remember('shelf','tasks')
    }
    render('[data-add] input')
})
stage.addEventListener('dragover',event=>event.preventDefault())
stage.addEventListener('drop',event=>{
    event.preventDefault()
    if(!event.target.closest('[data-drop]')) return
    state.files.push(...Array.from(event.dataTransfer.files,file=>file.name))
    render()
})
document.addEventListener('keydown',event=>{
    if(dialog.open||event.isComposing) return
    const el=event.target
    const key=event.key
    if(key==='Escape') {
        if(el.dataset.find&&el.value) {
            el.value=''
            el.dispatchEvent(new Event('input',{bubbles:true}))
        } else if(state.mode!=='demo') run('view:'+state.mode)
        else if(state.browse) run('leave-browse')
        else if(state.pages[state.app]) run('home:'+state.app)
        else if(panel(state.app)) run('dismiss')
        else if(state.maximized) run('max')
        return
    }
    if((event.ctrlKey||event.metaKey)&&['f','k'].includes(key)&&state.mode==='demo') {
        const input=stage.querySelector(panel(state.app)?'.start-menu input,.shelf input[type=search]':'input[type=search]')
        if(input) {event.preventDefault(); input.focus(); input.select()}
        else if(!state.closed&&!state.minimized||panel(state.app)) {event.preventDefault(); run('find:'+state.app)}
        return
    }
    if(event.ctrlKey&&key==='s') {
        const save=stage.querySelector('.save-actions:not([hidden]) [data-cmd^="apply:"]')
        if(save) {event.preventDefault(); save.click()}
        return
    }
    if(event.altKey&&state.app==='files'&&state.mode==='demo'&&['ArrowLeft','ArrowRight'].includes(key)) {
        event.preventDefault()
        run(key==='ArrowLeft'?'back':'forward')
        return
    }
    if(event.ctrlKey||event.metaKey||event.altKey) return
    if(el.dataset.find&&['ArrowDown','ArrowUp','Enter'].includes(key)) {
        const container=el.closest('.start-menu,.shelf,.frame')
        const rows=Array.from(container.querySelectorAll('.results button,.record,.file-tile,.start-body .entry,.start-body .tile'))
        if(!rows.length) return
        event.preventDefault()
        const i=Math.max(0,rows.findIndex(x=>x.classList.contains('key-focus')))
        if(key==='Enter') return rows[i].click()
        const next=(i+(key==='ArrowDown'?1:-1)+rows.length)%rows.length
        rows.forEach((row,j)=>row.classList.toggle('key-focus',j===next))
        rows[next].scrollIntoView({block:'nearest'})
        return
    }
    if(el.matches('input,textarea,select,[contenteditable]')) return
    if(key==='ArrowRight'||key==='ArrowLeft') {
        event.preventDefault()
        run(key==='ArrowRight'?'cycle:1':'cycle:-1')
    }
})
stage.addEventListener('pointerdown',event=>{
    const bar=event.target.closest('[data-drag]')
    if(!bar||event.target.closest('button')||state.maximized||state.mode!=='demo') return
    const frame=bar.parentNode
    const area=frame.parentNode.getBoundingClientRect()
    const box=frame.getBoundingClientRect()
    const dx=event.clientX-box.left,dy=event.clientY-box.top
    bar.setPointerCapture(event.pointerId)
    bar.onpointermove=e=>{
        const clamp=(v,max)=>Math.max(0,Math.min(v,max))
        frame.style.left=clamp(e.clientX-dx-area.left,area.width-box.width)+'px'
        frame.style.top=clamp(e.clientY-dy-area.top,area.height-box.height)+'px'
        frame.style.transform='none'
    }
    bar.onlostpointercapture=()=>bar.onpointermove=null
})
window.addEventListener('resize',scaleSamples)
render(state.variant==='F'||state.app==='start'?'[data-find^="find-"]':'',true)
