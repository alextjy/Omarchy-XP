const drives = {
    system:['Omarchy','drive',187,476,'NVMe · ext4'],
    backup:['Archive','thumb',642,931,'USB · exFAT'],
    nas:['Studio NAS','remote',1176,2048,'SMB · studio']
}
// Folder IDs are stable, while displayed names can change with the language.
const subfolders = {
    trips:['pictures','旅行','Travel'], wallpapers:['pictures','壁纸','Wallpapers'],
    coast:['trips','海岸','Coast'], hills:['trips','山间','Hills'],
    dusk:['coast','傍晚','Dusk'], morning:['coast','清晨','Morning'],
    projects:['documents','项目','Projects'], journal:['projects','旅行手记','Travel journal'],
    music:['audio','专辑','Albums'], clips:['video','短片','Short films'],
    homeDir:['system','home','home'], configDir:['system','etc','etc'], programs:['system','usr','usr'],
    userDir:['homeDir','Guest','Guest'], archive:['backup','照片归档','Photos'], shared:['nas','共享','Shared']
}
const paths = {
    desktop:'~/Desktop', audio:'~/Music', documents:'~/Documents', pictures:'~/Pictures',
    download:'~/Downloads', video:'~/Videos', system:'/', backup:'/media/Archive', nas:'smb://studio/'
}
function folderChain(id) {
    const chain=[id]
    while(subfolders[id]) {
        id=subfolders[id][0]
        chain.unshift(id)
    }
    if(id!=='home') chain.unshift('home')
    return chain
}
function folderPath(id) {
    if(id==='nas'&&state.driveUrl) return state.driveUrl
    if(!subfolders[id]) return paths[id]
    const [parent,,name]=subfolders[id]
    return folderPath(parent).replace(/\/$/,'')+'/'+name
}
const folders = {
    documents:['Field notes.md','Luna.pdf','Studio.txt','2026.ics','Draft.txt'],
    download:['omarchy.iso','luna-nearby.apk','Azul.webp'],
    pictures:pictures.map(p=>p.slice(3)+'.webp'),
    audio:['Prelude.flac','Sea breeze.ogg','Nocturne.flac'],
    video:['Taipei.mp4','Autumn.webm'], desktop:['Omarchy XP.desktop','Notes.md'],
    system:[],backup:['2026-12.zip','Luna.tar.gz'], nas:['Studio.png','Readme.md'],
    trips:['route.pdf','postcard.webp'], wallpapers:['Meadow.webp','Autumn.webp','Desert.webp'],
    coast:['Ferry.webp','Tide.webp','Boardwalk.webp'], hills:['North.webp','Grove.webp'],
    dusk:['Blue hour.webp','Last light.webp'], morning:['Morning.webp','Reef.webp'],
    projects:['Plan.md','Schedule.ics'], journal:['Draft.md','Coast.pdf'],
    music:['Waves.flac','First light.flac'], clips:['Pier.mp4','Cliff.mp4'],
    homeDir:[], configDir:['hostname','hosts'], programs:['README'], userDir:['notes.md'],
    archive:['Spring.webp','Summer.webp'], shared:['Readme.md','Luna.pdf']
}
const photoIndexes = {
    pictures:pictures.map((_,i)=>i),trips:[null,4],wallpapers:[0,2,6],
    coast:[1,3,5],hills:[0,2],dusk:[6,4],morning:[1,3],archive:[2,0],download:[null,null,1]
}
function photoIndex(id) {
    const [folder,index]=id.split('-')
    return photoIndexes[folder]?.[index]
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
    const name=state.fileNames[id]??folders[folder][index]
    let img='sheet'
    if(photoIndex(id)!=null) img='photo'
    else if(['audio','music'].includes(folder)) img='music'
    else if(['video','clips'].includes(folder)) img='play'
    return [id,name,img,((index*37+18)%83/10+1).toFixed(1)+' MB']
}
const photoOrder=[0,4,6,5,3,2,1]
function filesIn(id) {
    if(id==='home') return sections.files.slice(1).map(([key])=>fileItem(key))
    if(id==='bin') return state.trash.map(fileItem)
    const children=Object.keys(subfolders).filter(key=>subfolders[key][0]===id)
    const order=folders[id].map((_,i)=>i)
    const indices=id==='pictures'?[...photoOrder,...order.slice(photoOrder.length)]:order
    const items=indices.map(i=>id+'-'+i).filter(key=>!state.trash.includes(key)&&!state.hiddenFiles.includes(key))
    return [...children,...items].map(fileItem)
}
function thumb([id,,img],size=40) {
    const photo=photoIndex(id)
    if(photo!=null) return `<img alt="" class="thumbnail" width="${size*1.5}" src="${wall(photo)}">`
    return icon(img,size)
}
function meter(id) {
    const [,,free,total] = drives[id]
    return `<span class="meter"><i style="width:${100*(total-free)/total}%"></i></span>`
}
function latency(item) {
    return item[state.measured?6:5]+' ms'
}
const dates=['今天','昨天','更早']
function modified(id) {
    const [folder,index]=id.split('-')
    const rank=folder==='pictures'?photoOrder.indexOf(+index):+index
    return [0,0,1,1,1,2,2][rank]??2
}
function modifiedLabel(id) {
    const rank=Number(id.split('-')[1])
    const day=modified(id)
    return day===2?'12/16':t(dates[day])+' '+(17-rank)+':24'
}
const orders=[['','默认顺序'],['name','名称'],['date','修改日期'],['size','大小']]
function filteredFiles(pane=filePane()) {
    const {folder,query,sort}=pane
    const entries=filesIn(folder)
    if(wholeStudy&&!studyValue('explorer','options','显示隐藏文件',false)) {
        const hidden=entries.findIndex(([id])=>id==='dotfiles')
        if(hidden!==-1) entries.splice(hidden,1)
    }
    const q=query.trim().toLowerCase()
    if(folder==='home'&&q) entries.push(...Object.keys(folders).flatMap(filesIn))
    const rows=entries.filter(([id,name])=>!q||(id.includes('-')?name:t(name)).toLowerCase().includes(q))
    const order=sort[folder]
    if(!order) return rows
    return rows.sort((a,b)=>{
        const fileA=a[0].includes('-'), fileB=b[0].includes('-')
        if(fileA!==fileB) return fileA?1:-1
        if(!fileA||order==='name') return t(a[1]).localeCompare(t(b[1]),state.lang,{numeric:true})
        if(order==='size') return parseFloat(b[3])-parseFloat(a[3])
        return modified(a[0])-modified(b[0])||a[0].split('-')[1]-b[0].split('-')[1]
    })
}
function pruneFileSelection(pane) {
    if(!pane.selected.length&&!pane.anchor) return
    const visible=new Set(filteredFiles(pane).map(([id])=>id))
    pane.selected=pane.selected.filter(id=>visible.has(id))
    if(!visible.has(pane.anchor)) pane.anchor=''
}
function fileTile(item,view,pane,child) {
    const [id,name,img,detail]=item
    const folder=!id.includes('-')
    const column=view==='column'
    const compact=wholeStudy&&!studyValue('explorer','options','显示文件扩展名',true)
    const label=folder?t(name):escapeText(compact?name.replace(/\.[^.]+$/,''):name)
    const selected=folder?null:pane.selected.includes(id)
    const art=thumb(item,{list:32,tiles:58,column:21,mini:24}[view])
    const combined=state.variant==='B3A3'||view==='tiles'
    let subtitle='',end=''
    if(column||view==='mini') {
        if(folder) end='<i class="chevron"></i>'
        else if(!column) end=`<small class="file-size">${detail}</small>`
    } else if(drives[id]) {
        end=meter(id)+`<small>${detail}</small>`
    } else if(folder) {
        end='<i class="chevron"></i>'
    } else {
        const time=modifiedLabel(id)
        subtitle=`<small>${combined?time+' · '+detail:time}</small>`
        if(!combined) end=`<small class="file-size">${detail}</small>`
    }
    const kind=img==='photo'?' picture':drives[id]?' disk':''
    const current=child===id?'aria-current="page"':''
    const hint=column||view==='mini'?`title="${label}"`:''
    return btn((folder?'page:files:':'select:files:')+id,
        `${art}<span>${label}${subtitle}</span>${end}`,'file-tile'+kind,'',selected,`${current} ${hint}`)
}
function fileActions() {
    const files=filePane().selected
    if(!files.length) {
        const count=filteredFiles().length
        const unit=state.lang==='en'&&count===1?'item':t('项')
        const folder=page('files')
        const path=folderPath(folder)||t(section('files',folder)[1])
        return `<div class="folder-status"><span title="${path}">${path}</span>${count} ${unit}</div>`
    }
    const bin=page('files')==='bin'
    const single=files.length===1
    const count=state.lang==='en'?files.length+' selected':t('已选中')+' '+files.length+' '+t('项')
    const preview=single?textAction('open:'+files[0],'预览','photo'):''
    const edit=textAction('copy-files','复制','copy')+(single?textAction('rename','重命名','edit'):'')
    const remove=bin?textAction('restore-files','还原','back'):textAction('trash','移到回收站','bin')
    return `<div class="selection-bar"><span>${count}</span>${preview}${bin?'':edit}${remove}
        ${wholeStudy?textAction('file-menu','更多'):''}
        ${btn('clear','×','clear','取消选择')}</div>`
}
function fileContents(entries,view,pane,child) {
    if(!entries.length) return empty()
    if(view==='column'||view==='mini') {
        return entries.map(item=>fileTile(item,view,pane,child)).join('')
    }
    const disk=entries.filter(([id])=>drives[id])
    const tiles=entries.filter(([id])=>!drives[id])
    const rows=tiles.map(item=>fileTile(item,view,pane)).join('')
    const drivesView=disk.length?groupBox('设备和驱动器',disk.map(item=>fileTile(item,'list',pane)).join('')):''
    return `<div class="files-view ${view}">${rows}</div>`+drivesView
}
function deviceActions() {
    const device=filterItems('network').find(row=>row[0]===state.selected.network)
    if(!state.connected||!device) return ''
    const [id,label]=device
    return `<div class="selection-bar"><span>${label}</span>
        ${textAction('info:network:'+id,'详细信息','sheet')}
        ${textAction('copy:'+id,'复制 IP','copy')}
        ${id==='local'?'':textAction('ping:'+id,'测试连接','signal')}
        ${btn('unselect','×','clear','取消选择')}</div>`
}
function deviceDetails([id,,img,ip,os,status,time]) {
    return `<div class="inspector">${icon(img,64)}<div>
        <p>${os} · ${t(status)}</p><p>${ip}</p><p>${id}.example.ts.net</p>
        ${time?`<p>${t('直连')} · ${time}</p>`:''}</div></div>`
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
