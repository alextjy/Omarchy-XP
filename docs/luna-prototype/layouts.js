const railGroups = {
    files:[
        ['常用位置',['pictures','download','bin']],
        ['其他位置',['home','documents','audio','video','desktop']],
        ['驱动器',['system','backup','nas']]
    ],
    theme:themeGroups,
    network:[['Tailscale',['devices','general','route','access']],['管理',['advanced','account','tools']]],
    proxy:[['Mihomo',['groups','activity','general']],['连接设置',['ports','tun','controller','advanced']]]
}
function railLink(app,id) {
    const [,title,img]=section(app,id)
    const current=page(app)
    const active=app==='files'?folderChain(current)[1]||'home':current
    return btn('page:'+app+':'+id,icon(img,21)+`<span>${t(title)}</span>`,'rail-link','',active===id)
}
function fileOptions() {
    const id=page('files')
    const saved=state.favorite.includes(id)
    const star=id==='home'||id==='bin'?'':textAction('favorite:'+id,saved?'从收藏夹移除':'添加到收藏夹','star')
    const tools=id==='bin'?textAction('empty-bin','清空回收站','bin'):textAction('file-menu','文件工具','toolbox')
    return `<div class="file-options">${wholeStudy?tools:''}${star}${textAction('connect-drive','连接网络驱动器','remote')}</div>`
}
function navigation(app) {
    const content=railGroups[app].map(([title,ids],i)=>{
        const rows=ids.map(id=>railLink(app,id)).join('')
        const visible=i===0||app==='files'||app==='theme'
        return (visible?`<h3>${t(title)}</h3>`:'')+rows
    }).join('')
    return `<nav class="rail scroll" aria-label="${t(apps[app])}">${content}${app==='files'?fileOptions():''}</nav>`
}
function deviceRow([id,label,img,ip,os,status,time]) {
    const detail=[os,time].filter(Boolean).join(' · ')
    const name=`<span class="device-name">${icon(img,36)}<span><b>${label}</b><small>${detail}</small></span></span>`
    const signal=`<span class="signal ${time?'live':''}">${t(status)}</span>`
    return btn('select:network:'+id,name+signal+`<span class="ip">${ip}</span>`,'device','',id===state.selected.network)
}
function nodeRow(item) {
    const [id,label,img,code,city]=item
    const symbol=icon(img,36)
    const detail=city+' · '+code
    const extra=`<small>${detail}</small>`
    const active=id===state.node
    return btn('switch:'+id,`${symbol}<span class="route"><b>${t(label)}</b>${extra}</span>
        <span class="delay">${latency(item)}</span>${active?icon('check',18):''}`,'node','',active)
}
function connections(app) {
    if(app==='network'&&!state.connected) return `<div class="disconnected">${icon('network',62)}<h2>${t('已断开')}</h2>${command('connect','连接','',true)}</div>`
    const entries=filterItems(app)
    if(!entries.length) return empty()
    const row=app==='network'?deviceRow:nodeRow
    return `<div class="connections">${entries.map(row).join('')}</div>`
}
function paneHead(app,id) {
    const lookup=search('find-'+app,collection(app,id)?searchLabels[app]:'搜索设置')
    const title=section(app,id)[1]
    let actions=''
    if(app==='network'&&id==='devices'&&state.connected) {
        const filter=[['all','全部设备'],['on','在线'],['off','离线'],['out','出口节点']]
        actions=networkToggle()+`<select data-status aria-label="${t('筛选')}">${options(filter,state.statusFilter)}</select>`+
            quick('refresh','refresh','刷新')
    }
    if(app==='proxy'&&id==='groups') actions=proxyMode()
    const hidden=app==='network'&&id==='devices'&&!state.connected
    return `<header class="pane-head"><h2>${t(title)}</h2>${actions}${hidden?'':lookup}</header>`
}
function paneContents(app,id,query) {
    if(collection(app,id)) return connections(app)
    if(query) return findSections(app)
    if(id==='activity') return activity()
    return settingsForm(app,id)+(wholeStudy?settingExtras(app,id):'')
}
function layout(app) {
    const id=page(app)
    if(studyTools[app]) return toolWindow(app,id)
    if(app==='files') return `<div class="split split-files">${navigation(app)}<section class="pane">${explorerBody()}</section></div>`
    const query=state.query['find-'+app]?.trim()
    let footer=''
    if(app==='network'&&id==='devices') footer=deviceActions()
    else if(app==='proxy'&&id==='groups') {
        const current=nodes.find(node=>node[0]===state.node)
        footer=`<div class="selection-bar"><span>${t('使用中')} · ${t(current[1])} · ${latency(current)}</span>
            ${textAction('latency','测延迟','signal')}</div>`
    } else if(!query) footer=formActions(app,id)
    return `<div class="split split-${app}">${navigation(app)}<section class="pane">
        ${paneHead(app,id)}
        <div class="content scroll" data-section="${id}">${paneContents(app,id,query)}</div>
        ${footer}</section></div>`
}
