const noteLines=['周六去海边','带上相机和 35 mm 镜头。','傍晚六点前到灯塔，拍最后一班渡轮。']
const taskLines=['整理海边的照片','导出一份联系表','给相机充电']
const clips=['#316AC5','~/Pictures/Coast','Blue hour · 18:24']
function clipboardItems() {
    return clips.concat(state.copied)
}
function noteValue(index=state.note) {
    return state.notes[index]??noteLines.map(t).join('\n')
}
function taskValue(i) {
    return state.tasks[i]??t(taskLines[i])
}
function shelfBody(id) {
    if(id==='notes') return `<div class="note-control"><select data-note aria-label="${t('笔记本')}">
        ${options(state.notes.map((n,i)=>[i,escapeText(noteValue(i).split('\n')[0])||'未命名']),state.note)}</select>
        ${quick('add-note','edit','新建笔记本')}</div>
        <textarea data-notepad aria-label="${t('笔记本')}" placeholder="${t('写下笔记')}">${escapeText(noteValue())}</textarea>`
    if(id==='tasks') {
        const tasks=state.tasks.map((x,i)=>`<label class="task-entry"><input type="checkbox" data-task="${i}" ${state.done.includes(i)?'checked':''}>
            <span>${escapeText(taskValue(i))}</span></label>`).join('')
        return `<form data-add><input name="task" aria-label="${t('添加待办事项')}" placeholder="${t('添加待办事项')}" autocomplete="off"><button aria-label="${t('添加')}" class="cmd">+</button></form>${tasks}`
    }
    if(id==='clipboard') {
        const list=clipboardItems().map((text,i)=>{
            if(state.starredOnly&&!state.starred.includes(i)) return ''
            return `<div class="clip">${btn('clip:'+i,escapeText(text)+`<small>${t('可能来自')} ${['Ghostty','Omarchy XP','Brave'][i]||'Tailscale'}</small>`,'clip-text')}
                ${quick('star:'+i,'star','收藏片段',state.starred.includes(i))}</div>`
        }).join('')
        return `<div class="actions">${btn('stars',icon('star',16)+t('仅显示收藏'),'small','',state.starredOnly)}
            ${quick('sync','phone','与手机同步新复制的文本')}</div>${list||empty()}`
    }
    return `<div class="drop" data-drop>${icon('folder',32)}${t('拖入文件，在这里暂存一份副本。')}</div>
        ${state.files.map((file,i)=>`<div class="info">${icon('sheet')}<span>${escapeText(file)}</span>${quick('remove:'+i,'close','移除')}</div>`).join('')}
        ${['pictures-1','documents-1'].map(id=>fileTile(filesIn(id.split('-')[0])[1],28)).join('')}`
}
function shelfPane(id,header=true) {
    const [,name,img]=section('shelf',id)
    return `<section class="module ${id}">${header?btn('focus:'+id,icon(img,23)+t(name),'module-title'):''}
        <div class="module-content scroll">${shelfBody(id)}</div></section>`
}
function shelfLayout() {
    const id=page('shelf'), list=sections.shelf
    const tabs=(style='tabs')=>tabList('shelf',list,id,style,22)
    const focus=shelfPane(id,false)
    if(state.compact) return tabs()+focus
    switch(state.variant) {
        case 'A': return `<div class="modules">${list.map(([key])=>shelfPane(key)).join('')}</div>`
        case 'B': return tabs()+focus
        case 'C': return state.pages.shelf ? `<div class="toolbar">${returnButton('shelf')}</div>`+shelfPane(id):
            catalog('shelf',list.map((r,i)=>[...r,[noteValue().split('\n')[0],taskValue(0),clips[0],'azul.webp'][i]].map(escapeText)))
        case 'D': return `<div class="accordion scroll">${list.map(([key,title,img])=>btn('expand:shelf:'+key,
            icon(img,24)+t(title)+'<i>'+(key===id?'−':'+')+'</i>','expand','',key===id)+
            (key===id&&!state.expanded.shelf?shelfPane(key,false):'')).join('')}</div>`
        case 'E': return `<div class="split inspect">${tabs('links')}${focus}</div>`
        case 'F': {
            const results=list.filter(([key,title],i)=>matches('shelf',title,[noteValue(),state.tasks.map((x,n)=>taskValue(n)).join(),clipboardItems().join(),state.files.join()][i]))
            return `<div class="finder">${search('shelf','搜索随手栏')}</div>
                <div class="split inspect">${tabList('shelf',results,id,'links',22)}${results.length?shelfPane(results.some(r=>r[0]===id)?id:results[0][0],false):empty()}</div>`
        }
        case 'G': return `<div class="split twins">${[id,state.second.shelf].map((key,i)=>`<div class="paired">
            <div class="toolbar">${chooser('shelf',key,i===1)}</div>${shelfPane(key,false)}</div>`).join('')}</div>`
        case 'H': return focus+tabs('bottom-tabs')
        case 'I': return `<div class="modules scroll">${[id,...list.map(r=>r[0]).filter(k=>k!==id)].map(k=>shelfPane(k)).join('')}</div>`
        case 'J': return `<div class="modules board">${list.map(([key])=>shelfPane(key)).join('')}</div>`
    }
}
function shelf() {
    return `<div class="shelf">
        <div class="shelf-bar">${icon('shelf',23)}<b>${t('随手栏')}</b>
        ${btn('pin',icon('pin',17)+t('保持展开'),'small','',state.pinned)}
        ${quick('page:theme:edge','gear','主题设置')}${quick('dismiss','close','关闭')}</div>
        <div class="shelf-body">${shelfLayout()}</div></div>`
}
const startTargets = {
    files:['我的电脑','files','app:files'],network:['网上邻居','network','app:network'],
    proxy:['宽带连接','proxy','app:proxy'],theme:['主题设置','theme','app:theme'],shelf:['随手栏','shelf','app:shelf'],
    desktop:['桌面','lcd','page:theme:desktop'],sounds:['开始菜单和声音','speaker','page:theme:sounds'],
    widget:['桌面小组件','widgets','page:theme:widgets'],layout:['分屏与快捷键','keys','page:theme:layout'],
    corner:['触发角','arrow','page:theme:corners'],touch:['触控操作','touch','page:theme:touch'],
    settings:['Omarchy 设置','omarchy','page:theme:omarchy'],plugins:['Omarchy 插件','box','page:theme:plugins'],
    update:['更新和线材','box','page:theme:updates'],logi:['罗技设备','mouse','page:theme:logi'],
    about:['关于与诊断','help','page:theme:about'],input:['输入法','keys','page:theme:input'],
    terminal:['Ghostty','window','sample:Ghostty'],browser:['Brave','globe','sample:Brave'],
    packages:['软件包管理器','box','sample:packages'],security:['ClamAV','lock','sample:ClamAV'],
    lock:['锁定','lock','sample:lock'],power:['关闭计算机','power','sample:power']
}
const startGroups = {
    apps:['files','network','proxy','shelf','theme','terminal','browser'],
    appearance:['desktop','widget','sounds','theme'],trigger:['corner','touch','layout'],
    setup:['settings','theme','input','logi','plugins'],install:['packages','plugins'],
    remove:['packages','plugins'],update:['update','packages'],learn:['about','layout'],
    system:['security','lock','power']
}
function startEntries(id) {
    if(id==='places') return state.favorite.map(key=>{
        const [,title,img]=section('files',key)
        return [key,title,img,'page:files:'+key]
    })
    return startGroups[id].map(k=>[k,...startTargets[k]])
}
function startItem([id,title,img,action],size=25,inspect=false) {
    return btn(inspect?'select:start:'+id:action,icon(img,size)+`<span>${t(title)}</span>`,'entry','',inspect?state.selected.start===id:null)
}
function startList(id,inspect=false) {
    return startEntries(id).map(r=>startItem(r,26,inspect)).join('')||empty()
}
function startHome() {
    return Object.values(startTargets).slice(0,5).map(r=>startItem(['',...r],28)).join('')
}
function startCategories(inline=false) {
    return sections.start.filter(r=>r[0]!=='places').map(([id,title,img])=>{
        const open=state.pages.start===id
        return btn('group:'+id,icon(img,24)+t(title)+'<i class="triangle"></i>','entry','',open)+
            (inline&&open?`<div class="nested">${startList(id)}</div>`:'')
    }).join('')
}
function startBody() {
    const id=page('start'), list=sections.start
    const tabs=(css='tabs')=>tabList('start',list,id,css,20)
    const stack=key=>`<div class="stack">${startList(key)}</div>`
    const active=state.pages.start
    if(state.query.start) {
        const all=Object.entries(startTargets).map(([key,r])=>[key,...r]).concat(startEntries('places'))
        return `<div class="results scroll">${all.filter(r=>matches('start',r[0],r[1])).map(r=>startItem(r)).join('')||empty()}</div>`
    }
    switch(state.variant) {
        case 'A': return `<div class="start-columns"><div class="scroll">${startCategories()}</div>
            <div class="places scroll">${active?startList(active):startItem(['files',...startTargets.files])+startList('places')+'<hr>'+startItem(['theme',...startTargets.theme])}</div></div>`
        case 'B': return tabs()+stack(id)
        case 'C': return state.pages.start?`<div class="toolbar">${returnButton('start')}${t(section('start')[1])}</div>`+stack(id):
            `<div class="start-icons scroll">${list.map(([key,title,img])=>btn('page:start:'+key,icon(img,38)+t(title),'entry')).join('')}</div>`
        case 'D': return `<div class="scroll start-tree">${startCategories(true)}${link('page:files:home','收藏夹','star')}</div>`
        case 'E': {
            const r=startEntries(id).find(r=>r[0]===state.selected.start)||startEntries(id)[0]
            return `<div class="toolbar">${chooser('start',id)}</div><div class="start-columns">
                <div class="scroll">${startList(id,true)}</div><div class="places inspector">${r?
                    icon(r[2],65)+'<h2>'+t(r[1])+'</h2>'+command(r[3],'打开','play',true):empty()}</div></div>`
        }
        case 'F': return `<div class="results scroll">${active?returnButton('start')+startList(active):
            startHome()+startItem(['terminal',...startTargets.terminal])+startItem(['browser',...startTargets.browser])+
            tabList('start',list.slice(1),'','links',22)}</div>`
        case 'G': return `<div class="start-columns">${[id,state.second.start].map((key,i)=>`<div class="scroll">
            ${chooser('start',key,!!i)}${startList(key)}</div>`).join('')}</div>`
        case 'H': return stack(id)+tabs('bottom-tabs')
        case 'I': return state.pages.start?returnButton('start')+stack(id):
            `<div class="scroll">${startHome()}${chooser('start',id)}${link('page:start:apps','所有程序','play')}</div>`
        case 'J': return `<div class="start-columns"><div class="scroll">${startCategories()}</div>
            <div class="places scroll visual-places">${active?startList(active):btn('page:files:pictures',
                `<img src="${wall(1)}" alt="">${t('图片')}`,'place-photo')+startHome()}</div></div>`
    }
}
function startMenu() {
    const bottom=['security','packages','lock','power']
    return `<div class="start-menu"><div class="user-head">${avatar()}Guest${search('start','搜索应用程序')}</div>
        ${startBody()}<div class="start-foot">${bottom.map(k=>btn(startTargets[k][2],icon(startTargets[k][1],21)+
            `<span>${t(startTargets[k][0])}</span>`,'',startTargets[k][0])).join('')}</div></div>`
}
