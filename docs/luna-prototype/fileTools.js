if(wholeStudy) {
    subfolders.dotfiles=['userDir','.config','.config']
    folders.dotfiles=['luna.conf']
}
const originalFiles=wholeStudy?structuredClone({folders,subfolders,photoIndexes}):null
Object.assign(state,{marked:[],cleaned:[],hiddenFiles:[],photo:0,zoomLevel:1,rotation:0})
function resetStudy() {
    for(const key of Object.keys(state)) if(!Object.hasOwn(initial,key)) delete state[key]
    for(const [name,current] of Object.entries({folders,subfolders,photoIndexes})) {
        for(const id of Object.keys(current)) delete current[id]
        Object.assign(current,structuredClone(originalFiles[name]))
    }
}
const fileCommands=[
    ['新建文件夹','folder','file-new'],['复制或移动','copy','file-copy'],['文件选择器','documents','file-choose'],
    ['属性','sheet','file-info'],['回收站属性','bin','file-bin'],['文件夹选项','gear','file-options'],
    ['键盘快捷键','keys','file-keys'],['连接网络驱动器','remote','connect-drive'],['快速预览','photo','file-peek']
]
studyShortcuts.push(['文件工具',fileCommands])
function chosenFiles() {
    return filePane().selected.length?filePane().selected:['pictures-6']
}
function chosenFile() {
    return fileItem(chosenFiles()[0])
}
function fileMenu() {
    const tools=['photos','storage','archive','images','privacy','share','sync','security']
    const links=tools.map(key=>[apps[key],appIcon(key),'app:'+key])
    const entries=[...fileCommands,...links,...viewerCommands].map(([label,img,cmd])=>btn(cmd,icon(img,22)+t(label),'directory-link'))
    popup('文件工具',`<div class="file-grid">${entries.join('')}</div>`)
}
const formHandlers={}
function formDialog(id,title,controls,action) {
    popup(title,`<form data-study-form="${id}" id="study-form">${controls}<p role="alert"></p></form>`,
        command('hide','取消')+`<button form="study-form" class="cmd primary">${t(action)}</button>`)
    dialog.querySelector('input:not([type=hidden]),select,textarea')?.focus()
}
function submitStudyForm(form) {
    const data=Object.fromEntries(new FormData(form))
    const error=formHandlers[form.dataset.studyForm](data)
    if(error) {
        form.querySelector('[role=alert]').textContent=t(error)
        return
    }
    if(form.isConnected) dismissDialog()
}
function folderChoice() {
    return `<label class="field">${t('目标文件夹')}<select name="dest">${options(sections.files.filter(([key])=>
        !['home','bin'].includes(key)),page('files')==='documents'?'download':'documents')}</select></label>`
}
function appendFile(dest,name,photo) {
    const current=new Set(filesIn(dest).map(item=>item[1]))
    let next=name
    for(let i=2;current.has(next);i++) next=name+' ('+i+')'
    const index=folders[dest].push(next)-1
    if(photo!=null) {
        photoIndexes[dest]??=[]
        photoIndexes[dest][index]=photo
    }
    return dest+'-'+index
}
function showDestination(dest,items) {
    navigate('files',dest)
    filePane().selected=items
    render(items.length?'[data-cmd="select:files:'+items[0]+'"]':'',true,'page:files:'+dest)
}
formHandlers.folder=({filename})=>{
    const name=filename.trim()
    if(!name||/[<>&"/]/.test(name)||['.','..'].includes(name)) return '请输入有效名称'
    const parent=['bin','home'].includes(page('files'))?'documents':page('files')
    if(filesIn(parent).some(item=>t(item[1])===name)) return '名称已存在'
    const id='folder'+Object.keys(subfolders).length
    subfolders[id]=[parent,name,name]
    folders[id]=[]
    showDestination(id,[])
}
formHandlers.copy=({dest,method})=>{
    const files=chosenFiles().slice()
    if(method==='move'&&files.some(key=>key.split('-')[0]===dest)) return '请选择其他文件夹'
    popup(method==='move'?'移动':'复制',`<div class="transfer">${icon('folder',40)}
        <b>${escapeText(chosenFile()[1])} → ${t(section('files',dest)[1])}</b><progress max="1" value="0"></progress></div>`,
        command('hide','取消'))
    const progress=dialog.querySelector('progress')
    const start=performance.now()
    function step(now) {
        if(!dialog.open||!progress.isConnected) return
        progress.value=motion.reduced?1:(now-start)/650
        if(progress.value<1) return requestAnimationFrame(step)
        const items=files.map(id=>appendFile(dest,fileItem(id)[1],photoIndex(id)))
        if(method==='move') {
            state.hiddenFiles.push(...files)
            state.trash=state.trash.filter(id=>!files.includes(id))
            state.browser.panes.forEach(pruneFileSelection)
        }
        dismissDialog()
        showDestination(dest,items)
    }
    requestAnimationFrame(step)
}
Object.assign(studyActions,{
    'file-menu':fileMenu,
    'file-new'(){
        formDialog('folder','新建文件夹',`<label class="field">${t('名称')}<input name="filename" maxlength="80" required></label>`,'新建')
    },
    'file-copy'(){
        formDialog('copy','复制或移动',detailRow('文件',chosenFile()[1])+folderChoice()+
            `<label class="field">${t('操作')}<select name="method">${options([['copy','复制'],['move','移动']],'copy')}</select></label>`,'开始')
    },
    'file-info'(){
        const [key,name,img,size]=chosenFile()
        popup('属性',icon(img,42)+detailRow('名称',name)+detailRow('大小',size)+detailRow('修改日期',modifiedLabel(key))+
            detailRow('文件夹',folderPath(key.split('-')[0])))
    },
    'file-bin'(){
        popup('回收站属性',detailRow('项',state.trash.length)+studyFields('explorer','bin',
            ['删除时确认',true],['保留天数',30,1,90,1,'d']),command('page:files:bin','回收站','bin')+command('hide','关闭'))
    },
    'file-options'(){
        popup('文件夹选项',studyFields('explorer','options',['显示文件扩展名',true],['单击打开文件',false],
            ['显示隐藏文件',false]),command('file-apply','确定'))
    },
    'file-apply'(){render()},
    'file-keys'(){
        popup('键盘快捷键',detailRow('预览','Enter')+detailRow('重命名','F2')+detailRow('移到回收站','Delete')+
            detailRow('搜索','Ctrl + F')+detailRow('返回','Alt + ←')+detailRow('全部页面','Ctrl + K'))
    },
    'file-choose'(folder='pictures'){
        const rows=filesIn(folder).map(([id,name,img])=>id.includes('-')?
            itemRow('file-pick:'+id,img,name):itemRow('file-choose:'+id,img,name)).join('')
        const up=folder==='home'?'':textAction('file-choose:'+(subfolders[folder]?.[0]||'home'),'上一级','up')
        popup('文件选择器',up+(rows||empty()),command('hide','取消'))
    },
    'file-pick'(id){showDestination(id.split('-')[0],[id])},
    'file-peek'(){openFile(chosenFiles()[0])}
})

addTool('storage','磁盘空间','storage',[
    ['tree','空间分布','drive'],['review','标记复核','tasks'],['mole','Mole','toolbox']
],storageView)
const storageItems=[['~/Videos',98],['~/Pictures',68],['~/Downloads',46],['~/Documents',38],['~/.cache',24],['/var/tmp',15]]
function storageView(id) {
    if(id==='mole') return {
        body:studyFields('storage',id,['缓存',true],['临时文件',true])+detailRow('可释放',state.mole?'0 MB':'820 MB'),
        actions:command('clean-cache','清理','bin',true,state.mole)
    }
    const items=storageItems.map(([path,gb],i)=>{
        const marked=state.marked.includes(i)
        if(state.cleaned.includes(i)||id==='review'&&!marked) return ''
        return btn('mark:'+i,icon('folder',26)+`<span>${path}<i style="width:${gb}%"></i></span>
            <small>${gb} GB</small>${marked?icon('check',19):''}`,'item-row usage','',marked)
    })
    const sum=state.marked.reduce((total,i)=>total+storageItems[i][1],0)
    const actions=`<span>${t('已选中')} · ${sum} GB</span>`+ (id==='tree'?
        textAction('page:storage:review','标记复核','tasks'):command('clean-marked','清理','bin',true,!sum))
    return {body:items.join('')||empty('未标记文件'),actions}
}
Object.assign(studyActions,{
    mark(key){toggle(state.marked,+key);render()},
    'clean-marked'(){popup('清理',state.marked.map(i=>detailRow(storageItems[i][0],storageItems[i][1]+' GB')).join(''),
        command('hide','取消')+command('clean-confirm','确定'))},
    'clean-confirm'(){state.cleaned.push(...state.marked);state.marked=[];render()},
    'clean-cache'(){state.mole=true;render()}
})

addTool('photos','图片查看器','photo',[['view','查看图片','photo'],['slides','幻灯片','play']],photoView)
function photoView(id) {
    const n=state.photo
    const toolbar=quick('photo-step:-1','back','上一张')+quick('photo-step:1','next','下一张')+
        textAction('photo-zoom',Math.round(state.zoomLevel*100)+'%')+textAction('photo-rotate','旋转','refresh')
    const still=`<div class="picture-view scroll"><img alt="${t(wallNames[n])}" src="${wall(n)}"
        style="transform:rotate(${state.rotation}deg) scale(${state.zoomLevel})"></div>`
    const strip=photoOrder.map(i=>btn('photo-pick:'+i,`<img src="${wall(i)}" alt="${t(wallNames[i])}">`,'wall',wallNames[i],i===n))
    const actions=id==='slides'?command('play-slides',state.slides?'暂停':'播放','play',true):
        textAction('wall:'+n,'设为桌面壁纸','lcd')+textAction('page:images:convert','格式转换','toolbox')
    return {body:still+`<div class="film">${strip.join('')}</div>`,actions,head:toolbar}
}
let slideTimer
function scheduleSlides() {
    clearTimeout(slideTimer)
    if(!state.slides||document.hidden||dialog.open||state.app!=='photos'||page('photos')!=='slides'||state.minimized||state.closed) return
    slideTimer=setTimeout(()=>studyActions['photo-step']('1'),3000)
}
function setPhoto(i) {
    state.photo=i
    state.rotation=0
    state.zoomLevel=1
}
Object.assign(studyActions,{
    'open-photo'(n){
        const original=state.base
        navigate('photos','view')
        setPhoto(+n)
        render('',true,original==='photos'?'':'page:photos:view')
    },
    'photo-step'(step){
        const n=photoOrder.indexOf(state.photo)
        setPhoto(photoOrder[(n+photoOrder.length+Number(step))%photoOrder.length])
        render()
    },
    'photo-pick'(i){setPhoto(+i);render()},
    'photo-rotate'(){state.rotation=(state.rotation+90)%360;render()},
    'photo-zoom'(){state.zoomLevel=state.zoomLevel===2 ? .75:state.zoomLevel+.25;render()},
    'play-slides'(){state.slides=!state.slides;render()}
})
addTool('archive','压缩包','archive',[
    ['browse','浏览压缩包','folder'],['create','创建压缩包','box'],['extract','解压','download'],['password','密码','lock']
],archiveView)
function archiveView(id) {
    if(id==='browse') return {body:detailRow('文件',state.archiveName||'Luna.zip')+
        ['pictures-0','pictures-1','documents-1'].map(key=>itemRow('open:'+key,fileItem(key)[2],fileItem(key)[1],'',fileItem(key)[3])).join(''),
        actions:command('page:archive:extract','解压','download',true)}
    if(id==='password') return {body:studyFields('archive',id,['使用演示密码',false],['加密文件名',false]),
        actions:textAction('page:archive:create','返回','back')}
    const creating=id==='create'
    const options=creating?[['名称','Luna'],['格式',['zip','tar.gz','7z']],['压缩级别',5,0,9,1,'']]:
        [['解压位置',['下载','文档']],['覆盖已有文件',false]]
    return {body:detailRow('文件',creating?chosenFile()[1]:state.archiveName||'Luna.zip')+
        studyFields('archive',id,...options)+itemRow('page:archive:password','lock','密码'),
        actions:command('archive-run:'+id,creating?'创建压缩包':'解压','box',true)}
}
addTool('images','图片工具','pictures',[
    ['convert','格式转换','refresh'],['reduce','减小体积','photo'],['upload','图床上传','up'],['target','上传目的地','globe']
],imageView)
function imageView(id) {
    const controls={
        convert:[['格式',['PNG','JPEG','WebP','AVIF']],['保留元数据',true]],
        reduce:[['质量',80,10,100,5,'%'],['最大宽度',1920,320,3840,160,'px']],
        upload:[['上传目的地',['Studio','Archive']],['复制链接',true]],
        target:[['名称','Studio'],['地址','https://example.org/images/'],['默认',true]]
    }
    const source=`<div class="image-input"><img src="${wall(state.photo)}" alt="">
        <b>${pictures[state.photo]}.webp</b>${quick('image-next','next','下一张')}</div>`
    const action=id==='target'?textAction('page:images:upload','返回','back'):
        command('image-run:'+id,id==='upload'?'上传':'导出','arrow',true)
    return {body:(id==='target'?'':source)+studyFields('images',id,...controls[id]),actions:action}
}
Object.assign(studyActions,{
    'archive-run'(id){
        if(id==='create') {
            const ext=['zip','tar.gz','7z'][studyValue('archive',id,'格式',0)]
            state.archiveName=studyValue('archive',id,'名称','Luna')+'.'+ext
            const file=appendFile('download',state.archiveName)
            state.archiveName=fileItem(file)[1]
            run('page:archive:browse')
        } else {
            const dest=Number(studyValue('archive',id,'解压位置',0))?'documents':'download'
            showDestination(dest,[appendFile(dest,'Bliss.webp',0),appendFile(dest,'Azul.webp',1),appendFile(dest,'Luna.pdf')])
        }
    },
    'image-next'(){setPhoto((state.photo+1)%pictures.length);render()},
    'image-run'(id){
        const name=pictures[state.photo]
        if(id==='upload') {
            const url=studyValue('images','target','地址','https://example.org/images/')+name+'.webp'
            if(studyValue('images',id,'复制链接',true)) copyValue(url)
            popup('图床上传',detailRow('链接',url))
            return
        }
        const ext=id==='reduce'?'small.webp':['png','jpg','webp','avif'][studyValue('images',id,'格式',0)]
        showDestination('download',[appendFile('download',name+'.'+ext,state.photo)])
    }
})

const viewerCommands=[
    ['文档预览','book','open:documents-1'],['音频预览','music','open:audio-0'],
    ['视频预览','play','open:video-0'],['清空回收站','bin','empty-bin']
]
studyShortcuts.push(['快速预览',viewerCommands])
function documentPreview(id) {
    const name=fileItem(id)[1]
    const n=state.documentPage||0
    const titles=['海岸','山间','傍晚']
    const content=`<article class="document-preview" style="font-size:${state.readSize||17}px">
        <small>Omarchy XP　 /　 0${n+1}</small><h2>${t(titles[n])}</h2>
        <img src="${wall([1,0,6][n])}" alt="">
        <p>${t(noteLines[n])}</p></article>`
    popup(name,content,quick('doc-page:'+id+':-1','back','上一页')+`<span>${n+1} / 3</span>`+
        quick('doc-page:'+id+':1','next','下一页')+quick('doc-page:'+id+':0','lens','缩放')+
        command('stash:'+id,'加入随手栏','shelf'))
}
function mediaPreview(id,video) {
    const name=fileItem(id)[1]
    const art=video?`<img src="${wall(1)}" alt="">`:icon('music',56)
    popup(name,`<div class="media-view">${art}<b>${escapeText(name)}</b>
        <input data-progress type="range" min="0" max="180" value="0" aria-label="${t('播放进度')}">
        <output>0:00 / 3:00</output></div>`,
        btn('media-play',icon('play',17)+t('播放'),'cmd','',false)+command('stash:'+id,'加入随手栏','shelf'))
    const progress=dialog.querySelector('[data-progress]')
    const button=dialog.querySelector('[data-cmd="media-play"]')
    const output=progress.nextElementSibling
    const picture=dialog.querySelector('.media-view img')
    const update=()=>{
        const seconds=progress.valueAsNumber
        output.textContent=Math.floor(seconds/60)+':'+String(seconds%60).padStart(2,'0')+' / 3:00'
        if(picture) picture.src=wall((1+Math.floor(seconds/5))%pictures.length)
    }
    progress.oninput=update
    let timer
    const pause=()=>{
        clearInterval(timer)
        timer=null
        button.setAttribute('aria-pressed','false')
        button.innerHTML=icon('play',17)+t('播放')
    }
    button.onclick=event=>{
        event.stopPropagation()
        if(timer) return pause()
        if(progress.valueAsNumber===180) progress.value=0
        button.setAttribute('aria-pressed','true')
        button.textContent=t('暂停')
        timer=setInterval(()=>{
            if(!dialog.open||!progress.isConnected||document.hidden) return pause()
            progress.stepUp()
            update()
            if(progress.valueAsNumber===180) pause()
        },1000)
    }
    dialog.addEventListener('close',pause,{once:true})
}
Object.assign(studyActions,{
    'doc-page'(id,step){
        if(step==='0') state.readSize=state.readSize===22?17:22
        else state.documentPage=((state.documentPage||0)+Number(step)+3)%3
        documentPreview(id)
    },
    'empty-bin'(){
        const entries=state.trash.map(key=>detailRow('文件',fileItem(key)[1])).join('')
        popup('清空回收站',entries||empty('回收站为空'),command('hide','取消')+
            command('bin-confirm','清空','bin',true,!entries))
    },
    'bin-confirm'(){
        state.hiddenFiles.push(...state.trash)
        state.trash=[]
        state.browser.panes.forEach(pruneFileSelection)
        render()
    },
    'connect-drive'(){
        formDialog('drive','连接网络驱动器',`<label class="field">${t('地址')}
            <input name="address" required value="${escapeText(state.driveUrl||'smb://studio/')}"></label>`,'连接')
    }
})
formHandlers.drive=({address})=>{
    if(!/^(smb|sftp|dav|davs):\/\/[^<>\s"&]+$/.test(address)) return '请输入有效地址'
    state.driveUrl=address
    run('page:files:nas')
}
