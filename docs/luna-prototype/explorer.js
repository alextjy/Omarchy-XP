const drives = {
    system:['Omarchy','drive',187,476,'NVMe · ext4'],
    backup:['Archive','thumb',642,931,'USB · exFAT'],
    nas:['Studio NAS','remote',1176,2048,'SMB · studio']
}
const folders = {
    documents:['Field notes.md','Luna.pdf','Studio.txt','2026.ics'],
    download:['omarchy.iso','luna-nearby.apk','Azul.webp'],
    pictures:pictures.map(p=>p.slice(3)+'.webp'),
    audio:['Prelude.flac','Sea breeze.ogg','Nocturne.flac'],
    video:['Taipei.mp4','Autumn.webm'], desktop:['Omarchy XP.desktop','Notes.md'],
    system:['home','etc','usr','var'],backup:['2026-12.zip','Luna.tar.gz'],
    nas:['Studio.png','Readme.md'], bin:['Draft.txt']
}
const peers = [
    ['local','luna-pc','pc','100.80.0.1','Linux','本机',''],
    ['studio','studio','lcd','100.80.0.2','macOS','在线','8 ms'],
    ['pixel','Pixel 9','phone','100.80.0.3','Android','在线','18 ms'],
    ['nas','nas','tower','100.80.0.4','Linux','在线','12 ms'],
    ['laptop','laptop','laptop','100.80.0.5','Windows','离线','']
]
const nodes = [
    ['tokyo','东京 01','globe','JP · 01','Tokyo',31,29],
    ['hk','香港 02','globe','HK · 02','Hong Kong',21,23],
    ['osaka','大阪 01','globe','JP · 02','Osaka',45,38],
    ['sg','新加坡 01','globe','SG · 01','Singapore',62,59],
    ['sea','西雅图 03','globe','US · 03','Seattle',147,152],
    ['de','法兰克福 02','globe','DE · 02','Frankfurt',203,187]
]
function driveItem(id) {
    const [name,img,free,total,type]=drives[id]
    return [id,name,img,`${free} GB ${t('可用')} / ${total} GB`,type]
}
function places() {
    return state.favorite.map(id=>section('files',id)).concat(Object.keys(drives).map(driveItem))
}
function filesIn(id) {
    if (id==='home') return places()
    return folders[id].map((file,i)=>{
        const img = id==='pictures'?'photo':id==='audio'?'music':id==='video'?'play':id==='system'?'folder':'sheet'
        return [id+'-'+i,file,img,((i*37+18)%83/10+1).toFixed(1)+' MB']
    })
}
function items(app,id=page(app)) {
    if (app==='files') return filesIn(id)
    if (app==='network') return peers
    return nodes
}
function thumb(item,size=40) {
    const [id,,img]=item
    if (id.startsWith('pictures-')) {
        return `<img alt="" class="thumbnail" style="width:${size*1.5}px" src="${wall(+id.split('-')[1])}">`
    }
    return icon(img,size)
}
function meter(id) {
    const [,,free,total] = drives[id]
    return `<span class="meter"><i style="width:${100*(total-free)/total}%"></i></span>`
}
function groupTitle(text) {
    return `<h3 class="group-title">${t(text)}</h3>`
}
function fileListMode() {
    return state.variant==='B' ? !state.showList : state.showList
}
function locationBar(id) {
    if(['B','H'].includes(state.variant)) {
        return `<div class="toolbar location compact-bar">${id==='home'?icon('files',23):quick('page:files:home','back','我的电脑')}
            <b>${t(section('files',id)[1])}</b>${search('files','按名称筛选')}
            ${quick('list',fileListMode()?'apps':'menu',fileListMode()?'图标':'列表',fileListMode())}</div>`
    }
    return `<div class="toolbar location">${btn('back',icon('back',25),'small','后退',null,
        id==='home'&&!state.history.length?'disabled':'')}
        ${btn('forward',icon('next',25),'small','前进',null,state.future.length?'':'disabled')}
        ${icon(section('files',id)[2])}${chooser('files',id)}${search('files','按名称筛选')}
        ${quick('list',fileListMode()?'apps':'menu',fileListMode()?'图标':'列表',fileListMode())}</div>`
}
function fileTile(item,size=41) {
    const [id,name,,detail]=item
    const active=state.selected.files===id && state.filePicked
    const action = state.variant==='E' ? 'select:files:'+id : 'open:'+id
    return btn(action,thumb(item,size)+`<span><b>${t(name)}</b>${drives[id]?meter(id):''}${detail?`<small>${detail}</small>`:''}</span>`,
        'file-tile'+(drives[id]?' disk':''),'',!!active)
}
function fileGrid(id,entries,view='') {
    const favorites=entries.filter(it=>!drives[it[0]])
    const devices=entries.filter(it=>drives[it[0]])
    const grid=(rows,name,kind)=>rows.length ? (id==='home'?groupTitle(name):'')+
        `<div class="file-grid ${kind} ${view}">${rows.map(r=>fileTile(r,view==='large'?55:42)).join('')}</div>` : ''
    return grid(favorites,'收藏夹','folders')+grid(devices,'设备和驱动器','drives') || empty()
}
function fileActions(id) {
    const favorite=state.favorite.includes(id)
    if (id==='home') return command('page:files:bin','回收站','bin')+command('connect-drive','连接网络驱动器','remote')
    return command('page:files:home','我的电脑','files')+command('favorite:'+id,favorite?'从收藏夹移除':'添加到收藏夹','star')
}
function listInfo(app,item) {
    const [id,name,img,addr,system,status]=item
    if(app==='files') return `<span>${t(name)}</span><small>${drives[id]?meter(id):''}${addr||t('文件夹')}</small>`
    if(app==='network') return `<b>${name}</b><span class="${status==='离线'?'muted':'online'}">${t(status)}</span><span>${addr}</span><small>${system}</small>`
    const ms=item[state.measured?6:5]
    return `<b>${t(name)}</b><small>${addr}</small><span class="latency"><i style="width:${Math.min(100,ms*.45)}%"></i></span>
        <span class="${ms<80?'online':''}">${ms} ms</span><span class="online">${id===state.node?icon('ok',17)+t('使用中'):''}</span>`
}
function selectionTools(app,item,properties=true) {
    if(!item) return ''
    const id=item[0]
    if(app==='files') return command('open:'+id,'打开','folder',true)
    if(app==='network') return command('copy:'+id,'复制 IP','copy')+
        command('ping:'+id,'测试连接','signal',true,id==='local'||!state.connected)+(properties?command('info:network:'+id,'属性'):'')
    return command('latency','测延迟','clock')+command('switch:'+id,id===state.node?'使用中':'切换节点','arrow',true,id===state.node)
}
function objectDetails(app,r,tools=true) {
    if(!r) return empty()
    const [id,name,img,value,os,status,time] = r
    let media=thumb(r,68), detail=''
    if(app==='files') {
        if(id==='pictures'||id.startsWith('pictures-')) media=`<img class="inspect-photo" src="${wall(id==='pictures'?1:+id.split('-')[1])}" alt="">`
        detail=(drives[id]?meter(id):'')+`<p>${value||t('文件夹')}</p><p>${os||''}</p>`
        if(folders[id]) detail+=`<div class="sample-files">${filesIn(id).slice(0,3).map(f=>link('open:'+f[0],f[1],f[2])).join('')}</div>`
    }
    if(app==='network') detail=`<p>${os} · ${t(status)}</p><p>${value}</p><p>${id}.example.ts.net</p><p>${time? t('直连')+' · '+time:''}</p>`
    if(app==='proxy') detail=`<p>${os} · ${value}</p><strong class="speed">${r[state.measured?6:5]} ms</strong>
        <p>${t(id===state.node?'使用中':'可用')}</p>`
    return `<div class="inspector">${media}<h2>${t(name)}</h2>${detail}${tools?`<div class="actions">${selectionTools(app,r)}</div>`:''}</div>`
}
function itemRows(app,entries,mode='table') {
    const titles = {files:['名称','类型或大小'],network:['设备','状态','IP 地址','操作系统'],proxy:['节点','地区','延迟','','状态']}
    const header=mode==='table'?`<div class="column-head">${titles[app].map(n=>`<span>${t(n)}</span>`).join('')}</div>`:''
    return `<div class="records ${app} ${mode}">${header}${entries.map(r=>{
        const id=r[0], active=r===currentItem(app,entries) && (app!=='files'||mode!=='table'||state.filePicked)
        const commandName=mode==='table'&&app==='files'?'open:'+id:'select:'+app+':'+id
        const desc=mode==='table'?listInfo(app,r):`<span><b>${t(r[1])}</b><small>${r[3]||t('文件夹')}</small></span>`
        const row=btn(commandName,thumb(r,mode==='table'?22:30)+desc,'record','',active)
        return row+((mode==='inline'&&active)?objectDetails(app,r):'')
    }).join('')||empty()}</div>`
}
function netHeader(app) {
    const net=app==='network'
    const info=net?'guest@example.org':'127.0.0.1:9090'
    const connected=!net||state.connected
    const tools=net? command('connect',connected?'断开连接':'连接')+command('page:network:route','出口节点','router'):
        `<label>${t('代理模式')} <select data-proxy-mode>${options([['0','规则'],['1','全局'],['2','直连']],state.settings[fieldKey('proxy','general','代理模式')]||0)}</select></label>`
    return `<div class="connection">${icon(app,44)}<div><h2>${net?'Tailscale':'Mihomo'} <small class="${connected?'online':'muted'}">${t(connected?'已连接':'已断开')}</small></h2>
        <span>${info}</span></div><div class="actions">${tools}</div></div>`
}
function netFilter(app) {
    const net=app==='network'
    return `<div class="toolbar filter">${net?`<select data-status aria-label="${t('筛选')}">${options(
        [['all','全部设备'],['on','在线'],['off','离线'],['out','出口节点']],state.statusFilter)}</select>`:
        `<b>${t('代理组')} · PROXY</b>`}${search(app,net?'搜索设备、IP 或用户':'搜索节点')}${quick('refresh','next','刷新')}</div>`
}
function filterItems(app,id) {
    return items(app,id).filter(r=>{
        if(app==='network') {
            if(state.statusFilter==='on'&&r[5]==='离线') return false
            if(state.statusFilter==='off'&&r[5]!=='离线') return false
            if(state.statusFilter==='out'&&!['studio','nas'].includes(r[0])) return false
        }
        return matches(app,...r,app==='network'?'guest@example.org':'')
    })
}
function currentItem(app,entries) {
    return entries.find(r=>r[0]===state.selected[app]) || entries[0]
}
function activity() {
    const data=[14,17,22,29,21,27,17,8,28,37,34,54,29,31,24,15,29,19,18,11,8,12,28,21,38,26,15,28,42,37,19,13,9,12,23,16]
    const bar=`<div class="chart">${data.map(v=>`<i style="height:${v}px"></i>`).join('')}</div>`
    return groupBox('流量',bar+'<b>↓ 3.42 MB/s　 ↑ 218 KB/s</b>')+
        groupBox('活动连接',['Brave　 1.84 MB/s','Ghostty　 12 KB/s','LocalSend　 3 KB/s'].map((name,i)=>
            state.stopped?.includes(i)?'':`<div class="info">${name}${quick('stop:'+i,'close','断开连接')}</div>`).join(''))+
        groupBox('规则',field('proxy','activity',['MATCH · PROXY',true])+field('proxy','activity',['LAN · DIRECT',true]))+
        groupBox('订阅',command('refresh','更新订阅','next'))
}
function collection(app,id) {
    return app==='files'||app==='network'&&id==='devices'||app==='proxy'&&id==='groups'
}
function fileShow(id) {
    const entries=filterItems('files',id)
    const current=currentItem('files',entries)
    if(!current) return empty()
    const image=current[0]==='pictures' || current[0].startsWith('pictures-')
    const main=image?`<img src="${wall(current[0]==='pictures'?1:+current[0].split('-')[1])}" alt="">`:thumb(current,80)
    return `<div class="slideshow">${btn('open:'+current[0],main+'<b>'+t(current[1])+'</b>','showcase')}
        <div class="reel">${entries.map(r=>btn('select:files:'+r[0],thumb(r,39)+t(r[1]),'slide','',r===current)).join('')}</div></div>`
}
function topology(app,items) {
    const net=app==='network'
    return `<div class="topology"><div class="central">${icon(net?'pc':'router',62)}<b>${net?'luna-pc':'Mihomo'}</b></div>
        <div class="branches">${items.filter(r=>r[0]!=='local').map(r=>btn('select:'+app+':'+r[0],
            icon(net?r[2]:'globe',42)+`<b>${t(r[1])}</b><small>${net?r[6]||t(r[5]):r[state.measured?6:5]+' ms'}</small>`,
            'peer','',r[0]===state.selected[app])).join('')||empty()}</div></div>`
}
