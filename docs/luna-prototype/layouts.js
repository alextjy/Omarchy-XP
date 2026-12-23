// Every entry uses the same rail, heading, scroll area and conditional actions.
const railGroups = {
    files:[
        ['常用位置',['pictures','download','bin']],
        ['其他位置',['home','documents','audio','video','desktop']],
        ['驱动器',['system','backup','nas']]
    ],
    theme:themeGroups,
    network:[['Tailscale',['devices','general','route','access']],['管理',['advanced','account','tools']]],
    proxy:[['Mihomo',['groups','activity','general']],['连接设置',['ports','tun','controller','advanced']]],
    shelf:[['记录',['notes','tasks']],['暂存',['clipboard','temp']]],
    start:[['常用',['apps','places','setup','system']],['个性化',['appearance','trigger']],['管理',['install','remove','update','learn']]]
}
function railDetail(app,id,summary) {
    if(app==='files') return id==='home'?'':filesIn(id).length
    if(app==='shelf') return escapeText(shelfSummary(id))
    if(app==='start') return startEntries(id).length
    return t(summary)
}
function railLink(app,id) {
    const [,title,img,summary]=section(app,id)
    const active=page(app)===id
    const size={A:20,B:17,C:33,D:19,E:25}[state.variant]
    const detail=state.variant==='E'?railDetail(app,id,summary):''
    const sub=detail!==''?`<small>${detail}</small>`:''
    return btn('page:'+app+':'+id,icon(img,size)+`<span>${t(title)}</span>${sub}`,'rail-link','',active)
}
function groupToggle(key,title,open) {
    return btn('expand:'+key,t(title)+'<i class="chevron"></i>','group-switch','',null,`aria-expanded="${open}"`)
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
    const groups=railGroups[app]
    const style=state.variant
    const activeGroup=groups.findIndex(([,ids])=>ids.includes(page(app)))
    const compactFiles=app==='files'&&style==='A'
    const allPlaces=!!state.expanded.places
    const content=groups.map(([title,ids],i)=>{
        if(compactFiles&&!allPlaces&&i>0) return i===activeGroup?railLink(app,page(app)):''
        const key=app+'-'+i
        const collapsible=style==='D'||app==='theme'&&style!=='B'||app==='start'&&style==='C'
        let head=''
        if(compactFiles&&i===0) {
            head=groupToggle('places',allPlaces?'全部位置':title,allPlaces)
        } else if(collapsible) {
            const open=state.expanded[key]??(activeGroup===i)
            head=groupToggle(key,title,open)
            if(!open) return head
        } else if((style==='A'||style==='B')&&app!=='shelf'&&(!i||app==='files'||app==='theme')) {
            const label=app==='start'?'开始菜单':title
            head=`<h3>${t(label)}</h3>`
        }
        return head+ids.map(id=>railLink(app,id)).join('')
    }).join('')
    let options=app==='files'&&(!compactFiles||allPlaces)?fileOptions():''
    if(options&&style==='D') options=`<details><summary>${t('文件夹选项')}</summary>${options}</details>`
    return `<nav class="rail scroll" aria-label="${t(apps[app])}">${content}${options}</nav>`
}
function deviceRow(item) {
    const [id,label,img,ip,os,status,time]=item
    const touch=state.variant==='C'
    const detail=state.variant==='B'?time:os
    const name=btn('info:network:'+id,icon(img,touch?52:34)+
        `<span><b>${label}</b><small>${detail}</small></span>`,'device-name')
    const indicator=state.variant==='D'?'':`<span class="signal ${time?'live':''}">${t(status)}</span>`
    const address=btn('copy:'+id,ip+icon('copy',16),'ip','复制 IP')
    return `<div class="device">${name}${indicator}${address}</div>`
}
function nodeRow(item) {
    const [id,label,img,code]=item
    const symbol=state.variant==='B'?'<i class="radio"></i>':icon(img,state.variant==='C'?49:32)
    const extra=state.variant==='B'?`<small>${code}</small>`:''
    const active=id===state.node
    return btn('switch:'+id,`${symbol}<b>${t(label)}</b>${extra}<span class="delay">${latency(item)}</span>
        ${active?icon('check',18):''}`,'node','',active)
}
function connections(app) {
    if(app==='network'&&!state.connected) return `<div class="disconnected">${icon('network',62)}<h2>${t('已断开')}</h2>${command('connect','连接','',true)}</div>`
    const entries=filterItems(app)
    if(!entries.length) return empty()
    const device=app==='network'
    if(state.variant==='E') {
        const current=entries.find(r=>r[0]===state.selected[app])||entries[0]
        const rows=entries.map(item=>{
            const [id,title,img]=item
            const extra=device?item[3]:latency(item)
            return btn('select:'+app+':'+id,icon(img,25)+t(title)+`<small>${extra}</small>`,'result','',id===current[0])
        })
        return objectDetails(app,current)+rows.join('')
    }
    const list=rows=>`<div class="connections">${rows.map(device?deviceRow:nodeRow).join('')}</div>`
    if(state.variant!=='D') return list(entries)
    const groups=device?['本机','在线','离线']:['亚洲','北美洲','欧洲']
    return groups.map(title=>{
        const rows=entries.filter(r=>{
            if(device) return r[5]===title
            const region={sea:'北美洲',de:'欧洲'}[r[0]]||'亚洲'
            return region===title
        })
        return rows.length?groupBox(title,list(rows)):''
    }).join('')
}
function paneHead(app,id) {
    const label=app==='files'&&id==='home'?'搜索文件或位置':searchLabels[app]
    const lookup=search('find-'+app,collection(app,id)||panel(app)?label:'搜索设置')
    const title=section(app,id)[1]
    let actions=''
    if(app==='network'&&id==='devices'&&state.connected) {
        const filter=[['all','全部设备'],['on','在线'],['off','离线'],['out','出口节点']]
        actions=networkToggle()+`<select data-status aria-label="${t('筛选')}">${options(filter,state.statusFilter)}</select>`+
            quick('refresh','refresh','刷新')
    }
    if(app==='proxy'&&id==='groups') actions=proxyMode()+textAction('latency','测延迟','signal')
    if(app==='shelf'&&id==='notes') actions=quick('add-note','edit','新建笔记本')
    const hidden=app==='network'&&id==='devices'&&!state.connected
    return `<header class="pane-head"><h2>${t(title)}</h2>${actions}${hidden?'':lookup}</header>`
}
function filteredFiles() {
    const id=page('files')
    const entries=filesIn(id)
    if(id==='home'&&state.query['find-files']?.trim()) entries.push(...Object.keys(folders).flatMap(filesIn))
    return entries.filter(([,name])=>matches('find-files',name))
}
function paneContents(app,id,query) {
    if(app==='files') return fileContents(filteredFiles(),fileView(id))
    if(app==='shelf') return query?shelfResults():shelfBody(id)
    if(app==='start') return startBody(id,query)
    if(collection(app,id)) return connections(app)
    if(query) return findSections(app)
    if(id==='activity') return activity()
    return settingsForm(app,id)
}
function layout(app) {
    const id=page(app)
    const query=state.query['find-'+app]?.trim()
    const contents=paneContents(app,id,query)
    const form=!panel(app)&&!collection(app,id)&&!query
    const immediate=form&&!deferred(app,id)
    const actions=form?formActions(app,id):''
    const selection=app==='files'?fileActions():''
    const atTop=state.variant==='D'
    const atBottom=!atTop&&!(state.variant==='B'&&app==='files'&&fileView(id)==='list')
    return `<div class="split split-${app}">${navigation(app)}<section class="pane">
        ${paneHead(app,id)}${atTop?selection:''}
        <div class="content scroll" data-section="${id}">${contents}${immediate?actions:''}</div>
        </section></div>${atBottom?selection:''}${immediate?'':actions}`
}
