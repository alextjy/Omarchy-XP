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
function tempFiles() {
    return [...state.files,'azul.webp','Luna.pdf']
}
function shelfResults(id) {
    const entries={
        notes:state.notes.map((_,i)=>noteValue(i)),tasks:state.tasks.map((_,i)=>taskValue(i)),
        clipboard:clipboardItems(),temp:tempFiles()
    }
    return entries[id].map((value,i)=>{
        if(!matches('find-shelf',section('shelf',id)[1],value)) return ''
        if(id==='clipboard'&&state.starredOnly&&!state.starred.includes(i)) return ''
        return btn('locate:'+id+':'+i,escapeText(value),'result')
    }).join('')||empty()
}
function shelfBody(id) {
    if(state.query['find-shelf']?.trim()) return shelfResults(id)
    if(id==='notes') {
        const choices=state.notes.map((n,i)=>{
            const label=escapeText(noteValue(i).split('\n')[0])||t('未命名')
            return `<option value="${i}" ${state.note===i?'selected':''}>${label}</option>`
        })
        const selector=state.notes.length>1?`<select data-note aria-label="${t('笔记本')}">${choices.join('')}</select>`:''
        return selector+`<textarea data-notepad aria-label="${t('笔记本')}" placeholder="${t('写下笔记')}">${escapeText(noteValue())}</textarea>`
    }
    if(id==='tasks') {
        const tasks=state.tasks.map((x,i)=>`<label class="task-entry"><input type="checkbox" data-task="${i}" ${state.done.includes(i)?'checked':''}>
            <span>${escapeText(taskValue(i))}</span></label>`).join('')
        return `<form data-add><input name="task" value="${escapeText(state.taskDraft)}" aria-label="${t('添加待办事项')}" placeholder="${t('添加待办事项')}" autocomplete="off"><button aria-label="${t('添加')}" class="cmd">+</button></form>${tasks}`
    }
    if(id==='clipboard') {
        return clipboardItems().map((text,i)=>{
            if(state.starredOnly&&!state.starred.includes(i)) return ''
            const source=['Ghostty','Omarchy XP','Brave'][i]||'Omarchy XP'
            return `<div class="clip">${btn('clip:'+i,escapeText(text)+`<small>${t('可能来自')} ${source}</small>`,'clip-text')}
                ${quick('star:'+i,'star','收藏片段',state.starred.includes(i))}</div>`
        }).reverse().join('')||empty()
    }
    const files=tempFiles().map((file,i)=>{
        if(i>=state.files.length) {
            const key=i===state.files.length?'pictures-1':'documents-1'
            return btn('open:'+key,thumb(fileItem(key),28)+file,'result',file,null,`data-temp="${i}"`)
        }
        return `<div class="info" data-temp="${i}" tabindex="-1">${icon('sheet')}<span>${escapeText(file)}</span>${quick('remove:'+i,'close','移除')}</div>`
    }).join('')
    return `<div class="drop" data-drop>${icon('folder',26)}${t('拖入文件，在这里暂存一份副本。')}</div>${files}`
}
function shelf() {
    const actions={
        notes:quick('add-note','edit','新建笔记本'),
        clipboard:quick('stars','star','仅显示收藏',state.starredOnly)+quick('sync','phone','与手机同步新复制的文本')
    }
    const columns=sections.shelf.map(([id,title,img])=>`<section class="module" aria-label="${t(title)}">
        <header>${icon(img,state.variant==='B3A3'?26:22)}<h3>${t(title)}</h3>${actions[id]||''}</header>
        <div class="module-body scroll" data-section="${id}">${shelfBody(id)}</div></section>`)
    return `<div class="shelf"><div class="shelf-bar">${icon('shelf',20)}<b>${t('随手栏')}</b>
        ${search('find-shelf',searchLabels.shelf)}${quick('page:theme:edge','gear','主题设置')}
        ${btn('pin',icon('pin',21)+`<span>${t(state.pinned?'已固定':'固定')}</span>`,'shelf-pin',state.pinned?'取消固定':'固定',state.pinned)}
        ${quick('dismiss','close','关闭')}</div>
        <div class="shelf-columns">${columns.join('')}</div></div>`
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
    packages:['软件包管理器','box','sample:packages'],security:['ClamAV','shield','sample:ClamAV'],
    lock:['锁定','lock','sample:lock'],power:['关闭计算机','power','sample:power']
}
const startGroups = {
    apps:['files','network','proxy','shelf','theme','terminal','browser'],
    appearance:['desktop','widget','sounds','theme'],trigger:['corner','touch','layout'],
    setup:['settings','theme','input','logi','plugins'],install:['packages','plugins'],
    remove:['packages','plugins'],update:['themeUpdate','packages'],learn:['about','layout'],
    system:['security','lock','power']
}
function startItem(title,img,action,path='') {
    const caption=path?`<small>${path}</small>`:''
    const arrow=action.startsWith('page:start:')?'<i class="chevron"></i>':''
    const size={B3A1:28,B3A2:25,B3A3:32}[state.variant]
    const current=path&&state.variant==='B3A2'&&action==='page:files:'+page('files')
    return btn(action,icon(img,size)+`<span>${t(title)}${caption}</span>`+arrow,'entry',path?t(title)+' · '+path:'',null,current?'aria-current="page"':'')
}
function omarchyMenu() {
    if(state.query['find-start']?.trim()) {
        const matchesQuery=Object.entries(startTargets).filter(([key,[label]])=>matches('find-start',key,label))
        const files=state.favorite.filter(key=>matches('find-start',folderPath(key),section('files',key)[1]))
        return matchesQuery.map(([,target])=>startItem(...target)).join('')+files.map(placeItem).join('')||empty()
    }
    const id=page('start')
    if(id==='root') return sections.start.map(([key,title,img])=>startItem(title,img,'page:start:'+key)).join('')
    const back=btn('page:start:root',icon('back',19)+t(section('start',id)[1]),'entry return',t('返回')+' · Omarchy')
    return back+startGroups[id].map(key=>startItem(...startTargets[key])).join('')
}
function placeItem(key) {
    const [,title,img]=section('files',key)
    return startItem(title,img,'page:files:'+key,folderPath(key))
}
function startMenu() {
    const favorites=state.favorite.map(placeItem).join('')||empty('暂无收藏')
    return `<div class="start-menu"><div class="start-bar">${btn(wholeStudy?'avatars':'page:theme:sounds',avatar(),'','开始菜单和声音')}
        <b>Guest</b>${search('find-start',searchLabels.start)}</div>
        <div class="menu-columns">
            <nav class="omarchy-menu scroll" aria-label="Omarchy" data-level="${state.query['find-start']?'search':page('start')}">${omarchyMenu()}</nav>
            <nav class="places" aria-label="${t('收藏夹')}">
                <div class="scroll">${favorites}</div>${startItem(...startTargets.theme)}
            </nav>
        </div>
        <div class="start-footer">${btn(wholeStudy?'app:security':'sample:ClamAV',icon('shield',22)+'<span>ClamAV</span>','small','ClamAV')}
            ${btn(wholeStudy?'page:packages:updates':'sample:packages',icon('box',22)+`<span>${t('更新')}</span>`,'small','软件包管理器')}
            ${textAction(wholeStudy?'surface:lock':'sample:lock','锁定','lock')}${textAction(wholeStudy?'surface:power':'sample:power','关闭计算机','power')}</div></div>`
}
