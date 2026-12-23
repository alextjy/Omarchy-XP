// One collection of destinations and controls feeds every navigation pattern.
const sections = {
    theme:[
        ['desktop','桌面','lcd','壁纸、图标与语言'],
        ['widgets','桌面小组件','widgets','时钟、日历与布局'],
        ['sounds','开始菜单和声音','speaker','头像、通知区域和音效'],
        ['monitor','资源监控','signal','任务栏读数与网卡'],
        ['updates','更新和线材','box','检查更新与 USB 设备'],
        ['phone','Android 手机','phone','随行锁与远程桌面'],
        ['corners','触发角','arrow','四角动作与停留时间'],
        ['edge','随手栏','shelf','屏幕边缘与模块顺序'],
        ['clip','划词工具栏','edit','文字操作与搜索引擎'],
        ['calendar','日历','calendar','农历、假期与订阅'],
        ['omarchy','Omarchy 设置','omarchy','外观、电源与默认应用'],
        ['plugins','Omarchy 插件','box','插件管理与更新'],
        ['logi','罗技设备','mouse','指针速度与滚轮'],
        ['mcp','MCP 服务器','lock','本机访问权限'],
        ['about','关于与诊断','omarchy','版本与运行状态'],
        ['snap','拖动与吸附','window','屏幕边缘和预览'],
        ['title','标题栏手势','touch','双指滑动和中键'],
        ['bar','任务栏手势','start','任务按钮与空白区域'],
        ['layout','分屏与快捷键','keys','窗口间距与排列'],
        ['track','触控板','mouse','轻触、滚动与速度'],
        ['touch','触控操作','touch','手势绑定与按键'],
        ['sensitivity','灵敏度','gear','长按时长与转向角'],
        ['input','输入法','edit','输入源与切换提示'],
        ['abc','智能 ABC·改','keys','候选词与标点'],
        ['rules','切换规则','sheet','按应用选择输入法'],
        ['keys','输入法快捷键','keys','修饰键与输入源']
    ],
    network:[
        ['devices','网络设备','network','IP · MagicDNS'],
        ['general','常规','pc','DNS · Tailscale'],
        ['route','路由','router','出口节点'],
        ['access','访问','lock','SSH · Web'],
        ['advanced','高级','gear','Netfilter · UDP'],
        ['account','账户','card','guest@example.org'],
        ['tools','Tailscale 工具','toolbox','status · ping · netcheck']
    ],
    proxy:[
        ['groups','代理组','proxy','节点与延迟'],
        ['general','常规','gear','代理模式与日志'],
        ['ports','端口','plug','HTTP · SOCKS'],
        ['tun','TUN','router','DNS · MTU'],
        ['controller','控制器','pc','127.0.0.1:9090'],
        ['advanced','高级','toolbox','UID · TProxy'],
        ['activity','运行状态','signal','流量、连接与规则']
    ],
    files:[
        ['home','我的电脑','files'], ['documents','文档','documents'], ['download','下载','download'],
        ['pictures','图片','pictures'], ['audio','音乐','audio'], ['video','视频','video'],
        ['desktop','桌面','lcd'], ['system','Omarchy','drive'], ['backup','Archive','thumb'],
        ['nas','Studio NAS','remote'], ['bin','回收站','bin']
    ],
    shelf:[
        ['notes','笔记本','edit'], ['tasks','待办事项','tasks'], ['clipboard','剪贴板','pad'], ['temp','临时文件','folder']
    ],
    start:[
        ['apps','应用程序','apps'],['places','收藏夹','star'],['appearance','外观','theme'],
        ['trigger','触发','play'],['setup','设置','gear'],['install','安装','box'],['remove','移除','bin'],
        ['update','更新','arrow'],['learn','学习','book'],['system','系统','power']
    ]
}
const themeGroups = [
    ['外观',['desktop','widgets','sounds','monitor','edge','calendar']],
    ['窗口管理',['snap','title','bar','layout','corners']],
    ['触控和输入',['track','touch','sensitivity','clip','input','abc','rules','keys']],
    ['设备和系统',['phone','logi','omarchy','plugins','updates','mcp','about']]
]
const edges = ['上边缘','下边缘','左边缘','右边缘']
const gestures = ['窗口总览','最小化','最大化','切换工作区','开始菜单','随手栏','无']
const sources = ['智能 ABC·改','键盘 · US','跟随应用']
const forms = {
    theme:{
        widgets:[['显示与排列',['显示小组件',true],['对齐到网格',true],['避开桌面图标',true],['锁定小组件',false]],
            ['已安装',['模拟时钟',true],['日历',true],['资源监控',false],['便签',false],['天气',false]]],
        sounds:[['开始菜单和通知区域',['悬停展开子菜单',true],['自动隐藏通知图标',false]],['声音',['启用系统音效',true],['音效预览',['启动','通知','清空回收站']]]],
        monitor:[['任务栏读数',['显示资源监控',true],['处理器',true],['内存',true],['网络速度',false]],
            ['采样',['更新间隔',['1 s','2 s','5 s']],['网卡',['自动选择','wlan0','eth0']],['显示方式',['曲线','柱状','无']]]],
        updates:[['主题更新',['自动安装主题更新',false],['自动更新 AppImage',true],['检查间隔',['每天','每周','手动']]],['线材查看',['插入时显示',true],['触发边缘',edges]]],
        phone:[['Pixel 9 · Android',['随行锁',true],['锁屏方式',['合盖锁屏','离开时锁屏']],['开盖时自动解锁',true]],
            ['远程桌面',['允许手机遥控',false],['连接方式',['Tailscale','USB']]]],
        corners:[['触发角',...['左上角','右上角','左下角','右下角'].map((title,i)=>[title,gestures,i===0?0:6]),['停留时间',350,0,1000,50,'ms']]],
        edge:[['触发方式',['鼠标停留在屏幕边缘时打开随手栏',true],['触发边缘',edges],['停留时间',350,0,1000,50,'ms']],
            ['显示与排列',['笔记本',true],['待办事项',true],['剪贴板',true],['临时文件',true]],
            ['存放位置',['文件夹','~/Documents/Shelf']]],
        clip:[['划词工具栏',['选中文字时显示',true],['长按显示',false],['搜索引擎',['Google','Bing','DuckDuckGo']]],
            ['文字操作',['复制',true],['搜索',true],['翻译',true],['加入随手栏',false]]],
        calendar:[['日历',['显示农历',true],['显示节假日',true],['一周开始于',['星期一','星期日']]],['订阅',['iCalendar URL','https://example.org/calendar.ics'],['显示订阅日程',true]]],
        omarchy:[['外观',['窗口间距',8,0,32,1,'px'],['文字大小',['100%','115%','125%']],['动画',true],['夜灯',false]],
            ['默认应用',['浏览器',['Brave','Firefox']],['终端',['Ghostty','Alacritty']]],['电源',['充电上限',80,50,100,5,'%'],['空闲时挂起',true]]],
        plugins:[['已安装',['Omarchy XP',true],['Omarchy Bar',false],['自动检查更新',true]],['安装插件',['Git URL','https://github.com/omacom/omarchy']]],
        logi:[['MX Master 3S · 84%',['指针速度',1600,400,8000,100,'DPI'],['报告速率',['125 Hz','250 Hz','500 Hz']]],
            ['滚轮',['滚动模式',['SmartShift','自由滚动','分段滚动']],['切换阈值',24,1,50,1,'RPS'],['自然滚动',false]]],
        mcp:[['本机访问权限',['启用本机 MCP 访问',false],['写入主题设置',false],['写入系统设置',false]],['客户端',['客户端',['Codex','Claude Code']],['stdio','omarchy-xp mcp']]],
        snap:[['边缘动作',['启用边缘吸附',true],['上边缘',['最大化','上半屏','无']],['左边缘',['左半屏','左三分之一','无']],['右边缘',['右半屏','右三分之一','无']]],
            ['吸附预览',['显示预览',true],['边框宽度',3,1,10,1,'px'],['不透明度',45,10,100,5,'%']]],
        title:[['标题栏手势',['双指上滑',gestures,2],['双指下滑',gestures,1],['双指左滑',gestures,3],['双指右滑',gestures,3],['中键单击',gestures,6]]],
        bar:[['任务按钮',['双指上滑',gestures],['双指下滑',gestures,1]],['空白区域',['向左滑动',gestures,3],['向右滑动',gestures,3],['双指捏合',gestures,0]]],
        layout:[['分屏',['窗口间距',8,0,32,1,'px'],['拖动时恢复尺寸',true],['同步调整相邻窗口',true],['移动指针',false]],['快捷键',['修饰键',['Super','Ctrl','Alt']],['分屏快捷键','Super + ← / →']]],
        track:[['触控板',['轻触点击',true],['自然滚动',true],['打字时禁用',true],['指针速度',50,0,100,5,'%']],['滚动',['滚动速度',100,20,200,5,'%']]],
        touch:[['手势规则',['启用触控操作',true],['输入设备',['触控板','触摸屏','鼠标']],['手势',['双指上滑','双指下滑','双指捏合','长按']],['执行操作',gestures],['范围',['所有应用','当前窗口']]]],
        sensitivity:[['触控操作',['长按时长',450,100,1000,50,'ms'],['转向角',45,10,90,5,'°']],['手势识别',['超时',800,100,2000,50,'ms'],['反转方向',false]]],
        input:[['输入源',['默认输入法',sources],['按应用记忆',true],['在任务栏显示',true]],['切换提示',['切换时显示',true],['位置',['光标附近','屏幕中央']],['显示时间',800,200,2000,100,'ms']]],
        abc:[['Fcitx5 · Rime',['启用智能 ABC·改',true],['简体中文',true],['英文标点',false],['每页候选词',5,3,10,1,'']],['词典',['用户词典',true],['显示笔画提示',false]]],
        rules:[['切换规则',['匹配方式',['应用标识','窗口标题']],['匹配内容','com.mitchellh.ghostty'],['输入源',sources,1],['英文标点',true]]],
        keys:[['输入法快捷键',['触发方式',['单击','双击','长按']],['按键','Shift_L'],['输入源',sources,1],['仅在当前窗口生效',false]]]
    },
    network:{
        general:[['本机',['计算机名','luna-pc'],['账户昵称','Guest']],['网络访问',['使用 Tailscale DNS',true],['接受子网路由',true]],['更新',['检查更新',true],['自动安装更新',false]]],
        route:[['出口节点',['出口节点',['无','studio','nas']],['允许访问局域网',true]],['共享本机连接',['发布为出口节点',false],['用作应用连接器',false],['子网路由','192.168.1.0/24']]],
        access:[['远程访问',['阻止传入连接',false],['Tailscale SSH',false],['网页管理',false],['共享设备安全状态',false]],['本机管理',['操作员','guest']]],
        advanced:[['转发',['Netfilter',['on','nodivert','off']],['子网路由源地址转换',true],['有状态过滤',false]],['中继',['UDP 端口','41641'],['静态端点','']]],
        account:[['Guest · guest@example.org',['所属网络',['example.org','studio.example.org']]],['MagicDNS',['MagicDNS','luna-pc.example.ts.net']]],
        tools:[['Tailscale CLI',['命令',['status','ping','netcheck','version']],['参数','studio']]]
    },
    proxy:{
        general:[['代理设置',['代理模式',['规则','全局','直连']],['日志级别',['警告','信息','错误','静默']],['查找进程',['按需','总是','从不']],['出站网卡',['自动选择','wlan0','eth0']]],
            ['连接选项',['启用 IPv6',true],['并发连接多个 IP 地址',false],['启用域名嗅探',true]]],
        ports:[['监听端口',['混合端口','7890'],['HTTP','7891'],['SOCKS','7892'],['Redir','0'],['TProxy','0']],
            ['局域网',['允许局域网连接',false],['绑定地址','127.0.0.1'],['允许网段','192.168.0.0/16'],['阻止网段',''],['免验证网段','']]],
        tun:[['虚拟网卡',['启用 TUN',true],['协议栈',['Mixed','System','gVisor']],['设备','Mihomo'],['MTU','1500']],['DNS',['DNS 模式',['fake-ip','redir-host']],['DNS 劫持','any:53']],['路由',['自动路由',true],['严格路由',false]]],
        controller:[['Mihomo API',['地址','127.0.0.1'],['端口','9090']],['YAML',['运行配置','mixed-port: 7890']]],
        advanced:[['路由过滤',['排除网段','10.0.0.0/8'],['指定网卡','wlan0'],['排除 UID','1000']],['监听',['Shadowsocks',''],['VMess',''],['TUIC','']]]
    }
}
function fieldKey(app,id,title) {
    return app+'.'+id+'.'+title
}
function field(app,id,[title,initial,min,max,step,unit]) {
    const key = fieldKey(app,id,title)
    const value = state.draft[key] ?? state.settings[key] ?? (Array.isArray(initial) ? (min||0) : initial)
    const attr = `data-field="${key}" aria-label="${t(title)}"`
    if (typeof initial==='boolean') {
        return `<label class="check"><input type="checkbox" ${attr} ${value?'checked':''}>${t(title)}</label>`
    }
    let control
    if (Array.isArray(initial)) {
        control = `<select ${attr}>${options(initial.map((entry,i)=>[i,entry]),value)}</select>`
    } else if (typeof initial==='number') {
        control = `<span class="range"><input type="range" min="${min}" max="${max}" step="${step}" ${attr} value="${value}"><output>${value} ${unit}</output></span>`
    } else {
        control = `<input ${attr} type="text" value="${escapeText(value)}">`
    }
    return `<label class="field"><span>${t(title)}</span>${control}</label>`
}
function settingsForm(app,id) {
    const groups = forms[app][id] || []
    let after=''
    if (id==='desktop') return desktopSettings()
    if (id==='about') return `<div class="about">${icon('omarchy',64)}<h2>Omarchy XP</h2>1.7.0-rc.1</div>`+
        groupBox('诊断',['Omarchy','Hyprland','Quickshell','MCP'].map(v=>`<div class="info">${icon('ok')} ${v}<span>${t('可用')}</span></div>`).join(''))
    if (id==='edge') after=command('app:shelf','打开随手栏','shelf')
    if (id==='tools') after=command('tool','运行预览','play')
    if (id==='controller') after=command('yaml','载入 YAML','folder')
    const content=groups.map(([title,...fields],i)=>{
        const rows=fields.map(f=>field(app,id,f)).join('')
        if(state.variant==='D'&&title!==section(app,id)[1]) return groupBox(title,rows)
        if(i===0||state.variant==='B') return rows
        return `<details><summary>${t(title)}</summary>${rows}</details>`
    }).join('')
    return content+after
}
function avatar() {
    return '<img src="../../alextjy.luna/avatars/guest.png" alt="" class="avatar">'
}
function miniDesktop() {
    const entries=state.settings[fieldKey('theme','desktop','显示桌面图标')]===false ? '' :
        ['files','pictures','theme'].map(a=>icon(a,state.settings[fieldKey('theme','desktop','使用大图标')]?21:16)).join('')
    return `<div class="mini-desk" style="background-image:url(${wall()})">
        <span class="mini-icons">${entries}</span><div class="mini-task"><i></i></div></div>`
}
function wallpaperStrip() {
    const walls=photoOrder.map(i=>{
        const label=t(wallNames[i])
        const caption=state.variant==='C'?`<span>${label}</span>`:''
        return btn('wall:'+i,`<img src="${wall(i)}" alt="">${caption}`,'wall',wallNames[i],i===state.wallpaper)
    })
    return `<div class="film">${walls.join('')}</div>`
}
const desktopFields = [
    ['显示桌面图标',true],['使用大图标',false],['自动排列',false],['对齐到网格',true],
    ['排序方式',['手动排列','名称','大小','类型']],['图标列数',['自动','6','8','10','12']],['行数',['自动','5','6','8']]
]
function desktopSettings() {
    const control=f=>field('theme','desktop',f)
    const playback=control(['启用动态壁纸',true])+control(['电池供电时',['电量高于 30% 时播放','始终播放','静态壁纸']])
    const language=`<label class="field">${t('显示语言')}${languageSelect()}</label>`
    const current=`<h3>${t(wallNames[state.wallpaper])}</h3>`
    const grid=wallpaperStrip()
    const icons=desktopFields.map(control)
    const more=rows=>`<details><summary>${t('桌面图标')}</summary>${rows.join('')}</details>`
    switch(state.variant) {
        case 'A': return `<div class="desktop-preview">${miniDesktop()}<div>${current}${playback}</div></div>`+
            grid+icons[0]+more(icons.slice(1))+language
        case 'B': return grid+playback+icons.join('')+language
        case 'C': return grid+playback+more(icons)+language
        case 'D': return groupBox('桌面壁纸',grid+playback)+groupBox('桌面图标',icons.join(''))+language
        case 'E': return miniDesktop()+grid+playback+more(icons)+language
    }
}
function deferred(app,id) {
    if(app==='proxy'&&id==='activity') return false
    return app!=='theme' || ['keys','rules','touch','logi'].includes(id)
}
function formActions(app,id) {
    if(collection(app,id)||id==='about'||id==='activity') return ''
    if(!deferred(app,id)) return `<div class="reset-field">${textAction('reset:'+app+':'+id,'恢复默认值')}</div>`
    const dirty=Object.keys(state.draft).some(key=>key.startsWith(app+'.'+id+'.'))
    return `<div class="save-actions" ${dirty?'':'hidden'}>${command('cancel:'+app+':'+id,'取消')}
        ${command('apply:'+app+':'+id,['keys','rules','touch'].includes(id)?'保存规则':'应用','',true)}</div>`
}
