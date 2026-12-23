Object.assign(state,{
    vaults:[],identities:[],friendNames:{},pendingReceive:true,history:[],sharedDevices:[0],receiver:0,
    synced:[0],remoteTarget:'',phoneActive:true
})
addTool('privacy','加密与隐私','privacy',[
    ['home','加密与隐私','privacy'],['encrypt','加密','lock'],['decrypt','解密','sheet'],
    ['keys','密钥','card'],['inspect','检查','lens'],['vault','Cryptomator','vault'],['vault-options','保险库选项','gear'],
    ['volume','VeraCrypt','drive'],
    ['create','新建加密卷','box'],['mount','挂载选项','gear']
],privacyView)
function privacyView(id) {
    const fields=(...entries)=>studyFields('privacy',id,...entries)
    const file=chosenFile()[1]
    const home=textAction('page:privacy:home','返回','back')
    if(id==='home') return {body:itemRow('page:privacy:encrypt','lock','age','文件加密')+
        itemRow('page:privacy:vault','vault','Cryptomator','保险库')+itemRow('page:privacy:volume','drive','VeraCrypt','加密卷')}
    if(id==='vault'||id==='volume') {
        const volume=id==='volume'
        const open=state.vaults.includes(id)
        const path=volume?state.volumeName||'Studio.hc':'~/Documents/Vault'
        return {
            body:`<div class="reading">${icon(volume?'drive':'vault',48)}${escapeText(path)}</div>`+
                detailRow('状态',open?'已挂载':'已锁定')+(volume?itemRow('page:privacy:mount','gear','挂载选项'):
                    itemRow('page:privacy:vault-options','gear','保险库选项')),
            actions:(volume?textAction('page:privacy:create','新建加密卷','box'):'')+
                command('mount:'+id,open?'锁定':'挂载','lock',true)
        }
    }
    if(id==='vault-options') return {body:fields(['空闲时锁定',true],['显示在我的电脑中',true],['挂载位置','~/Vault'],['只读',false]),
        actions:textAction('page:privacy:vault','返回','back')}
    if(id==='create') return {body:fields(['名称','Studio.hc'],['容量',5,1,100,1,'GB'],['文件系统',['exFAT','ext4']]),
        actions:command('make-volume','新建','box',true)}
    if(id==='mount') return {body:fields(['只读',true],['挂载位置','/media/Studio'],['退出时卸载',true]),
        actions:textAction('page:privacy:volume','返回','back')}
    if(id==='keys') return {body:detailRow('身份','Guest')+fields(['密钥文件','~/Documents/identity.txt'],['默认',true])+state.identities.map(name=>detailRow('身份',name)).join(''),
        actions:home+command('public-key','添加公钥','card')}
    const toRead=id==='decrypt'||id==='inspect'
    const label=section('privacy',id)[1]
    const name=toRead?state.protectedName||file+'.age':file
    const options=id==='inspect'?detailRow('格式','age v1'):fields(['身份',['Guest','Studio']],['保留原文件',true])
    return {body:detailRow('文件',name)+options,actions:home+command('privacy-result:'+id,label,'lock',true)}
}
Object.assign(studyActions,{
    mount(id){toggle(state.vaults,id);render()},
    'make-volume'(){
        state.volumeName=studyValue('privacy','create','名称','Studio.hc')
        run('page:privacy:volume')
    },
    'privacy-result'(id){
        const name=chosenFile()[1]
        if(id==='encrypt') state.protectedName=name+'.age'
        const sample=state.protectedName||name+'.age'
        popup('演示结果',detailRow('文件',id==='decrypt'?sample.slice(0,-4):sample)+
            (id==='inspect'?detailRow('格式','age v1'):detailRow('状态','已完成')))
    }
})

const recipients=[['Pixel 9','phone'],['studio','lcd'],['nas','tower']]
addTool('share','LocalSend','sharing',[
    ['receive','接收','download'],['send','发送','arrow'],['text','文本和链接','edit'],['history','历史记录','clock'],
    ['outgoing','通过链接分享','globe'],['incoming','通过链接接收','download'],
    ['stars','收藏夹','star'],['settings','设置','gear']
],shareView)
function shareView(id) {
    if(id==='receive') {
        const body=state.pendingReceive?itemRow('receive-detail','phone','Pixel 9','Coast.webp','2.8 MB'):
            empty('等待接收')
        const actions=state.pendingReceive?command('receive:no','拒绝')+command('receive:yes','接收','download',true):''
        return {body,actions}
    }
    if(id==='history') return {body:state.history.map(([dir,name,peer],i)=>
        itemRow('transfer-info:'+i,dir==='发送'?'arrow':'download',name,t(dir)+' · '+peer,'10:24')).join('')||empty('暂无记录')}
    if(id==='settings') return {body:studyFields('share',id,['设备名称','luna-pc'],['接收位置','~/Downloads'],
        ['自动接收收藏设备',false],['显示通知',true])}
    if(id==='incoming'||id==='outgoing') {
        const outgoing=id==='outgoing'
        const link='https://example.org/luna/7214'
        const source=outgoing?detailRow('文件',chosenFile()[1])+detailRow('链接',link):
            studyFields('share',id,['链接',link],['接收位置','~/Downloads'])
        return {body:source,actions:outgoing?command('copy-link','复制链接','copy'):command('web-receive','接收','download')}
    }
    const stars=id==='stars'
    const devices=recipients.map(([name,img],i)=>{
        const saved=state.sharedDevices.includes(i)
        if(stars&&!saved) return ''
        return `<div class="package">${itemRow((stars?'friend-edit:':'recipient:')+i,img,state.friendNames[i]||name,peers.find(row=>row[1]===name)[3],'',state.receiver===i)}
            ${quick('friend:'+i,'star','收藏',saved)}</div>`
    }).join('')
    if(stars) return {body:devices||empty('暂无收藏'),actions:textAction('page:share:send','发送','arrow')}
    const text=id==='text'
    const source=text?studyFields('share',id,['文本和链接',state.clipboard||'https://example.org/Coast']):
        detailRow('文件',chosenFiles().map(key=>fileItem(key)[1]).join(' · '))
    return {body:source+devices,actions:`<span>${escapeText(state.friendNames[state.receiver]||recipients[state.receiver][0])}</span>`+
        command('send:'+id,'发送','sharing',true)}
}
addTool('sync','Syncthing','refresh',[
    ['folders','共享文件夹','folder'],['devices','远程设备','network'],['general','常规','gear']
],syncView)
function syncView(id) {
    if(id==='general') return {body:studyFields('sync',id,['设备名称','luna-pc'],['自动启动',true],['局域网发现',true])}
    const entries=id==='folders'?[['~/Pictures','pictures'],['~/Documents','documents'],['~/Downloads','download']]:recipients
    const rows=entries.map(([name,img],i)=>{
        const key=i+(id==='folders'?0:3)
        const active=state.synced.includes(key)
        return itemRow('sync-toggle:'+key,img,name,'',active?'同步中':'已暂停',active)
    }).join('')
    return {body:rows,actions:command('sync-all:'+id,'全部同步','refresh')}
}
Object.assign(studyActions,{
    recipient:i=>selectStudyItem('receiver',i,'recipient'),
    friend(i){toggle(state.sharedDevices,+i);render()},
    'receive-detail'(){
        popup('接收',`<img class="full-photo" src="${wall(1)}" alt="Coast.webp">`+detailRow('Pixel 9','Coast.webp'),
            command('receive:no','拒绝')+command('receive:yes','接收'))
    },
    receive(value){
        state.pendingReceive=false
        if(value==='yes') {
            const key=appendFile('download','Coast.webp',1)
            state.history.unshift(['接收',fileItem(key)[1],'Pixel 9'])
        }
        render()
    },
    send(id){
        const peer=state.friendNames[state.receiver]||recipients[state.receiver][0]
        const files=id==='text'?[studyValue('share','text','文本和链接',state.clipboard||'https://example.org/Coast')]:
            chosenFiles().map(key=>fileItem(key)[1])
        for(const name of files) state.history.unshift(['发送',name,peer])
        run('page:share:history')
    },
    'transfer-info'(i){
        const [dir,name,peer]=state.history[i]
        popup('详细信息',detailRow('设备',peer)+detailRow(dir,name)+detailRow('状态','已完成'))
    },
    'sync-toggle'(i){toggle(state.synced,+i);render()},
    'sync-all'(id){
        const start=id==='folders'?0:3
        for(let i=start;i<start+3;i++) if(!state.synced.includes(i)) state.synced.push(i)
        render()
    },
    sync(){notify('已同步到手机')}
})

const phonePages=[
    ['home','首页','phone'],['nearby','随行锁','lock'],['notes','笔记本','edit'],['tasks','待办事项','tasks'],
    ['temp','临时文件','folder'],['clipboard','剪贴板','pad'],['favorites','收藏夹','star'],
    ['windows','远程窗口','window'],['apps','远程应用','apps'],['screen','远程桌面','lcd']
]
addTool('mobile','Android 手机','phone',phonePages,phoneView)
function phonePanel(id) {
    if(id==='home') return `<div class="phone-brand">${icon('omarchy',48)}<h2>Omarchy XP</h2>
        <small>Pixel 9 · ${t(state.phoneActive?'已连接':'已断开')}</small></div>`+
        itemRow('page:mobile:nearby','lock','随行锁','luna-pc')+
        itemRow('page:mobile:notes','shelf','随手栏','笔记本')+
        itemRow('page:mobile:windows','lcd','远程桌面','Tailscale')
    if(id==='nearby') return `<div class="phone-brand">${icon('lock',48)}<h2>luna-pc</h2>
        <small>Bluetooth · ${state.phoneActive?'−48 dBm':t('已断开')}</small></div>`+
        studyFields('theme','phone',['随行锁',true],['锁屏方式',['合盖锁屏','离开时锁屏']],['开盖时自动解锁',true])+
        command('phone-link',state.phoneActive?'断开连接':'连接','bluetooth',true)
    if(id==='favorites') return clipboardItems().map((name,i)=>state.starred.includes(i)?
        `<div class="package">${itemRow('clip:'+i,'pad',name)}${quick('star:'+i,'star','收藏片段',true)}</div>`:'').join('')||empty('暂无收藏')
    if(sections.shelf.some(([key])=>key===id)) {
        const add=({
            notes:textAction('phone-note','新建笔记本','edit'),
            temp:textAction('phone-import','导入','download'),
            clipboard:textAction('phone-text','新建','edit')
        })[id]||''
        return `<div class="module"><div class="module-body" data-section="${id}">${add}${shelfBody(id)}</div></div>`
    }
    if(id==='screen') {
        const key=state.remoteTarget
        return `<div class="remote-screen" style="background-image:url(${wall()})">
            ${key?`<div class="mini-window" inert>${frame(key,false)}</div>`:icon('files',40)}
            <i style="left:${state.pointerX??52}%;top:${state.pointerY??60}%"></i></div>
            <div class="trackpad" data-trackpad>${icon('mouse',30)}${t('拖动指针')}</div>`+
            textAction('page:mobile:windows','远程窗口','window')+textAction('page:mobile:apps','远程应用','apps')
    }
    const targets=id==='windows'?['files','theme','network']:['files','theme','network','proxy','resources','packages','security']
    return targets.map(key=>itemRow('remote:'+key,appIcon(key),apps[key])).join('')+
        itemRow('remote:','lcd','桌面')
}
function phoneView(id) {
    const back=quick('page:mobile:home','back','首页')
    const title=t(section('mobile',id)[1])
    const body=`<div class="phone-case"><div class="phone-status">10:24 <span>5G　84%</span></div>
        <header>${id==='home'?'':back}<b>${title}</b></header><div class="phone-page">${phonePanel(id)}</div></div>`
    return {body,head:textAction('page:theme:phone','主题设置','gear')}
}
Object.assign(studyActions,{
    'phone-link'(){state.phoneActive=!state.phoneActive;render()},
    'phone-note'(){state.note=state.notes.push('')-1;render('[data-notepad]')},
    remote(key){state.remoteTarget=key;run('page:mobile:screen')}
})
function moveRemotePointer(event) {
    const pad=event.target.closest('[data-trackpad]')
    if(!pad) return
    const cursor=$('.remote-screen>i')
    const box=pad.getBoundingClientRect()
    pad.setPointerCapture(event.pointerId)
    pad.onpointermove=e=>{
        const percent=n=>Math.min(98,Math.max(0,n*100))
        state.pointerX=percent((e.clientX-box.x)/box.width)
        state.pointerY=percent((e.clientY-box.y)/box.height)
        cursor.style.left=state.pointerX+'%'
        cursor.style.top=state.pointerY+'%'
    }
    pad.onlostpointercapture=()=>pad.onpointermove=null
}

studyShortcuts.push(['共享与隐私',[
    ['添加公钥','card','public-key'],['编辑收藏','star','friend-edit:0'],
    ['新建剪贴板片段','edit','phone-text'],['导入文件','download','phone-import']
]])
Object.assign(studyActions,{
    'public-key'(){
        formDialog('identity','添加公钥',`<label class="field">${t('身份')}<input name="label" required value="Studio"></label>`+
            detailRow('公钥','age1…sample'),'添加')
    },
    'friend-edit'(i){
        const name=state.friendNames[i]||recipients[i][0]
        formDialog('friend','编辑收藏',`<input name="index" type="hidden" value="${i}">
            <label class="field">${t('名称')}<input name="label" required value="${escapeText(name)}"></label>`,'应用')
    },
    'copy-link'(){copyValue('https://example.org/luna/7214')},
    'web-receive'(){
        const url=studyValue('share','incoming','链接','https://example.org/luna/7214')
        if(!/^https?:\/\//.test(url)) return notify('请输入有效地址')
        const key=appendFile('download','Azul.webp',1)
        state.history.unshift(['接收',fileItem(key)[1],url])
        run('page:share:history')
    },
    'phone-text'(){
        formDialog('clip','新建剪贴板片段',`<textarea name="text" required aria-label="${t('剪贴板')}"></textarea>`,'添加')
    },
    'phone-import'(){
        popup('导入文件',['pictures-0','documents-0','audio-0'].map(key=>itemRow('phone-add:'+key,fileItem(key)[2],fileItem(key)[1])).join(''))
    },
    'phone-add'(key){
        const name=fileItem(key)[1]
        if(!tempFiles().includes(name)) state.files.push(name)
        run('page:mobile:temp')
    }
})
formHandlers.identity=({label})=>{
    if(!label.trim()) return '请输入有效名称'
    if(state.identities.includes(label)) return '名称已存在'
    state.identities.push(label)
    run('page:privacy:keys')
}
formHandlers.friend=({label,index})=>{
    if(!label.trim()) return '请输入有效名称'
    state.friendNames[index]=label
    if(!state.sharedDevices.includes(+index)) state.sharedDevices.push(+index)
    run('page:share:stars')
}
formHandlers.clip=({text})=>{
    if(!text.trim()) return '请输入内容'
    copyValue(text)
    state.starredOnly=false
    run('page:mobile:clipboard')
}
