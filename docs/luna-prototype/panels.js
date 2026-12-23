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
    if(id==='tasks') return state.tasks.map((_,i)=>taskValue(i)).find((_,i)=>!state.done.includes(i))||t('已完成')
    if(id==='temp') return state.files[0]||'azul.webp'
    return clipboardItems().at(-1)
}
function shelfResults() {
    const list={
        notes:state.notes.map((_,i)=>noteValue(i)),tasks:state.tasks.map((_,i)=>taskValue(i)),
        clipboard:clipboardItems(),temp:tempFiles()
    }
    return Object.entries(list).flatMap(([id,values])=>{
        const [,title,img]=section('shelf',id)
        return values.map((value,i)=>{
            if(!matches('find-shelf',title,value)) return ''
            return btn('locate:'+id+':'+i,icon(img,20)+`<span>${escapeText(value)}</span><small>${t(title)}</small>`,'result')
        })
    }).join('')||empty()
}
function tempFiles() {
    return [...state.files,'azul.webp','Luna.pdf']
}
function shelfBody(id) {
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
    const files=tempFiles().map((file,i)=>{
        if(i>=state.files.length) {
            const key=i===state.files.length?'pictures-1':'documents-1'
            return btn('open:'+key,thumb(fileItem(key),28)+file,'result',file,null,`data-temp="${i}"`)
        }
        return `<div class="info" data-temp="${i}" tabindex="-1">${icon('sheet')}<span>${escapeText(file)}</span>${quick('remove:'+i,'close','移除')}</div>`
    }).join('')
    return `<div class="drop" data-drop>${icon('folder',32)}${t('拖入文件，在这里暂存一份副本。')}</div>${files}`
}
function shelf() {
    return `<div class="shelf"><div class="shelf-bar">${icon('shelf',20)}<b>${t('随手栏')}</b>
        ${quick('pin','pin','保持展开',state.pinned)}${quick('page:theme:edge','gear','主题设置')}
        ${btn('dismiss','','win-btn close','关闭')}</div>${layout('shelf')}</div>`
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
        return ['place-'+key,title,img,'page:files:'+key]
    })
    return startGroups[id].map(k=>[k,...startTargets[k]])
}
function startItem([id,title,img,action],selected) {
    const size={A:32,B:23,C:46,D:27,E:27}[state.variant]
    const preview=state.variant==='E'
    return btn(preview?'select:start:'+id:action,icon(img,size)+`<span>${t(title)}</span>`,'entry','',
        preview?selected===id:null,preview?`data-launch="${action}"`:'')
}
function startBody(id,query) {
    let entries=startEntries(id)
    if(query) {
        entries=Object.entries(startTargets).map(([key,values])=>[key,...values]).concat(startEntries('places'))
            .filter(([key,label])=>matches('find-start',key,label))
    }
    if(!entries.length) return empty()
    const current=entries.find(r=>r[0]===state.selected.start)||entries[0]
    const list=rows=>`<div class="entries">${rows.map(row=>startItem(row,current[0])).join('')}</div>`
    if(state.variant==='E') {
        const [,label,img,action]=current
        return `<div class="launch">${icon(img,52)}<h2>${t(label)}</h2>${command(action,'打开','',true)}</div>`+list(entries)
    }
    if(state.variant==='D'&&id==='apps'&&!query) {
        return groupBox('Omarchy XP',list(entries.slice(0,5)))+groupBox('应用程序',list(entries.slice(5)))
    }
    return list(entries)
}
function startMenu() {
    return `<div class="start-menu"><div class="start-bar">${btn('page:theme:sounds',avatar(),'','开始菜单和声音')}
        <b>Guest</b>${textAction('sample:lock','锁定','lock')}${textAction('sample:power','关闭计算机','power')}</div>
        ${layout('start')}</div>`
}
