
function accordion(app) {
    const ids=shortcutsFor(app)
    return ids.map(id=>{
        const item=entry(app,id)
        const open=state.fold[app]===id
        const head=btn('fold:'+app+':'+id,thumb(item,32)+`<b>${t(item[1])}</b>
            <small>${subtext(app,item)}</small><i class="chevron"></i>`,'record disclosure','',open)
        if(!open) return head
        let detail=''
        if(app==='files') {
            detail=filesIn(id).slice(0,3).map(r=>rowButton(app,r)).join('')+textAction('open:'+id,'打开',true)
        } else if(app==='theme') {
            const sample=id==='desktop'?wallpaperStrip():forms.theme[id][0].slice(1,3).map(f=>field('theme',id,f)).join('')
            detail=sample+textAction('page:theme:'+id,'更多设置',true)
        } else if(app==='shelf') detail=shelfBody(id)
        else if(app==='start') detail=startList(id)
        else detail=`<p>${item[4]} · ${app==='network'?item[6]||t(item[5]):item[3]}</p>
            <div class="actions">${selectionTools(app,item)}${textAction('info:'+app+':'+id,'属性')}</div>`
        return head+`<div class="fold-body">${detail}</div>`
    }).join('')
}
function spotlight(app) {
    const ids=shortcutsFor(app)
    const id=ids.includes(state.selected[app])?state.selected[app]:ids[0]
    const current=entry(app,id)
    let content=''
    if(app==='theme') {
        const preview=id==='desktop'?wallPreview():thumb(current,72)
        content=`<div class="spot">${preview}<div><h2>${t(current[1])}</h2><p>${t(current[3])}</p>
            ${command(actionFor(app,id),'打开','',true)}</div></div>`
    } else if(app==='start'||app==='shelf') {
        content=`<div class="spot">${thumb(current,68)}<div><h2>${t(current[1])}</h2>
            ${app==='shelf'?`<p>${subtext(app,current)}</p>`:''}${command(actionFor(app,id),'打开','',true)}</div></div>`
    } else content=objectDetails(app,current)
    const picks=ids.map(id=>{
        const item=entry(app,id)
        return btn('select:'+app+':'+id,thumb(item,32)+`<span>${t(item[1])}</span>`,'pick','',id===current[0])
    }).join('')
    return content+`<div class="picks">${picks}</div>`
}
const segments={
    theme:[['common','常用'],['desktop','桌面壁纸'],['snap','窗口管理']],
    files:[['photos','最近使用'],['folders','收藏夹'],['drives','驱动器']],
    network:[['online','在线'],['offline','离线'],['route','路由']],
    proxy:[['fast','低延迟'],['all','全部节点'],['activity','流量']],
    shelf:[['notes','笔记本'],['tasks','待办事项'],['clipboard','剪贴板'],['temp','临时文件']],
    start:[['apps','应用程序'],['places','收藏夹'],['system','系统']]
}
function segmented(app) {
    const options=segments[app]
    const id=state.segment[app]||options[0][0]
    const tabs=options.map(([key,title])=>btn('segment:'+app+':'+key,t(title),'segment','',key===id))
    let body=''
    switch(id) {
        case 'common': body=essentials(); break
        case 'desktop': body=wallPreview()+wallpaperStrip(); break
        case 'snap': body=settingsForm(app,id); break
        case 'photos': body=galleryPhotos(recentPictures(6)); break
        case 'folders': body=fileGrid(state.favorite.map(key=>entry(app,key))); break
        case 'drives': body=fileGrid(Object.keys(drives).map(driveItem)); break
        case 'online': case 'offline': body=deviceList(peers.slice(1).filter(r=>!!r[6]===(id==='online'))); break
        case 'route': body=settingsForm(app,id)+formActions(app,id); break
        case 'fast': body=nodeList(nodes.filter(item=>item[state.measured?6:5]<80)); break
        case 'all': body=nodeList(nodes); break
        case 'activity': body=activity(); break
        default: body=app==='shelf'?shelfBody(id):startList(id)
    }
    return `<div class="touch-content scroll">${body}</div><nav class="dock">${tabs.join('')}</nav>`
}
function edgeView(app) {
    switch(app) {
        case 'theme': return wallPreview()+essentials()
        case 'files': return galleryPhotos(recentPictures(2))+rowList(app,shortcutsFor(app).slice(0,3))
        case 'network': return `<div class="actions">${networkToggle()}${textAction('page:network:route','出口节点',true)}</div>`+deviceList(peers.slice(1,4),true)
        case 'proxy': return routeSummary()+nodeList(nodes.slice(0,3))+textAction('latency','测延迟')
    }
}
function pairedView(app) {
    const pair=(id,other)=>{
        let body=''
        if(app==='theme'&&id==='desktop') body=wallPreview()+wallpaperStrip()+field('theme','desktop',['显示桌面图标',true])
        else if(app==='files') body=id==='pictures'?galleryPhotos([0,1,2,3,4,5,6]):fileGrid(filesIn(id),36)
        else if(app==='start') body=startList(id)
        else if(app==='shelf') body=shelfBody(id)
        else if(app==='network'&&id==='devices') body=deviceList(peers.slice(1),true)
        else if(app==='proxy'&&id==='groups') body=nodeList(nodes)
        else body=pageBody(app,id)+formActions(app,id)
        return `<section class="paired">${chooser(app,id,other)}<div class="scroll">${body}</div></section>`
    }
    return `<div class="twins">${pair(state.first[app]||sections[app][0][0],false)}${pair(state.second[app],true)}</div>`
}
function visualView(app) {
    if(app==='files') return galleryPhotos(recentPictures(5),'mosaic')
    if(app==='theme') return miniDesktop(true)+wallpaperStrip()
    const devices=app==='network'
    const source=devices?'luna-pc':'Mihomo'
    const destinations=devices?peers.slice(1):nodes
    const objects=destinations.map(item=>{
        const [id,label,img]=item
        const active=devices?!!item[6]:state.node===id
        const info=devices?item[6]||t(item[5]):latency(item)
        return btn(actionFor(app,id),icon(img,44)+`<span>${t(label)}</span><small>${info}</small>`,'endpoint','',active)
    }).join('')
    return `<div class="topology">${btn(devices?'info:network:local':'page:proxy:general',
        icon(devices?'pc':'router',68)+source,'origin')}<div class="endpoints">${objects}</div></div>`
}
function pageBody(app,id) {
    if(app==='files') {
        if(id==='pictures'&&!state.showList) return galleryPhotos(pictures.map((_,i)=>i))
        return state.showList?rowList(app,filesIn(id).map(r=>r[0])):fileGrid(filesIn(id))
    }
    if(app==='network'&&id==='devices') {
        return `<div class="actions">${networkToggle()}<select data-status aria-label="${t('筛选')}">${options(
            [['all','全部设备'],['on','在线'],['off','离线'],['out','出口节点']],state.statusFilter)}</select></div>`+deviceList(filterItems(app,id))
    }
    if(app==='proxy'&&id==='groups') return `<div class="actions">${proxyMode()}${textAction('latency','测延迟')}</div>`+nodeList(nodes)
    if(app==='proxy'&&id==='activity') return activity()
    return settingsForm(app,id)
}
function detailView(app,id) {
    let extra=''
    if(app==='files') {
        const saved=state.favorite.includes(id)
        extra=quick('list',state.showList?'apps':'menu',state.showList?'图标':'列表')+
            (id==='home'?quick('connect-drive','remote','连接网络驱动器'):quick('favorite:'+id,'star',saved?'从收藏夹移除':'添加到收藏夹',saved))
    }
    const title=app==='files'&&id==='home'?'位置':section(app,id)[1]
    const back=app==='files'&&state.history.length?'back':'home:'+app
    return titleLine(title,extra+toolsFor(app),back)+pageBody(app,id)+(collection(app,id)?'':formActions(app,id))
}
const headings={
    theme:'常用设置',files:'常用位置',network:'网络设备',proxy:'代理组',shelf:'随手栏',start:'应用程序'
}
function homeView(app) {
    const title=(label=headings[app])=>titleLine(label,toolsFor(app))
    switch(state.variant) {
        case 'A': return essentialView(app)
        case 'B': return title('最近使用')+recentView(app)
        case 'C': return title()+tiles(app,shortcutsFor(app))
        case 'D': return title()+accordion(app)
        case 'E': return title()+spotlight(app)
        case 'F': return finder(app)
        case 'G': return title()+pairedView(app)
        case 'H': return title()+segmented(app)
        case 'I': return title()+edgeView(app)
        case 'J': return title(app==='files'?'最近使用':app==='theme'?'桌面':headings[app])+visualView(app)
    }
}
function layout(app) {
    const id=state.pages[app]
    let body,css=''
    if(state.browse===app) body=finder(app,true)
    else if(app==='network'&&!state.connected&&(!id||id==='devices')) {
        body=titleLine('Tailscale',browseLink(app))+`<div class="disconnected">${icon('network',72)}
            <h2>${t('已断开')}</h2>${command('connect','连接','',true)}</div>`
    } else if(id) {
        css='detail'
        body=detailView(app,id)
    } else {
        css='landing'
        body=homeView(app)
    }
    return `<div class="canvas scroll ${css}"><div class="sheet">${body}</div></div>`
}

function wallPreview() {
    return btn('page:theme:desktop',`<img src="${wall()}" alt=""><span>${t(wallNames[state.wallpaper])}</span>`,'scenery','桌面壁纸')
}
function essentials() {
    return field('theme','desktop',['显示桌面图标',true])+field('theme','widgets',['显示小组件',true])+
        field('theme','sounds',['启用系统音效',true])+field('theme','snap',['启用边缘吸附',true])
}
function deviceList(entries,compact=false) {
    return entries.map(item=>{
        const [id,label,img,ip,os,status,time]=item
        return `<div class="device">${btn('info:network:'+id,icon(img,compact?30:37)+
            `<span><b>${label}</b><small>${os}</small></span>`,'device-name')}
            <span class="signal ${time?'live':''}">${t(status)}</span>
            ${btn('copy:'+id,ip+'<i class="copy-mark"></i>','ip','复制 IP')}</div>`
    }).join('')||empty()
}
function nodeList(entries) {
    return entries.map(item=>{
        const [id,label]=item
        return btn('switch:'+id,`<span class="radio"></span><b>${t(label)}</b>
            <span class="delay">${latency(item)}</span>`,'node','',state.node===id)
    }).join('')||empty()
}
function routeSummary() {
    const item=activeNode()
    return `<div class="route-summary">${icon('proxy',56)}<div>
        <small>Mihomo · PROXY</small><h2>${t(item[1])}</h2></div>
        <strong>${latency(item)}</strong></div>`
}
function essentialView(app) {
    switch(app) {
        case 'theme': return titleLine('个性化',toolsFor(app))+
            `<div class="personal">${wallPreview()}<div>${essentials()}</div></div>`+
            `<div class="jump-links">${['layout','input','edge'].map(id=>rowButton(app,entry(app,id),'',false,'<i class="chevron"></i>')).join('')}</div>`
        case 'files': return titleLine('收藏夹',toolsFor(app))+fileGrid(state.favorite.map(key=>entry(app,key)),57)+
            `<div class="subhead">${t('最近使用')}</div>`+galleryPhotos(recentPictures(3))
        case 'network': return titleLine('luna-pc',networkToggle()+toolsFor(app))+
            `<div class="identity">Tailscale · 100.80.0.1</div>`+deviceList(peers.slice(1))
        case 'proxy': return titleLine('当前线路',proxyMode()+toolsFor(app))+routeSummary()+
            `<div class="subhead">${textAction('page:proxy:groups','全部节点',true)}${textAction('latency','测延迟')}</div>`+
            nodeList(nodes.filter(item=>item[0]!==state.node).slice(0,3))
    }
}
