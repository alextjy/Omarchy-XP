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
function shelfSummary(id) {
    if(id==='notes') return noteValue().split('\n')[0]||t('未命名')
    if(id==='tasks') return taskValue(0)
    if(id==='temp') return state.files[0]||'azul.webp'
    return clipboardItems().at(-1)
}
function shelfBody(id) {
    if(id==='notes') {
        const choices=state.notes.map((n,i)=>{
            const label=escapeText(noteValue(i).split('\n')[0])||t('未命名')
            return `<option value="${i}" ${state.note===i?'selected':''}>${label}</option>`
        })
        const selector=state.notes.length>1?`<select data-note aria-label="${t('笔记本')}">${choices.join('')}</select>`:''
        return `<div class="note-control">${selector}${quick('add-note','edit','新建笔记本')}</div>
            <textarea data-notepad aria-label="${t('笔记本')}" placeholder="${t('写下笔记')}">${escapeText(noteValue())}</textarea>`
    }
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
function shelfTabs(id) {
    return `<nav class="module-tabs">${sections.shelf.map(([key,label,img])=>
        btn('page:shelf:'+key,icon(img,25)+`<span>${t(label)}</span>`,'','',id===key)).join('')}</nav>`
}
function shelfLayout() {
    const id=state.pages.shelf
    if(state.browse==='shelf') return finder('shelf',true)
    if(id||state.variant==='A') {
        const active=id||'notes'
        const header=state.variant==='A'?'':titleLine(section('shelf',active)[1],'','home:shelf')
        return header+`<div class="editor scroll">${shelfBody(active)}</div>`+shelfTabs(active)
    }
    switch(state.variant) {
        case 'B': return recentView('shelf')
        case 'C': return tiles('shelf',frequent.shelf,51)
        case 'D': return accordion('shelf')
        case 'E': return spotlight('shelf')
        case 'F': return finder('shelf')
        case 'G': return pairedView('shelf')
        case 'H': return segmented('shelf')
        case 'I': return titleLine('待办事项',browseLink('shelf'))+shelfBody('tasks')
        case 'J': return `<div class="postcard">${btn('page:shelf:temp',`<img src="${wall(1)}" alt="">`,'','临时文件')}
            ${btn('page:shelf:notes',escapeText(noteValue()),'excerpt','笔记本')}</div>
            ${rowList('shelf',['tasks','clipboard'])}`
    }
}
function shelf() {
    return `<div class="shelf"><div class="shelf-bar">${icon('shelf',20)}<b>${t('随手栏')}</b>
        ${quick('pin','pin','保持展开',state.pinned)}${quick('page:theme:edge','gear','主题设置')}
        ${btn('dismiss','','win-btn close','关闭')}</div>
        <div class="shelf-body scroll">${shelfLayout()}</div></div>`
}
const startTargets = {
    files:['我的电脑','files','app:files'],network:['网上邻居','network','app:network'],
    proxy:['宽带连接','proxy','app:proxy'],theme:['主题设置','theme','app:theme'],shelf:['随手栏','shelf','app:shelf'],
    desktop:['桌面','lcd','page:theme:desktop'],sounds:['开始菜单和声音','speaker','page:theme:sounds'],
    widget:['桌面小组件','widgets','page:theme:widgets'],layout:['分屏与快捷键','keys','page:theme:layout'],
    corner:['触发角','arrow','page:theme:corners'],touch:['触控操作','touch','page:theme:touch'],
    settings:['Omarchy 设置','omarchy','page:theme:omarchy'],plugins:['Omarchy 插件','box','page:theme:plugins'],
    themeUpdate:['更新和线材','box','page:theme:updates'],logi:['罗技设备','mouse','page:theme:logi'],
    about:['关于与诊断','help','page:theme:about'],input:['输入法','keys','page:theme:input'],
    terminal:['Ghostty','window','sample:Ghostty'],browser:['Brave','globe','sample:Brave'],
    packages:['软件包管理器','box','sample:packages'],security:['ClamAV','lock','sample:ClamAV'],
    lock:['锁定','lock','sample:lock'],power:['关闭计算机','power','sample:power']
}
const startGroups = {
    apps:['files','network','proxy','shelf','theme','terminal','browser'],
    appearance:['desktop','widget','sounds','theme'],trigger:['corner','touch','layout'],
    setup:['settings','theme','input','logi','plugins'],install:['packages','plugins'],
    remove:['packages','plugins'],update:['themeUpdate','packages'],learn:['about','layout'],
    system:['security','lock','power']
}
function startEntries(id) {
    if(id==='places') return state.favorite.map(key=>{
        const [,title,img]=section('files',key)
        return [key,title,img,'page:files:'+key]
    })
    return startGroups[id].map(k=>[k,...startTargets[k]])
}
function startItem([id,title,img,action],size=28) {
    return btn(action,icon(img,size)+`<span>${t(title)}</span>`,'entry')
}
function startList(id) {
    return startEntries(id).map(r=>startItem(r)).join('')||empty()
}
function startBody() {
    const id=state.pages.start
    if(state.query['find-start']) return `<div class="results">${findResults('start')}</div>`
    if(state.browse==='start') return titleLine('所有程序','','leave-browse')+
        `<div class="directory">${sections.start.map(r=>rowButton('start',r)).join('')}</div>`
    if(id) return titleLine(section('start',id)[1],'','home:start')+startList(id)
    switch(state.variant) {
        case 'A': return tiles('start',frequent.start,42)
        case 'B': return recentView('start')
        case 'C': return tiles('start',['files','browser','terminal','theme'],60)
        case 'D': return accordion('start')
        case 'E': return spotlight('start')
        case 'F': return `<div class="results">${rowList('start',historyItems('start'))}</div>`
        case 'G': return pairedView('start')
        case 'H': return segmented('start')
        case 'I': return rowList('start',['files','shelf','theme','terminal'])
        case 'J': return `<div class="launch-photo">${btn('page:files:pictures',`<img src="${wall(1)}" alt="">
            <span>${t('图片')}</span>`,'')}${tiles('start',['files','browser','terminal','theme'],35)}</div>`
    }
}
function startMenu() {
    return `<div class="start-menu"><div class="start-search">${btn('page:theme:sounds',avatar(),'','开始菜单和声音')}${search('find-start','搜索应用程序')}</div>
        <div class="start-body scroll">${startBody()}</div>
        <div class="start-foot">${state.browse==='start'?textAction('leave-browse','首页'):browseLink('start')}
            ${quick('sample:lock','lock','锁定')}${quick('sample:power','power','关闭计算机')}</div></div>`
}
