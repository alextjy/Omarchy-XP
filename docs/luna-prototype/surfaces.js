const avatars=[
    '../../alextjy.luna/avatars/guest.png','../../alextjy.luna/avatars/dog.png',
    '../../alextjy.luna/avatars/cat.png','../../alextjy.luna/avatars/duck.png',
    '../../alextjy.luna/avatars/palm-tree.png','../../alextjy.luna/avatars/red-flower.png',
    '../../alextjy.luna/avatars/lift-off.png','../../alextjy.luna/avatars/snowflake.png'
]
const surfaceEntries=[
    ['wifi','Wi-Fi','wifi'],['bluetooth','蓝牙','bluetooth'],['volume','音量','speaker'],
    ['calendar','日历','calendar'],['notice','通知','sheet'],['input','输入法','keys'],
    ['overview','窗口总览','window'],['workspaces','切换工作区','apps'],['snap','窗口贴靠','lcd'],
    ['clip','划词工具栏','edit'],['cables','线材查看','plug'],['drawer','通知区域','menu'],
    ['lock','欢迎屏幕','lock'],['power','关闭计算机','power']
]
const desktopLinks=[
    ['files','我的电脑','app:files'],['pictures','图片','page:files:pictures'],['theme','主题设置','app:theme'],
    ['network','网上邻居','app:network'],['proxy','宽带连接','app:proxy'],['resources','资源管理器','app:resources'],
    ['mobile','Android 手机','app:mobile']
]
const gadgets=[
    ['模拟时钟','clock'],['日历','calendar'],['音乐','music'],['便签','edit'],['天气','globe'],['倒计时','clock'],['资源监控','resources']
]
const surfaceLink=([id,title,img])=>[title,img,'surface:'+id]
studyShortcuts.push(['桌面与任务栏',surfaceEntries.map(surfaceLink)],['个性化',[
    ['选择头像','card','avatars'],['桌面快捷方式','arrow','shortcuts'],['录制按键','keys','record'],
    ['切换账户','card','accounts'],['载入 YAML','sheet','yaml'],['远程授权','phone','pair'],
    ['设备属性','network','info:network:studio'],['卸载 Omarchy XP','bin','uninstall']
]])
Object.assign(state,{
    desktopLinks:[0,1,2],avatar:0,align:{},month:11,day:24,year:2026,wifi:[0],bluetooth:[0,1],
    volume:42,input:0,account:0,notices:['设备已连接','检查更新'],workspace:0,muted:false
})
function desktopItems() {
    return state.desktopLinks.map(n=>desktopLinks[n]).map(([key,title,cmd])=>[appIcon(key),title,cmd])
}
function studyTray() {
    return quick('app:shelf','shelf','随手栏')+quick('app:network','network','网上邻居')+
        quick('surface:drawer','up','通知区域')+quick('surface:wifi','wifi','Wi-Fi')+
        quick('surface:bluetooth','bluetooth','蓝牙')+quick('surface:volume','speaker','音量')+
        btn('surface:calendar','<time>10:24</time>','','日历')
}
function widgetView(i) {
    const [name,img]=gadgets[i]
    const content=['10:24',state.year+' / '+(state.month+1)+' / '+state.day,'Sea breeze',noteValue().split('\n')[0],
        '22 °C','00:30:00','CPU 18%'][i]
    return `<span>${icon(img,28)}<b>${t(name)}</b><small>${escapeText(content)}</small></span>`
}
function hasWidget(i) {
    return studyValue('theme','widgets',gadgets[i][0],false)
}
function desktopWidgets() {
    if(!studyValue('theme','widgets','显示小组件',true)) return ''
    const active=gadgets.map((_,i)=>hasWidget(i)?btn('widget:'+i,widgetView(i)):'').join('')
    return active?`<aside class="widget-list scroll">${active}</aside>`:''
}
function settingExtras(app,id) {
    const links={
        desktop:[['桌面快捷方式','arrow','shortcuts'],['卸载 Omarchy XP','bin','uninstall']],sounds:[['选择头像','card','avatars'],surfaceLink(surfaceEntries[11])],
        monitor:[['资源管理器','resources','app:resources']],phone:[['Android 手机','phone','app:mobile'],['远程授权','lock','pair']],
        updates:[['检查更新','refresh','app:packages'],['线材查看','plug','surface:cables']],
        layout:[['窗口总览','window','surface:overview'],['切换工作区','apps','surface:workspaces']],
        snap:[['窗口贴靠','window','surface:snap']],calendar:[['日历','calendar','surface:calendar']],
        clip:[['划词工具栏','edit','surface:clip']],input:[['输入法','keys','surface:input']],
        touch:[['录制按键','keys','record']],keys:[['录制按键','keys','record']],
        plugins:[['安装插件','box','plugin']],account:[['切换账户','card','accounts']],
        about:[['诊断','toolbox','diagnostics']],logi:[['设备属性','mouse','mouse-info']]
    }
    if(app==='theme'&&id==='widgets') {
        return `<div class="widget-picker">${gadgets.map(([,img],i)=>btn('widget:'+i,widgetView(i),'','预览',hasWidget(i))).join('')}</div>`
    }
    const extras=links[id]?.map(([title,img,cmd])=>textAction(cmd,title,img)).join('')||''
    return extras?`<div class="setting-links">${extras}</div>`:''
}
function calendarPage() {
    const first=new Date(state.year,state.month,1)
    const length=new Date(state.year,state.month+1,0).getDate()
    const sunday=Number(studyValue('theme','calendar','一周开始于',0))
    const offset=(first.getDay()+6+sunday)%7
    const days=Array.from({length:7},(_,i)=>new Date(2026,0,5+i-sunday).toLocaleDateString(state.lang,{weekday:'narrow'}))
    const dates=Array.from({length:length+offset},(_,i)=>i<offset?'<span></span>':
        btn('day:'+(i+1-offset),i+1-offset,'','',state.day===i+1-offset))
    const title=first.toLocaleDateString(state.lang,{year:'numeric',month:'long'})
    const sub=studyValue('theme','calendar','显示订阅日程',true)
    return `<div class="month">${quick('month:-1','back','上个月')}<b>${title}</b>${quick('month:1','next','下个月')}</div>
        <div class="calendar-grid">${days.map(text=>`<small>${text}</small>`).join('')}${dates.join('')}</div>`+
        detailRow(state.month+1+'/'+state.day,sub&&state.day===24?'整理海边的照片':'暂无日程')+
        textAction('page:theme:calendar','订阅','gear')
}
const devicesByKind={wifi:['Studio 5G','Luna Guest','Workshop'],bluetooth:['Studio Audio','MX Keys','Pixel 9']}
function surfaceBody(kind) {
    if(devicesByKind[kind]) {
        return devicesByKind[kind].map((name,i)=>{
            const on=state[kind].includes(i)
            return itemRow('radio:'+kind+':'+i,kind==='wifi'?'signal':['speaker','keys','phone'][i],
                name,'',on?'已连接':'连接',on)
        }).join('')
    }
    if(kind==='calendar') return calendarPage()
    if(kind==='volume') return `<div class="volume-line">${quick('mute','speaker','静音',state.muted)}
        <input type="range" data-volume aria-label="${t('音量')}" value="${state.muted?0:state.volume}"><output>${state.muted?0:state.volume}%</output></div>`+
        studyFields('sound','output',['设备',['Studio Audio','HDMI','USB-C']])
    if(kind==='cables') return detailRow('USB-C','20 V · 3.25 A')+detailRow('USB 3.2','10 Gbps')+detailRow('DisplayPort','4K · 60 Hz')
    if(kind==='input') return sources.map((name,i)=>itemRow('input-source:'+i,'keys',name,'',state.input===i?'使用中':'',state.input===i)).join('')
    if(kind==='notice') return state.notices.map((name,i)=>itemRow('message:'+i,'sheet',name,'10:24')).join('')+
        (state.notices.length?textAction('clear-notices','清空','bin'):empty('暂无通知'))
    if(kind==='snap') return `<div class="snap-grid">${[['left','左半屏'],['right','右半屏'],['top','上半屏'],
        ['bottom','下半屏'],['full','最大化'],['center','还原']].map(([key,title])=>btn('align:'+key,
        `<i class="snap-${key}"></i>${t(title)}`)).join('')}</div>`
    if(kind==='workspaces') return ['files','theme','network','resources'].map((app,i)=>
        itemRow('workspace:'+i+':'+app,appIcon(app),apps[app],'',String(i+1),state.workspace===i)).join('')
    if(kind==='drawer') return ['notice','input','cables','overview','workspaces','snap','clip'].map(id=>{
        const [,title,img]=surfaceEntries.find(entry=>entry[0]===id)
        return itemRow('surface:'+id,img,title)
    }).join('')+itemRow('app:resources','resources','资源管理器','CPU 18% · 6.2 GB')
    if(kind==='clip') return `<p class="excerpt">Blue hour · 18:24</p>`+
        textAction('excerpt:copy','复制','copy')+textAction('excerpt:translate','翻译','globe')+textAction('excerpt:stash','加入随手栏','shelf')
    if(kind==='power') return ['挂起','关闭计算机','重新启动'].map((label,i)=>
        itemRow('power:'+i,['clock','power','refresh'][i],label)).join('')
}
function studyFlyout(kind) {
    if(kind==='overview') {
        const keys=[...new Set([state.base,'files','network','theme'])].slice(0,3)
        return keys.map(app=>`<div class="overview-item" data-app="${app}" aria-current="${state.base===app}">
            ${miniature(app)}${btn('pick:'+app,icon(appIcon(app),20)+appTitle(app),'pick-window')}</div>`).join('')
    }
    if(kind==='lock') return `<time>10:24</time><div>${icon('omarchy',58)}<h2>Omarchy XP</h2></div>`+
        btn('unlock',avatar()+'Guest'+icon('next',28),'login','解锁')
    const [,title,img]=surfaceEntries.find(entry=>entry[0]===kind)
    return `<div class="flyout-title">${icon(img,21)}<b>${t(title)}</b>${quick('retract','close','关闭')}</div>
        <div class="surface-content scroll">${surfaceBody(kind)}</div>`
}
function refreshFlyout(kind) {
    const area=$('.fly-'+kind+' .surface-content')
    if(!area) return
    const scroll=area.scrollTop
    area.innerHTML=surfaceBody(kind)
    area.scrollTop=scroll
}
function openSurface(kind,source) {
    const origin=sourceBounds(source?.closest('button'))
    const same=$('.fly-'+kind+':not([data-leaving])')
    dismissFlyout()
    if(same) return
    if(panel(state.app)&&!state.pinned) run('dismiss')
    const flyout=showFlyout(kind,origin)
    flyout.querySelector('button:not([inert] *)')?.focus({preventScroll:true})
}
function initSurfaces() {
    stage.addEventListener('pointerdown',moveRemotePointer)
    stage.addEventListener('contextmenu',event=>{
        const shortcut=event.target.closest('.shortcut')
        if(!shortcut&&!event.target.matches('.workarea')) return
        event.preventDefault()
        const actions=shortcut?itemRow(shortcut.dataset.cmd,'arrow','打开'):''
        const bin=shortcut?.classList.contains('trash')
        const options=bin?itemRow('file-bin','sheet','回收站属性')+itemRow('empty-bin','bin','清空回收站'):
            itemRow('shortcuts','card','桌面快捷方式')+itemRow('page:theme:widgets','widgets','桌面小组件')
        motion.remember('desktop',shortcut||$('.shortcut[data-cmd="app:theme"]'))
        popup('桌面',actions+options+itemRow('page:theme:desktop','theme','主题设置'))
    })
    document.addEventListener('pointerdown',event=>{
        if(!event.target.closest('.motion-flyout,[data-cmd^="surface:"],#variants')) dismissFlyout()
    })
    stage.addEventListener('input',event=>{
        if(!event.target.hasAttribute('data-volume')) return
        state.volume=event.target.valueAsNumber
        state.muted=false
        event.target.nextElementSibling.textContent=state.volume+'%'
        $('.fly-volume [data-cmd="mute"]').setAttribute('aria-pressed','false')
    })
    document.addEventListener('visibilitychange',scheduleSlides)
    document.addEventListener('keydown',event=>{
        const recording=dialog.querySelector('[data-record]')
        if(!dialog.open||!recording||['Escape','Tab','Enter'].includes(event.key)) return
        event.preventDefault()
        recording.textContent=[event.ctrlKey?'Ctrl':'',event.altKey?'Alt':'',event.shiftKey?'Shift':'',event.code].filter(Boolean).join(' + ')
    })
    dialog.addEventListener('click',event=>{
        if(event.target===dialog) dismissDialog()
    })
}
Object.assign(studyActions,{
    surface:(kind,unused,event)=>openSurface(kind,event.target),
    retract:dismissFlyout,
    unlock:dismissFlyout,
    month(delta){
        const next=new Date(state.year,state.month+Number(delta),1)
        state.month=next.getMonth()
        state.year=next.getFullYear()
        state.day=1
        refreshFlyout('calendar')
    },
    day(n){state.day=+n;refreshFlyout('calendar')},
    mute(){state.muted=!state.muted;refreshFlyout('volume')},
    radio(kind,i){
        if(kind==='wifi') state.wifi=state.wifi.includes(+i)?[]:[+i]
        else toggle(state.bluetooth,+i)
        refreshFlyout(kind)
    },
    'input-source'(i){state.input=+i;refreshFlyout('input')},
    'clear-notices'(){state.notices=[];refreshFlyout('notice')},
    message(i){run(state.notices[i]==='设备已连接'?'app:network':'page:theme:updates')},
    align(side){
        state.align[state.base]=['center','full'].includes(side)?'':side
        state.maximized=side==='full'
        activate(state.base)
        render('',false,'align')
    },
    workspace(i,key){state.workspace=+i;activate(key);render('',true,'workspace')},
    pick(key){activate(key);render('',true,'pick:'+key)},
    power(i){
        dismissFlyout()
        if(i==='2') {run('reset-demo');return}
        openSurface('lock')
    },
    excerpt(action){
        if(action==='copy') return copyValue('Blue hour · 18:24')
        if(action==='translate') return popup('翻译',detailRow('Blue hour','蓝调时刻'))
        state.note=state.notes.push('Blue hour · 18:24')-1
        run('app:shelf')
    },
    avatars(){
        const items=avatars.map((src,i)=>btn('avatar:'+i,`<img src="${src}" alt="Guest ${i+1}">`,'','',state.avatar===i))
        popup('选择头像',`<div class="portraits">${items.join('')}</div>`)
    },
    avatar(i){state.avatar=+i;render()},
    shortcuts(){
        popup('桌面快捷方式',desktopLinks.map(([key,title],i)=>
            itemRow('shortcut-toggle:'+i,appIcon(key),title,'',state.desktopLinks.includes(i)?'移除':'添加')).join(''))
    },
    'shortcut-toggle'(i){toggle(state.desktopLinks,+i);render();studyActions.shortcuts()},
    widget(i){
        popup('桌面小组件',`<div class="widget-picker single">${widgetView(+i)}</div>`,
            command('widget-toggle:'+i,hasWidget(i)?'移除':'添加','widgets',true))
    },
    'widget-toggle'(i){
        state.settings[fieldKey('theme','widgets',gadgets[i][0])]=!hasWidget(i)
        render()
    },
    record(){
        popup('录制按键',`<div class="record" data-record>${t('请按下快捷键')}</div>`,
            command('hide','取消')+command('record-save','应用','',true))
    },
    'record-save'(){
        const keys=dialog.querySelector('[data-record]').textContent
        if(keys===t('请按下快捷键')) return
        state.draft[fieldKey('theme','keys','按键')]=keys
        run('page:theme:keys')
    },
    accounts(){
        popup('切换账户',['guest@example.org','studio@example.org'].map((email,i)=>
            itemRow('account:'+i,'card',email,'',state.account===i?'使用中':'',state.account===i)).join(''))
    },
    account(i){state.account=+i;run('page:network:account')},
    pair(){
        popup('远程授权',`<div class="pairing">${icon('phone',42)}<b>luna-pc</b><code>314 527</code></div>`,
            command('hide','取消')+command('page:mobile:windows','连接','',true))
    },
    plugin(){state.settings[fieldKey('theme','plugins','Omarchy Bar')]=true;render();notify('已安装')},
    uninstall(){
        popup('卸载 Omarchy XP',detailRow('Omarchy XP','1.7.0-rc.1')+detailRow('个人文件','保留'),
            command('hide','取消')+command('remove-demo','模拟卸载','bin'))
    },
    'remove-demo'(){notify('演示已完成')},
    'mouse-info'(){popup('MX Master 3S',detailRow('电量','84%')+detailRow('连接','Bluetooth')+detailRow('DPI',studyValue('theme','logi','指针速度',1600)))},
    diagnostics(){popup('诊断',detailRow('Omarchy XP','1.7.0-rc.1')+detailRow('Hyprland','可用')+detailRow('MCP','可用'))},
    sample(key){
        const destinations={packages:'page:packages:updates',ClamAV:'app:security',lock:'surface:lock',power:'surface:power'}
        if(destinations[key]) return run(destinations[key])
        previewNotice(key)
    },
    tool(){
        const current=label=>{
            const key=fieldKey('network','tools',label)
            return state.draft[key]??state.settings[key]
        }
        const cmd=['status','ping','netcheck','version'][current('命令')||0]
        const peer=current('参数')||'studio'
        const result={
            status:peers.map(r=>r[3]+'   '+r[1]+'   '+t(r[5])).join('\n'),
            ping:'pong   '+peer+'   8 ms',
            netcheck:'UDP   ✓\nIPv4   ✓\nIPv6   ✓',
            version:'Tailscale · Linux / amd64'
        }
        popup('Tailscale',`<pre class="terminal">tailscale ${cmd}\n\n${escapeText(result[cmd])}</pre>`)
    },
    yaml(){
        const config=studyValue('proxy','controller','运行配置','')||'mixed-port: 7890\nmode: rule\nipv6: true'
        formDialog('yaml','载入 YAML',`<textarea aria-label="YAML" name="yaml" required>${escapeText(config)}</textarea>`,'替换运行配置')
    }
})
formHandlers.yaml=({yaml})=>{
    if(!yaml.includes(':')) return '请输入有效配置'
    const key=fieldKey('proxy','controller','运行配置')
    state.settings[key]=yaml
    delete state.draft[key]
    run('page:proxy:controller')
}
if(wholeStudy) {
    startTargets.security=['ClamAV','shield','app:security']
    startGroups.system.unshift('resources')
    startGroups.install=['packages','plugins','security']
    startGroups.apps=startGroups.apps.filter(key=>!['browser','terminal'].includes(key))
    startGroups.apps.push('browser','terminal')
}
