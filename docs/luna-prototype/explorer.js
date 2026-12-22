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
    ['tokyo','东京 01','tokyo','JP · 01','Tokyo',31,29],
    ['hk','香港 02','hk','HK · 02','Hong Kong',21,23],
    ['osaka','大阪 01','osaka','JP · 02','Osaka',45,38],
    ['sg','新加坡 01','sg','SG · 01','Singapore',62,59],
    ['sea','西雅图 03','sea','US · 03','Seattle',147,152],
    ['de','法兰克福 02','de','DE · 02','Frankfurt',203,187]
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
function latency(item) {
    return item[state.measured?6:5]+' ms'
}
function activeNode() {
    return nodes.find(item=>item[0]===state.node)
}
function fileTile(item,size=46) {
    const [id,name,,detail]=item
    const extra=drives[id]?meter(id)+`<small>${detail}</small>`:''
    return btn('open:'+id,thumb(item,size)+`<span>${t(name)}${extra}</span>`,'file-tile'+(drives[id]?' disk':''))
}
function fileGrid(entries,size=46) {
    if(!entries.length) return empty()
    const folders=entries.filter(([id])=>!drives[id])
    const disks=entries.filter(([id])=>drives[id])
    const grid=(rows,kind)=>rows.length?`<div class="file-grid ${kind}">${rows.map(r=>fileTile(r,size)).join('')}</div>`:''
    return grid(folders,'folders')+grid(disks,'drives')
}
function recentPictures(count) {
    const opened=historyItems('files').filter(id=>id.startsWith('pictures-')).map(id=>+id.split('-')[1])
    return [...new Set([...opened,1,2,3,4,5,6,0])].slice(0,count)
}
function galleryPhotos(indices,css='') {
    return `<div class="photos ${css}">${indices.map(i=>btn('open:pictures-'+i,
        `<img src="${wall(i)}" alt=""><span>${folders.pictures[i]}</span>`,'photo')).join('')}</div>`
}
function selectionTools(app,item) {
    if(!item) return ''
    const id=item[0]
    if(app==='files') return command('open:'+id,'打开','',true)
    if(app==='network') return command('copy:'+id,'复制 IP','',true)+
        (id==='local'?'':command('ping:'+id,'测试连接','',false,!state.connected))
    return command('switch:'+id,id===state.node?'使用中':'切换节点','',true,id===state.node)+command('latency','测延迟')
}
function objectDetails(app,r,tools=true) {
    if(!r) return empty()
    const [id,name,,value,os,status,time] = r
    let media=thumb(r,68), detail=''
    if(app==='files') {
        if(id==='pictures'||id.startsWith('pictures-')) media=`<img class="inspect-photo" src="${wall(id==='pictures'?1:+id.split('-')[1])}" alt="">`
        detail=(drives[id]?meter(id):'')+`<p>${value||t('文件夹')}</p><p>${os||''}</p>`
    }
    if(app==='network') detail=`<p>${os} · ${t(status)}</p><p>${value}</p><p>${id}.example.ts.net</p><p>${time? t('直连')+' · '+time:''}</p>`
    if(app==='proxy') detail=`<p>${os} · ${value}</p><strong class="speed">${r[state.measured?6:5]} ms</strong>
        <p>${t(id===state.node?'使用中':'可用')}</p>`
    const actions=tools?`<div class="actions">${selectionTools(app,r)}</div>`:''
    return `<div class="inspector">${media}<div>${tools?`<h2>${t(name)}</h2>`:''}${detail}${actions}</div></div>`
}
function networkToggle() {
    return btn('connect','<span class="light"></span>'+t(state.connected?'已连接':'连接'),
        'connection',state.connected?'断开连接':'连接',state.connected)
}
function proxyMode() {
    const key=fieldKey('proxy','general','代理模式')
    return `<select class="mode-select" data-proxy-mode aria-label="${t('代理模式')}">${options(
        [['0','规则'],['1','全局'],['2','直连']],state.settings[key]||0)}</select>`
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
