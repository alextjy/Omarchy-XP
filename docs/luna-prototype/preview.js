const $ = selector=>document.querySelector(selector)
const stage=$('#stage')
const dialog=$('#details')
const panel=app=>app==='shelf'||app==='start'
function appTitle(app) {
    return app==='theme'?'Omarchy XP '+t('主题设置'):t(apps[app])
}
function setLocation() {
    const url=new URL(location.href)
    url.search=new URLSearchParams(review?review.locationParams():{variant:state.variant,app:state.app,lang:state.lang,view:state.mode})
    if(url.href===location.href) return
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
    const bar=logo+`<nav class="app-nav">${tabs}</nav><div class="views">`
    if(review) return bar+review.topControls()+'</div>'
    return bar+`
        ${btn('view:compare',icon('window',21)+`<span>${t('方案对照')}</span>`,'small','方案对照',state.mode==='compare')}
        ${btn('view:icons',icon('palette',21)+`<span>${t('图标图鉴')}</span>`,'small','图标图鉴',state.mode==='icons')}
        ${languageSelect()}</div>`
}
function switcher() {
    const [name,,family,why]=variants[state.variant]
    const buttons=letters.map(key=>btn('variant:'+key,key,'choice',variants[key][0],state.variant===key)).join('')
    const arrows=`<nav class="letters">${btn('cycle:-1','‹','arrow','上一套')}${buttons}${btn('cycle:1','›','arrow','下一套')}</nav>`
    const isIcons=state.mode==='icons'
    return arrows+`<div class="rationale"><strong>${state.variant} · ${t(isIcons?family:name)}</strong>
        <span>${isIcons?t(why):designNote(state.variant)}</span></div>`+
        btn('reset-demo',icon('back',19),'small reset','重置预览')
}
function frame(app,inactive) {
    const a=appTitle(app)
    const align=wholeStudy&&!state.maximized&&state.align?.[app]
    const position=state.maximized||align?null:state.positions[app]
    const style=position?`style="left:${position.x}%;top:${position.y}%;transform:translate(-${position.x}%,-${position.y}%)"`:''
    const title=`<div class="caption" data-drag>${icon(appIcon(app),20)}<b>${a}</b>
        ${btn('min','','win-btn min','最小化')}${btn('max','',state.maximized?'win-btn restore':'win-btn max',state.maximized?'还原':'最大化')}
        ${btn('close','','win-btn close','关闭')}</div>`
    return `<article ${align?'data-align="'+align+'"':''} ${inactive?'inert':''} ${style} class="frame ${app} ${inactive?'inactive':''} ${state.maximized?'maximized':''}" aria-label="${a}">
        ${title}<div class="client">${layout(app)}</div></article>`
}
function taskbar() {
    const app=state.base
    return `<div class="taskbar">
        ${btn('app:start',icon('omarchy',27)+t('开始'),'green','',state.app==='start')}
        ${!state.closed&&(!panel(state.app)||state.overlay)?btn('task',icon(appIcon(app),19)+`<span>${appTitle(app)}</span>`,'task','',!state.minimized&&!panel(state.app),`data-app="${app}"`):''}
        <div class="tray">${wholeStudy?studyTray():quick('app:shelf','shelf','随手栏')+quick('app:network','network','网上邻居')+
            quick('page:theme:sounds','speaker','开始菜单和声音')+'<time>10:24</time>'}</div>
        </div>`
}
function desktop() {
    const show=state.settings[fieldKey('theme','desktop','显示桌面图标')]!==false
    const size=state.settings[fieldKey('theme','desktop','使用大图标')]?49:36
    const shortcuts=(wholeStudy?desktopItems():[['files','我的电脑','app:files'],['pictures','图片','page:files:pictures'],['theme','主题设置','app:theme']])
        .map(([img,title,cmd])=>btn(cmd,icon(img,size)+`<span>${t(title)}</span>`,'shortcut')).join('')
    const dock=state.pinned
    const showWindow=!state.closed&&!state.minimized&&(!panel(state.app)||state.overlay||dock)
    const inactive=state.app==='start'||state.app==='shelf'&&!dock
    return `<div class="desktop v${state.variant} ${dock?'docked':''}" style="background-image:url(${wall()})">
        ${dock?shelf():''}
        <div class="workarea ${panel(state.app)?'under-'+state.app:''}">
        ${show?`<div class="shortcuts">${shortcuts}</div>${btn('page:files:bin',icon('bin',size)+t('回收站'),'shortcut trash')}`:''}
        ${wholeStudy?desktopWidgets():''}
        ${showWindow?frame(state.base,inactive):''}
        ${state.app==='start'?startMenu():state.app==='shelf'&&!dock?shelf():''}</div>
        ${taskbar()}</div>`
}
function compare() {
    const saved=state.variant
    const rows=letters.map(key=>{
        state.variant=key
        return `<section class="sample">${btn('choose:'+key,`<strong>${key} · ${t(variants[key][0])}</strong>
            ${icon('next',20)}`,'sample-title','',key===saved)}
            <div class="scaled" data-preview="${key}"><div class="mock" inert>${desktop()}</div></div>
            <p>${designNote(key)}</p></section>`
    })
    state.variant=saved
    const app=state.app
    const sectionsForPage=app==='files'&&subfolders[page(app)]
        ?[...sections.files,section('files',page(app))]:sections[app]
    const selector=panel(app)?'':`<div class="compare-tools">
        <label>${t(apps[app])} <select data-compare>${options(sectionsForPage,page(app))}</select></label></div>`
    return `<div class="comparison compare-${app}">${selector}
        <div class="gallery scroll"><div class="samples">${rows.join('')}</div></div></div>`
}
const iconGroups={
    apps:['系统入口',apps],
    places:['常用位置',{documents:'文档',pictures:'图片',download:'下载',audio:'音乐',video:'视频',bin:'回收站'}],
    devices:['设备',{lcd:'台式电脑',laptop:'笔记本电脑',phone:'手机',router:'路由器',drive:'驱动器',remote:'网络驱动器'}],
    actions:['常用操作',{photo:'预览',copy:'复制',edit:'重命名',star:'收藏',lens:'搜索',gear:'设置'}]
}
function iconsView() {
    const sizes=[16,24,32,48,64]
    const [category,items]=iconGroups[state.iconGroup]
    const groups=Object.entries(iconGroups).map(([key,[label]])=>[key,label])
    const headers=Object.entries(items).map(([key,label])=>state.iconGroup==='apps'?tabName(key):t(label))
    return `<div class="gallery scroll"><div class="icon-list"><div class="sizes">
        <select data-icon-group aria-label="${t('图标类别')}">${options(groups,state.iconGroup)}</select>
        ${sizes.map(n=>btn('size:'+n,n+' px','cmd','',state.iconSize===n)).join('')}</div>
        <div class="icon-row labels"><b>${t(category)}</b>${headers.map(header=>`<b>${header}</b>`).join('')}</div>
        ${letters.map(key=>btn('choose:'+key,`<span><b>${key} · ${t(variants[key][2])}</b><small>${t(variants[key][3])}</small></span>`+
            Object.keys(items).map(name=>icon(name,state.iconSize,key)).join(''),'icon-row',variants[key][0],key===state.variant)).join('')}</div></div>`
}
function scaleSamples() {
    if(state.mode!=='compare') return
    document.querySelectorAll('.scaled').forEach(el=>el.style.setProperty('--zoom',el.clientWidth/el.firstElementChild.offsetWidth))
}
function hideSplitPicker() {
    const menu=$('.split-picker:not([hidden])')
    if(!menu) return
    menu.hidden=true
    const trigger=$('[data-cmd="split-menu"]')
    trigger.setAttribute('aria-expanded','false')
    if(menu.contains(document.activeElement)) trigger.focus()
}
function fileTarget(selector) {
    return $('.file-pane.active '+selector)||$(selector)
}
function scrollKey(part,index) {
    if(state.mode==='demo') {
        if(part.classList.contains('mini')) return `pane:${part.closest('[data-pane]').dataset.pane}:${part.dataset.folder}`
        if(part.classList.contains('column')) return 'dir:'+part.parentNode.dataset.folder
    }
    return index
}
const initial=structuredClone(state)
function render(focus='',move=false,cmd='') {
    const before=motion&&captureDesktop(cmd)
    const previous=document.activeElement
    const keyboard=previous?.matches(':focus-visible')
    const find=previous?.dataset.find
    const pos=previous?.selectionStart
    const origin=previous?.dataset.cmd
    const offsets=new Map()
    document.querySelectorAll('.scroll,.app-nav').forEach((part,index)=>{
        const key=scrollKey(part,index)
        if(!move||typeof key==='string') offsets.set(key,[part.scrollTop,part.scrollLeft])
    })
    const rail=stage.querySelector('.split-'+state.app+' .rail')
    const scrollTop=rail?.scrollTop
    const disclosed=move?[]:Array.from(stage.querySelectorAll('details'),part=>part.open)
    document.documentElement.lang=state.lang
    if(!wholeStudy) {
        const study=review?t('动效方案')+' '+motion.style.id:t('布局预览')+' '+state.variant
        document.title='Omarchy XP · '+study+' · '+t(apps[state.app])
    }
    $('#apps').innerHTML=appBar()
    if(review) review.update()
    else $('#variants').innerHTML=switcher()
    stage.innerHTML=state.mode==='icons'?iconsView():state.mode==='compare'?compare():desktop()
    scaleSamples()
    for(const mini of stage.querySelectorAll('.remote-screen .mini-window')) {
        mini.firstElementChild.removeAttribute('style')
        mini.style.setProperty('--mini-scale',mini.clientWidth/904)
    }
    stage.querySelectorAll('details').forEach((part,i)=>part.open=!!disclosed[i])
    document.querySelectorAll('.scroll,.app-nav').forEach((part,index)=>{
        const saved=offsets.get(scrollKey(part,index))
        if(saved) [part.scrollTop,part.scrollLeft]=saved
    })
    if(move&&state.mode==='demo') {
        const target=stage.querySelector('.split-'+state.app+' .rail')
        if(target&&scrollTop) target.scrollTop=scrollTop
        target?.querySelector('.rail-link[aria-pressed=true]')?.scrollIntoView({block:'nearest'})
    }
    if(find&&!move&&!focus) {
        const input=$(`[data-find="${find}"]`)
        input?.focus({preventScroll:true})
        if(input) input.setSelectionRange(pos,pos)
    } else if(focus) {
        const target=fileTarget(focus)
        if(target?.dataset.field) {
            const group=target.closest('details')
            if(group) group.open=true
            target.scrollIntoView({block:'nearest'})
        }
        target?.focus({preventScroll:true})
        target?.scrollIntoView({block:'nearest'})
    } else if(origin&&keyboard) {
        fileTarget(`[data-cmd="${CSS.escape(origin)}"]`)?.focus({preventScroll:true})
    }
    if(state.browser.view==='columns') {
        stage.querySelectorAll('.browser-columns').forEach(strip=>{
            strip.scrollLeft=strip.scrollWidth
            strip.querySelectorAll('[aria-current=page]').forEach(item=>{
                const list=item.parentNode
                if(item.offsetTop<list.scrollTop) list.scrollTop=item.offsetTop
                else if(item.offsetTop+item.offsetHeight>list.scrollTop+list.clientHeight) {
                    list.scrollTop=item.offsetTop+item.offsetHeight-list.clientHeight
                }
            })
        })
    }
    if(move&&state.mode==='demo'&&state.browser.view==='split') {
        $('.file-pane.active')?.scrollIntoView({block:'nearest',inline:'nearest'})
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
    if(move) $('.app-nav [aria-pressed=true]')?.scrollIntoView({block:'nearest',inline:'nearest'})
    if(before) transitionDesktop(before)
    if(wholeStudy) scheduleSlides()
    setLocation()
}
let feedbackTimer
function clearMessage(immediate=false) {
    clearTimeout(feedbackTimer)
    const el=$('#feedback')
    if(!el.textContent) return
    if(immediate) {
        for(const animation of el.getAnimations()) animation.cancel()
        el.textContent=''
        return
    }
    const text=el.textContent
    const fade=motion?.surface(el,'notice',false)
    if(fade) fade.finished.then(()=>{ if(el.textContent===text) el.textContent='' },()=>{})
    else el.textContent=''
}
function notify(message) {
    clearMessage(true)
    const el=$('#feedback')
    el.textContent=t(message)
    motion?.surface(el,'notice')
    feedbackTimer=setTimeout(clearMessage,2400/(motion?.rate||1))
}
function popup(title,body,buttons=command('hide','关闭')) {
    dialog.innerHTML=`<div class="caption"><b>${escapeText(t(title))}</b>${btn('hide','','win-btn close','关闭')}</div>
        <div class="dialog-body scroll">${body}</div>${foot(buttons)}`
    if(wholeStudy&&dialog.open) {
        dialog.querySelector('.dialog-body').scrollTop=0
        return
    }
    if(!dialog.open) {
        if(review?.busy()) dialog.show()
        else dialog.showModal()
    }
    if(wholeStudy) scheduleSlides()
    motion?.surface(dialog,'dialog')
}
function dismissDialog() {
    if(!dialog.open) return
    if(motion&&!motion.reduced) {
        if(zoomStudy) motion.settle(true,dialog)
        const box=dialog.getBoundingClientRect()
        const departing=dialog.cloneNode(true)
        departing.removeAttribute('id')
        departing.querySelectorAll('[id]').forEach(node=>node.removeAttribute('id'))
        Object.assign(departing.style,{position:'fixed',margin:'0',left:box.x+'px',top:box.y+'px',width:box.width+'px'})
        if(zoomStudy) Object.assign(departing.style,{height:box.height+'px',maxHeight:'none'})
        document.body.append(departing)
        departing.querySelector('.dialog-body').scrollTop=dialog.querySelector('.dialog-body').scrollTop
        motion.removeAfter(departing,motion.surface(departing,'dialog',false))
    }
    dialog.close()
    if(wholeStudy) scheduleSlides()
}
dialog.addEventListener('cancel',event=>{
    event.preventDefault()
    dismissDialog()
})
function previewNotice(name) {
    const title=startTargets[name]?.[0]||name
    popup(title,`<div class="sample-message">${icon(startTargets[name]?.[1]||'help',38)}${t('这是布局预览，系统操作仅作演示。')}</div>`)
}
function activate(app,overlay=false) {
    state.app=app
    state.overlay=overlay
    if(app==='start') state.pages.start='root'
    if(wholeStudy&&['photos','images'].includes(app)&&state.base==='files'&&filePane().selected.length) {
        setPhoto(photoIndex(filePane().selected[0])??state.photo)
    }
    if(app!=='files') state.query['find-'+app]=''
    if(!panel(app)) {
        state.base=app
        state.closed=state.minimized=false
    }
}
function navigate(app,id,record=true) {
    if(app==='files') visitFolder(id,record)
    else {
        state.query['find-'+app]=''
        if(app!=='shelf') state.pages[app]=id
    }
    if(app!==state.app||!panel(app)&&(state.minimized||state.closed)) activate(app)
}
function openFile(id) {
    if(zoomStudy) motion.remember('open:'+id)
    const [,name,img,size]=fileItem(id)
    const index=photoIndex(id)
    if(wholeStudy) {
        if(img==='music'||img==='play') return mediaPreview(id,img==='play')
        if(/\.(pdf|txt|md)$/i.test(name)) {
            state.documentPage=0
            return documentPreview(id)
        }
        if(/\.(zip|tar\.gz|7z)$/i.test(name)) {
            state.archiveName=name
            return run('page:archive:browse')
        }
    }
    const content=index!=null?`<img class="full-photo" src="${wall(index)}" alt="">${command('wall:'+index,'设为桌面壁纸')}`:
        `<div class="inspector">${icon(img,56)}<h2>${escapeText(name)}</h2>${size}</div>`
    const viewer=wholeStudy&&index!=null?command('open-photo:'+index,'图片查看器','photo'):''
    popup(name,content+viewer+command('stash:'+id,'加入随手栏','shelf'))
}
function pickFile(id,extend,range) {
    const order=filteredFiles().map(row=>row[0]).filter(key=>key.includes('-'))
    const start=order.indexOf(filePane().anchor)
    const end=order.indexOf(id)
    if(end<0) return
    if(range&&start>=0) {
        filePane().selected=order.slice(Math.min(start,end),Math.max(start,end)+1)
        return
    }
    if(extend) toggle(filePane().selected,id)
    else filePane().selected=[id]
    filePane().anchor=id
}
function renameFile() {
    if(zoomStudy) motion.remember('rename')
    const name=fileItem(filePane().selected[0])[1]
    popup('重命名',`<form id="rename"><label>${t('名称')}
        <input type="text" name="filename" required maxlength="255" value="${escapeText(name)}"></label>
        <p role="alert"></p></form>`,command('hide','取消')+`<button form="rename" class="cmd primary">${t('重命名')}</button>`)
    const input=$('#rename input')
    if(!review?.busy()) input.focus()
    input.setSelectionRange(0,name.lastIndexOf('.')>0?name.lastIndexOf('.'):name.length)
}
function storeName(form) {
    const value=form.elements.filename.value.trim()
    const id=filePane().selected[0]
    const conflict=filesIn(id.split('-')[0]).some(([key,name])=>key!==id&&name===value)
    if(conflict||!value||value.includes('/')||value==='.'||value==='..') {
        form.querySelector('[role=alert]').textContent=t(conflict?'名称已存在':'请输入有效名称')
        return
    }
    state.fileNames[id]=value
    if(!matches('find-files',value)) filePane().query=''
    state.browser.panes.forEach(pruneFileSelection)
    dialog.close()
    render(`[data-cmd="select:files:${id}"]`)
}
function recycle(restore) {
    for(const id of filePane().selected) {
        if(restore) {
            const folder=id.split('-')[0]
            const existing=new Set(filesIn(folder).map(item=>item[1]))
            const name=fileItem(id)[1]
            let next=name
            for(let n=2;existing.has(next);n++) next=`${name} (${n})`
            if(next!==name) state.fileNames[id]=next
            state.trash.splice(state.trash.indexOf(id),1)
        } else state.trash.push(id)
    }
    state.browser.panes.forEach(pruneFileSelection)
    notify(restore?'已还原':'已移到回收站')
}
function copyValue(value) {
    state.clipboard=value
    if(!state.copied.includes(value)) state.copied.push(value)
    notify('已复制到预览剪贴板')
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
function run(cmd,event={}) {
    const [action,a,b]=cmd.split(':')
    let move=true, focus=''
    const switchStyle=action==='variant'||action==='cycle'
    const searchText=queryText('find-'+state.app).trim().toLowerCase()
    motion?.remember(cmd,event.target)
    const inDialog=wholeStudy&&['doc-page','shortcut-toggle','file-choose'].includes(action)
    if(dialog.open&&!inDialog) dismissDialog()
    if(wholeStudy&&runStudy(cmd,action,a,b,event)) return
    if(action!=='select') lastFile=''
    switch(action) {
        case 'hide': return
        case 'app':
            if(wholeStudy&&panel(a)&&state.app===a) return run('dismiss')
            activate(a,!!motion&&panel(a))
            if(state.mode==='icons') state.mode='demo'
            if(a==='start'&&state.mode==='demo') focus='[data-find="find-start"]'
            break
        case 'page': {
            navigate(a,b)
            if(a==='start'&&event.detail===0) focus='.omarchy-menu .entry'
            if(searchText&&railGroups[a]) {
                const label=fieldsOf(a,b).find(key=>t(key).toLowerCase().includes(searchText))
                if(label) focus=`[data-field="${CSS.escape(fieldKey(a,b,label))}"]`
                if(label==='显示语言') focus='.content [data-language]'
            }
            break
        }
        case 'display':
            state.browser.view=a
            break
        case 'split-menu': {
            const menu=$('.split-picker')
            const trigger=$('[data-cmd="split-menu"]')
            if(!menu.hidden) return hideSplitPicker()
            menu.style.setProperty('--picker-top',$('.file-tools').offsetHeight+'px')
            menu.hidden=false
            motion?.surface(menu,'picker',true,1,zoomStudy?sourceBounds(trigger):motion.center(trigger))
            trigger.setAttribute('aria-expanded','true')
            if(event.detail===0) menu.querySelector('button').focus()
            return
        }
        case 'split':
            setSplit(+a,+b)
            break
        case 'pane':
            state.browser.active=+a
            focus=`[data-cmd="pane:${a}"]`
            move=false
            break
        case 'variant': case 'choose':
            state.variant=a
            if(action==='choose') state.mode='demo'
            break
        case 'cycle': {
            const index=letters.indexOf(state.variant)+Number(a)
            state.variant=letters[(index+letters.length)%letters.length]
            break
        }
        case 'view':
            state.mode=state.mode===a?'demo':a
            if(state.mode==='compare') {
                state.closed=state.minimized=false
            }
            break
        case 'size': state.iconSize=+a; move=false; break
        case 'reset-demo': {
            const {lang,variant,app,base,mode}=state
            Object.assign(state,structuredClone(initial),{lang,variant,app,base,mode})
            if(wholeStudy) resetStudy()
            notify('已重置预览')
            break
        }
        case 'dismiss':
            if(state.app!=='start'||event.target?.closest('.shelf')) state.pinned=false
            state.app=state.base
            break
        case 'close': state.closed=true; state.app=state.base; break
        case 'max': state.maximized=!state.maximized; move=false; break
        case 'min': state.minimized=true; break
        case 'task': state.minimized=state.app===state.base&&!state.minimized; state.app=state.base; break
        case 'select':
            if(a==='files') pickFile(b,event.ctrlKey||event.metaKey,event.shiftKey)
            else state.selected[a]=b
            move=false
            focus=`[data-cmd="${cmd}"]`
            break
        case 'unselect': state.selected.network=''; move=false; break
        case 'clear': filePane().selected=[]; move=false; break
        case 'rename': return renameFile()
        case 'trash': case 'restore-files': recycle(action==='restore-files'); move=false; break
        case 'copy-files': return copyValue(filePane().selected.map(id=>fileItem(id)[1]).join('\n'))
        case 'favorite': toggle(state.favorite,a); move=false; notify('收藏夹已更新'); break
        case 'open': return openFile(a)
        case 'back': case 'forward': {
            const source=action==='back'?filePane().history:filePane().future
            const target=action==='back'?filePane().future:filePane().history
            if(!source.length) return
            target.push(page('files'))
            navigate('files',source.pop(),false)
            break
        }
        case 'connect-drive':
            return popup('连接网络驱动器',groupBox('地址','<input aria-label="SMB" type="text" value="smb://studio/">')+command('page:files:nas','连接'))
        case 'wall': state.wallpaper=+a; move=false; break
        case 'apply': case 'cancel': case 'reset': commitFields(action,a,b); move=false; break
        case 'connect': state.connected=!state.connected; break
        case 'ping': return notify(peers.find(r=>r[0]===a)[5]==='离线'?'设备已离线':'连接正常')
        case 'info': {
            const device=peers.find(row=>row[0]===b)
            return popup(device[1],deviceDetails(device),command('copy:'+b,'复制 IP','copy',true)+command('hide','关闭'))
        }
        case 'copy': return copyValue(peers.find(r=>r[0]===a)[3])
        case 'latency': state.measured=!state.measured; notify('测速完成'); move=false; break
        case 'switch': state.node=a; notify('已切换节点'); move=false; break
        case 'refresh': return notify('已刷新预览')
        case 'stop': state.stopped.push(+a); move=false; break
        case 'tool': return popup('Tailscale',peers.map(r=>`<p>${r[3]}　${r[1]}　${t(r[5])}</p>`).join(''))
        case 'yaml': return popup('载入 YAML','<pre>mixed-port: 7890\nmode: rule\nipv6: true</pre>'+command('sample:Mihomo','替换运行配置'))
        case 'pin':
            state.pinned=!state.pinned
            state.overlay=true
            state.app='shelf'
            move=false
            break
        case 'add-note': state.query['find-shelf']=''; state.note=state.notes.push('')-1; focus='[data-notepad]'; break
        case 'star': toggle(state.starred,+a); move=false; break
        case 'stars': state.starredOnly=!state.starredOnly; move=false; break
        case 'clip': state.clipboard=clipboardItems()[a]; return notify('已复制到预览剪贴板')
        case 'locate':
            navigate('shelf',a)
            if(a==='notes') {state.note=+b; focus='[data-notepad]'}
            if(a==='tasks') focus=`[data-task="${b}"]`
            if(a==='clipboard') {state.starredOnly=false; focus=`[data-cmd="clip:${b}"]`}
            if(a==='temp') focus=`[data-temp="${b}"]`
            break
        case 'stash': {
            const name=fileItem(a)[1]
            if(!tempFiles().includes(name)) state.files.push(name)
            navigate('shelf','temp')
            break
        }
        case 'remove': state.files.splice(+a,1); move=false; break
        case 'sync': return previewNotice('Tailscale')
        case 'sample': return previewNotice(a)
    }
    const keepPage=switchStyle&&state.mode==='demo'
    render(focus,move&&!keepPage,cmd)
    if(keepPage||action==='choose'||action==='display'||action==='split') {
        const selected=stage.querySelector('.file-pane.active .file-tile[aria-pressed=true],.content:not(.browser-split,.browser-columns) :is(.file-tile,.device,.node)[aria-pressed=true]')
        selected?.scrollIntoView({block:'nearest',inline:'nearest'})
    }
}
let lastFile='',lastClick=0
document.addEventListener('click',event=>{
    const target=event.target
    const preview=target.closest('[data-preview]')
    if(preview) return run('choose:'+preview.dataset.preview)
    if(!target.closest('.split-picker,[data-cmd="split-menu"]')) hideSplitPicker()
    if(state.pinned&&target.closest('.frame')&&state.app==='shelf') {
        state.app=state.base
        $('#apps').innerHTML=appBar()
        if(review) review.update()
        else $('#variants').innerHTML=switcher()
        setLocation()
    }
    const pane=target.closest('[data-pane]')
    const command=target.closest('[data-cmd]')
    if(pane) {
        const index=+pane.dataset.pane
        if(!command) {
            if(index!==state.browser.active) run('pane:'+index)
            return
        }
        if(state.browser.active!==index) lastFile=''
        state.browser.active=index
    }
    if(command) {
        const cmd=command.dataset.cmd
        if(cmd.startsWith('select:files:')) {
            const directory=command.closest('.directory')?.dataset.folder
            if(directory&&page('files')!==directory) visitFolder(directory,true)
            const now=performance.now()
            const double=event.detail>0&&lastFile===cmd&&now-lastClick<450&&filePane().selected.includes(cmd.split(':')[2])
            lastClick=now
            lastFile=double?'':cmd
            const single=wholeStudy&&studyValue('explorer','options','单击打开文件',false)
            if((single||double)&&!event.shiftKey&&!event.ctrlKey&&!event.metaKey) return openFile(cmd.split(':')[2])
        } else lastFile=''
        if(command.closest('.taskbar,.shortcuts')&&cmd.startsWith('app:')&&panel(cmd.slice(4))) {
            if(cmd==='app:shelf'&&state.pinned) {
                state.pinned=false
                return run('dismiss')
            }
            if(state.app===cmd.slice(4)) return run('dismiss')
            activate(cmd.slice(4),true)
            motion?.remember(cmd,command)
            return render('[data-find="find-start"]',true,cmd)
        }
        return run(cmd,event)
    }
    if(target.closest('.workarea')&&!target.closest('.start-menu,.shelf')&&panel(state.app)&&!(state.app==='shelf'&&state.pinned)) run('dismiss')
})
document.addEventListener('dblclick',event=>{
    if(event.target.closest('[data-drag]')&&!event.target.closest('button')) run('max')
})
function updateQuery(el) {
    if(el.dataset.find==='find-files') {
        filePane().query=el.value
        pruneFileSelection(filePane())
    } else state.query[el.dataset.find]=el.value
    render()
    if(el.dataset.find==='find-files') {
        const active=$('.file-pane.active .mini')||$('.directory:last-of-type .column')||$('.split-files .content')
        if(active) active.scrollTop=0
    } else stage.querySelectorAll('.split-'+state.app+' .content,.module-body,.omarchy-menu').forEach(body=>body.scrollTop=0)
}
document.addEventListener('compositionend',event=>{
    if(event.target.dataset.find) updateQuery(event.target)
})
document.addEventListener('input',event=>{
    const el=event.target
    if(el.name==='panes') {
        const across=el.form.elements.across
        const count=el.valueAsNumber
        if(el.validity.valid) {
            across.max=count
            if(across.valueAsNumber>count) across.value=count
        }
        return
    }
    if(el.hasAttribute('data-notepad')) state.notes[state.note]=el.value
    if(el.name==='task') state.taskDraft=el.value
    if(el.dataset.find&&!event.isComposing) updateQuery(el)
    if(el.dataset.field) {
        const key=el.dataset.field
        const [app,id]=key.split('.')
        const value=el.type==='checkbox'?el.checked:el.value
        if(deferred(app,id)) state.draft[key]=value
        else state.settings[key]=value
        if(el.type==='range') {
            const out=el.nextElementSibling
            out.textContent=value+' '+out.textContent.split(' ')[1]
        }
        const save=el.closest('.client')?.querySelector('.save-actions')
        if(save) save.hidden=false
    }
})
document.addEventListener('change',event=>{
    const el=event.target
    if(el.hasAttribute('data-compare')) {
        navigate(state.app,el.value)
        render('',true)
        return
    }
    if(el.hasAttribute('data-sort')) filePane().sort[page('files')]=el.value
    else if(el.hasAttribute('data-icon-group')) state.iconGroup=el.value
    else if(el.hasAttribute('data-language')) state.lang=el.value
    else if(el.hasAttribute('data-proxy-mode')) state.settings[fieldKey('proxy','general','代理模式')]=el.value
    else if(el.hasAttribute('data-note')) state.note=+el.value
    else if(el.hasAttribute('data-status')) state.statusFilter=el.value
    else if(el.hasAttribute('data-task')) toggle(state.done,+el.dataset.task)
    else if(el.hasAttribute('data-field')) {
        const liveValue=wholeStudy&&['theme.widgets.显示小组件','security.protect.实时防护'].includes(el.dataset.field)
        if(!liveValue&&!el.dataset.field.startsWith('theme.desktop.')) {
            motion?.highlight(el.closest('.check'))
            return
        }
    } else if(el.hasAttribute('data-notepad')) {
        const label=noteValue().split('\n')[0]||t('未命名')
        document.querySelectorAll('[data-note]').forEach(s=>s.selectedOptions[0].textContent=label)
        return
    } else return
    let focus=el.dataset.field ? `[data-field="${el.dataset.field}"]` : ''
    if(el.hasAttribute('data-icon-group')) focus='[data-icon-group]'
    if(el.hasAttribute('data-sort')) focus='[data-sort]'
    render(focus)
    if(el.dataset.field) motion?.highlight($(focus)?.closest('.check'))
})
document.addEventListener('submit',event=>{
    event.preventDefault()
    if(event.target.matches('[data-study-form]')) return submitStudyForm(event.target)
    if(event.target.id==='rename') return storeName(event.target)
    if(event.target.hasAttribute('data-custom-split')) {
        const {panes,across}=event.target.elements
        return run(`split:${panes.valueAsNumber}:${across.valueAsNumber}`)
    }
    const value=event.target.elements.task.value.trim()
    if(value) {
        state.tasks.push(value)
        state.taskDraft=''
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
function moveInList(event,rows) {
    if(!rows.length) return
    const first=rows.findIndex(row=>row.classList.contains('key-focus')||document.activeElement===row)
    event.preventDefault()
    if(event.key==='Enter') {
        const row=rows[Math.max(0,first)]
        return row.click()
    }
    const down=event.key==='ArrowDown'
    const next=first===-1?(down?0:rows.length-1):(first+(down?1:-1)+rows.length)%rows.length
    if(event.target.dataset.find) rows.forEach((row,i)=>row.classList.toggle('key-focus',i===next))
    else rows[next].focus({preventScroll:true})
    rows[next].scrollIntoView({block:'nearest'})
}
document.addEventListener('keydown',event=>{
    if(event.isComposing||review?.keyboard(event)||dialog.open) return
    const el=event.target
    const key=event.key
    const demo=state.mode==='demo'
    const context=state.pinned&&el.closest('.shelf')?'shelf':state.app
    const input=demo&&$(`[data-find="find-${context}"]`)
    const editing=el.matches('input,textarea,select,[contenteditable]')
    if(key==='Escape') {
        if($('.split-picker:not([hidden])')) return hideSplitPicker()
        if(!demo) run('view:'+state.mode)
        else if(input?.value) {
            input.value=''
            updateQuery(input)
        } else if(state.app==='start'&&page('start')!=='root') run('page:start:root',event)
        else if(panel(state.app)) run('dismiss')
        else if(state.app==='network'&&page('network')==='devices') run('unselect')
        else if(state.app==='files'&&filePane().selected.length) run('clear')
        else if(state.maximized) run('max')
        return
    }
    const modifier=event.ctrlKey||event.metaKey
    if(wholeStudy&&modifier&&key==='c'&&!editing&&!window.getSelection().toString()) {
        if(context==='network'&&state.selected.network) run('copy:'+state.selected.network)
        if(context==='files'&&filePane().selected.length) run('copy-files')
    }
    if(input&&((modifier&&['f','k'].includes(key))||(!editing&&key==='/'))) {
        event.preventDefault()
        input.focus()
        input.select()
        return
    }
    if(modifier&&key==='s'&&demo) {
        const save=$('.frame:not([inert]) .save-actions:not([hidden]) [data-cmd^="apply:"]')
        if(save) {event.preventDefault(); save.click()}
        return
    }
    if(event.altKey&&state.app==='files'&&demo&&['ArrowLeft','ArrowRight'].includes(key)) {
        event.preventDefault()
        run(key==='ArrowLeft'?'back':'forward')
        return
    }
    if(modifier||event.altKey) return
    if(el.dataset.find&&['ArrowDown','ArrowUp','Enter'].includes(key)) {
        const container=el.closest('.pane,.start-menu,.shelf')
        const area=container.querySelector('.file-pane.active,.directory:last-of-type')||container
        const results=area.querySelectorAll('.item-row,.result,.device,.node,.omarchy-menu .entry,.file-tile')
        return moveInList(event,Array.from(results))
    }
    if(editing) return
    if(demo&&el.closest('.menu-columns')&&['ArrowDown','ArrowUp'].includes(key)) {
        return moveInList(event,Array.from(el.closest('nav').querySelectorAll('.entry')))
    }
    if(demo&&el.closest('.connections,.files-view')&&['ArrowDown','ArrowUp'].includes(key)) {
        return moveInList(event,Array.from(el.closest('.content,.files-view').querySelectorAll('.file-tile,.device,.node')))
    }
    if(demo&&el.closest('.rail')&&['ArrowDown','ArrowUp'].includes(key)) {
        return moveInList(event,Array.from(el.closest('.rail').querySelectorAll('button')))
    }
    if(demo&&el.closest('.directory')&&['ArrowLeft','ArrowRight'].includes(key)) {
        event.preventDefault()
        const directory=el.closest('.directory')
        if(key==='ArrowLeft') {
            const parent=directory.previousElementSibling
            if(parent) {
                const folder=directory.dataset.folder
                run('page:files:'+parent.dataset.folder)
                $(`.directory:last-of-type [data-cmd="page:files:${folder}"]`)?.focus()
            }
        } else if(el.dataset.cmd?.startsWith('page:files:')) {
            el.click()
            $('.directory:last-of-type .file-tile')?.focus()
        }
        return
    }
    if(demo&&context==='files'&&input) {
        const file=el.dataset.cmd?.startsWith('select:files:')?el.dataset.cmd.split(':')[2]:''
        const selected=filePane().selected
        if(key==='Enter'&&(file||el===document.body&&selected.length===1)) {
            event.preventDefault()
            return openFile(file||selected[0])
        }
        if(key==='F2'&&selected.length===1&&page('files')!=='bin') return renameFile()
        if(key==='Delete'&&selected.length&&page('files')!=='bin') return run('trash')
    }
    if(!review&&(key==='ArrowRight'||key==='ArrowLeft')) {
        event.preventDefault()
        run(key==='ArrowRight'?'cycle:1':'cycle:-1')
    }
})
stage.addEventListener('pointerdown',event=>{
    const bar=event.target.closest('[data-drag]')
    if(!bar||bar.parentNode.dataset.align||event.target.closest('button')||state.maximized||state.mode!=='demo') return
    const frame=bar.parentNode
    const area=frame.parentNode.getBoundingClientRect()
    const box=frame.getBoundingClientRect()
    const dx=event.clientX-box.left,dy=event.clientY-box.top
    bar.setPointerCapture(event.pointerId)
    bar.onpointermove=e=>{
        const clamp=(v,max)=>Math.max(0,Math.min(v,max))
        const left=clamp(e.clientX-dx-area.left,area.width-box.width)
        const top=clamp(e.clientY-dy-area.top,area.height-box.height)
        frame.style.left=left+'px'
        frame.style.top=top+'px'
        frame.style.transform='none'
        state.positions[state.base]={
            x:100*left/Math.max(1,area.width-box.width),
            y:100*top/Math.max(1,area.height-box.height)
        }
    }
    bar.onlostpointercapture=()=>bar.onpointermove=null
})
window.addEventListener('resize',scaleSamples)
review?.init()
render(state.app==='start'?'[data-find="find-start"]':'',true)
