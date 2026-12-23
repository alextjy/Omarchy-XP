const drives = {
    system:['Omarchy','drive',187,476,'NVMe · ext4'],
    backup:['Archive','thumb',642,931,'USB · exFAT'],
    nas:['Studio NAS','remote',1176,2048,'SMB · studio']
}
const folders = {
    documents:['Field notes.md','Luna.pdf','Studio.txt','2026.ics','Draft.txt'],
    download:['omarchy.iso','luna-nearby.apk','Azul.webp'],
    pictures:pictures.map(p=>p.slice(3)+'.webp'),
    audio:['Prelude.flac','Sea breeze.ogg','Nocturne.flac'],
    video:['Taipei.mp4','Autumn.webm'], desktop:['Omarchy XP.desktop','Notes.md'],
    system:['home','etc','usr','var'],backup:['2026-12.zip','Luna.tar.gz'],
    nas:['Studio.png','Readme.md']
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
function fileItem(id) {
    const [folder,index]=id.split('-')
    if(index===undefined) return drives[id]?driveItem(id):section('files',id)
    const img={pictures:'photo',audio:'music',video:'play',system:'folder'}[folder]||'sheet'
    const name=state.fileNames[id]??folders[folder][index]
    return [id,name,img,((index*37+18)%83/10+1).toFixed(1)+' MB']
}
const photoOrder=[0,4,6,5,3,2,1]
function filesIn(id) {
    if(id==='home') return sections.files.slice(1).map(([key])=>fileItem(key))
    if(id==='bin') return state.trash.map(fileItem)
    const indices=id==='pictures'?photoOrder:folders[id].map((_,i)=>i)
    return indices.map(i=>id+'-'+i).filter(key=>!state.trash.includes(key)).map(fileItem)
}
function thumb(item,size=40) {
    const [id,,img]=item
    if (id.startsWith('pictures-')) {
        return `<img alt="" class="thumbnail" width="${size*1.5}" src="${wall(+id.split('-')[1])}">`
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
function fileView(id) {
    if(state.view[state.variant+id]) return state.view[state.variant+id]
    if(state.variant==='B') return 'list'
    if(id==='pictures'&&state.variant==='E') return 'preview'
    return 'grid'
}
function fileTile(item,view) {
    const [id,name,img,detail]=item
    const folder=!id.includes('-')
    const list=view==='list'
    const label=folder?t(name):escapeText(name)
    const art=thumb(item,list?29:44)
    const data=drives[id]?meter(id)+`<small>${detail}</small>`:list?`<small>${detail||t('文件夹')}</small>`:''
    const kind=img==='photo'?' picture':drives[id]?' disk':''
    return btn((folder?'page:files:':'select:files:')+id,
        `${art}<span>${label}</span>${data}`,'file-tile'+kind,view==='preview'?name:'',folder?null:state.selected.files.includes(id))
}
function fileActions() {
    const files=state.selected.files
    if(!files.length) return ''
    const bin=page('files')==='bin'
    const single=files.length===1
    const count=state.lang==='en'?files.length+' selected':t('已选中')+' '+files.length+' '+t('项')
    const preview=single?textAction('open:'+files[0],'预览','photo'):''
    const edit=textAction('copy-files','复制','copy')+(single?textAction('rename','重命名','edit'):'')
    const remove=bin?textAction('restore-files','还原','back'):textAction('trash','移到回收站','bin')
    return `<div class="selection-bar"><span>${count}</span>${preview}${bin?'':edit}${remove}
        ${btn('clear','×','clear','取消选择')}</div>`
}
function fileContents(entries,view) {
    if(!entries.length) return empty()
    const disk=entries.filter(([id])=>drives[id])
    const tiles=entries.filter(([id])=>!drives[id])
    const pictures=view==='preview'
    const selected=tiles.find(([id])=>state.selected.files.includes(id))||tiles[0]
    const large=pictures&&selected?btn('open:'+selected[0],
        `<img src="${wall(+selected[0].split('-')[1])}" alt=""><span>${escapeText(selected[1])}</span>`,'large-photo'):''
    const rows=tiles.map(r=>{
        const tools=state.variant==='B'&&view==='list'&&state.selected.files.at(-1)===r[0]?fileActions():''
        return fileTile(r,view)+tools
    }).join('')
    const drivesView=disk.length?groupBox('设备和驱动器',disk.map(r=>fileTile(r,'list')).join('')):''
    const contents=`<div class="files-view ${view}">${rows}</div>`
    return large+contents+drivesView
}
function selectionTools(app,item) {
    const id=item[0]
    if(app==='network') return command('copy:'+id,'复制 IP','copy',true)+
        (id==='local'?'':command('ping:'+id,'测试连接','',false,!state.connected))
    return command('switch:'+id,id===state.node?'使用中':'切换节点','',true,id===state.node)
}
function objectDetails(app,item,tools=true) {
    const [id,name,,value,os,status,time]=item
    const detail=app==='network'?
        `<p>${os} · ${t(status)}</p><p>${value}</p><p>${id}.example.ts.net</p><p>${time?t('直连')+' · '+time:''}</p>`:
        `<p>${os} · ${value}</p><strong>${latency(item)}</strong>`
    const actions=tools?`<div class="actions">${selectionTools(app,item)}</div>`:''
    return `<div class="inspector">${thumb(item,76)}<div>${tools?`<h2>${t(name)}</h2>`:''}${detail}${actions}</div></div>`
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
function filterItems(app) {
    return (app==='network'?peers:nodes).filter(r=>{
        if(app==='network') {
            if(state.statusFilter==='on'&&r[5]==='离线') return false
            if(state.statusFilter==='off'&&r[5]!=='离线') return false
            if(state.statusFilter==='out'&&!['studio','nas'].includes(r[0])) return false
        }
        return matches('find-'+app,...r,app==='network'?'guest@example.org':'')
    })
}
function activity() {
    const data=[14,17,22,29,21,27,17,8,28,37,34,54,29,31,24,15,29,19,18,11,8,12,28,21,38,26,15,28,42,37,19,13,9,12,23,16]
    const bar=`<div class="chart">${data.map(v=>`<i style="height:${v}px"></i>`).join('')}</div>`
    return groupBox('流量',bar+'<b>↓ 3.42 MB/s　 ↑ 218 KB/s</b>')+
        groupBox('活动连接',['Brave　 1.84 MB/s','Ghostty　 12 KB/s','LocalSend　 3 KB/s'].map((name,i)=>
            state.stopped.includes(i)?'':`<div class="info">${name}${quick('stop:'+i,'close','断开连接')}</div>`).join(''))+
        groupBox('规则',field('proxy','activity',['MATCH · PROXY',true])+field('proxy','activity',['LAN · DIRECT',true]))+
        groupBox('订阅',command('refresh','更新订阅','next'))
}
function collection(app,id) {
    return app==='files'||app==='network'&&id==='devices'||app==='proxy'&&id==='groups'
}
