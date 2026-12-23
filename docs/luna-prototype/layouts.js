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
    return btn('page:'+app+':'+id,icon(img,state.variant==='B3'?21:17)+`<span>${t(title)}</span>`,'rail-link','',page(app)===id)
}
function fileOptions() {
    const id=page('files')
    const list=fileView(id)==='list'
    const saved=state.favorite.includes(id)
    const star=id==='home'||id==='bin'?'':textAction('favorite:'+id,saved?'从收藏夹移除':'添加到收藏夹','star')
    return `<div class="file-options">${textAction('list',list?'图标':'列表',list?'apps':'menu')}
        ${star}${textAction('connect-drive','连接网络驱动器','remote')}</div>`
}
function navigation(app) {
    const content=railGroups[app].map(([title,ids],i)=>{
        const key=app+'-'+i
        const rows=ids.map(id=>railLink(app,id)).join('')
        if(state.variant==='B4') {
            const open=state.expanded[key]??true
            return btn('expand:'+key,t(title)+'<i class="chevron"></i>','group-switch','',null,`aria-expanded="${open}"`)+(open?rows:'')
        }
        const visible=i===0||app==='files'||app==='theme'
        return (visible?`<h3>${t(title)}</h3>`:'')+rows
    }).join('')
    return `<nav class="rail scroll" aria-label="${t(apps[app])}">${content}${app==='files'?fileOptions():''}</nav>`
}
function deviceRow([id,label,img,ip,os,status,time]) {
    const detail=state.variant==='B3'?[os,time].filter(Boolean).join(' · '):time
    const name=`<span class="device-name">${icon(img,state.variant==='B3'?36:26)}<span><b>${label}</b><small>${detail}</small></span></span>`
    const signal=state.variant==='B4'?'':`<span class="signal ${time?'live':''}">${t(status)}</span>`
    return btn('select:network:'+id,name+signal+`<span class="ip">${ip}</span>`,'device','',id===state.selected.network)
}
function nodeRow(item) {
    const [id,label,img,code,city]=item
    const symbol=state.variant==='B3'?icon(img,36):'<i class="radio"></i>'
    const detail=state.variant==='B3'?city+' · '+code:code
    const extra=state.variant==='B5'?'':`<small>${detail}</small>`
    const active=id===state.node
    return btn('switch:'+id,`${symbol}<span class="route"><b>${t(label)}</b>${extra}</span>
        <span class="delay">${latency(item)}</span>${active?icon('check',18):''}`,'node','',active)
}
function groupedList(titles,items,index,renderRows) {
    return titles.map((title,i)=>{
        const rows=items.filter(item=>index(item)===i)
        return rows.length?groupBox(title,renderRows(rows)):''
    }).join('')
}
function connections(app) {
    if(app==='network'&&!state.connected) return `<div class="disconnected">${icon('network',62)}<h2>${t('已断开')}</h2>${command('connect','连接','',true)}</div>`
    const entries=filterItems(app)
    if(!entries.length) return empty()
    const device=app==='network'
    const list=rows=>`<div class="connections">${rows.map(device?deviceRow:nodeRow).join('')}</div>`
    if(state.variant!=='B4') return list(entries)
    if(device) {
        const groups=['本机','在线','离线']
        return groupedList(groups,entries,item=>groups.indexOf(item[5]),list)
    }
    return groupedList(['亚洲','北美洲','欧洲'],entries,item=>({sea:1,de:2}[item[0]]||0),list)
}
function paneHead(app,id) {
    const label=app==='files'&&id==='home'?'搜索文件或位置':searchLabels[app]
    const lookup=search('find-'+app,collection(app,id)?label:'搜索设置')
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
function filteredFiles() {
    const id=page('files')
    const entries=filesIn(id)
    if(id==='home'&&state.query['find-files']?.trim()) entries.push(...Object.keys(folders).flatMap(filesIn))
    return sortFiles(entries.filter(([,name])=>matches('find-files',name)))
}
function paneContents(app,id,query) {
    if(app==='files') return fileContents(filteredFiles(),fileView(id))
    if(collection(app,id)) return connections(app)
    if(query) return findSections(app)
    if(id==='activity') return activity()
    return settingsForm(app,id)
}
function layout(app) {
    const id=page(app)
    const query=state.query['find-'+app]?.trim()
    let footer=''
    if(app==='files') footer=fileActions()
    else if(app==='network'&&id==='devices') footer=deviceActions()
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
