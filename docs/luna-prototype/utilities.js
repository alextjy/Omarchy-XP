// All changes are scoped to this preview, including process and package operations.
Object.assign(state,{
    paused:[],ended:[],process:0,sampleIndex:0,installed:[0,1,2,3],updated:[],packageLog:[],
    threats:['sample.test'],scanCount:0,log:[],appImage:true
})
const metrics=[
    ['cpu','处理器','tower','18%','Ryzen 7 · 8C / 16T','3.60 GHz',18],
    ['memory','内存','sheet','6.2 GB','16 GB · DDR5','38.8%',39],
    ['gpu','显卡','lcd','12%','Radeon Graphics','638 MHz',12],
    ['disk','磁盘','drive','4.6 MB/s','NVMe · 476 GB','187 GB',28],
    ['traffic','网络','router','8.2 MB/s','wlan0 · Studio 5G','1.4 MB/s',45],
    ['power','电源','plug','84%','USB-C · 65 W','42 Wh',84]
]
addTool('resources','资源管理器','resources',[
    ['overview','概览','resources'],['processes','进程','apps'],...metrics.map(row=>row.slice(0,3))
],resourceView)
const processRows=[
    ['Brave','globe',1824,9.3,890],['Quickshell','window',1290,3.2,214],['Ghostty','window',2212,2.1,98],
    ['Hyprland','lcd',1047,1.6,181],['Mihomo','proxy',1899,0.9,72],['Tailscale','network',389,0.5,41],
    ['LocalSend','sharing',2130,0.3,28],['Syncthing','refresh',429,0.1,22]
]
function resourcePlot(id) {
    const index=metrics.findIndex(row=>row[0]===id)
    const [,title,,value,,,level]=metrics[index]
    const samples=Array.from({length:70},(_,i)=>{
        const n=i+index*14+state.sampleIndex
        const pulse=(Math.sin(n*.4)+Math.cos(n*.93)+Math.sin(n*.18))*4+Math.sin(n*1.97)*3
        const jitter=id==='power'?(i-70)*.12:id==='memory'?pulse*.22:pulse
        return [i*10,Math.round(136-1.3*(level+jitter))]
    })
    const points=samples.map(row=>row.join(',')).join(' ')
    return `<svg class="resource-plot" role="img" aria-label="${t(title)} · ${value}" viewBox="0 0 690 140" preserveAspectRatio="none">
        <polygon fill="#c1e3ff" fill-opacity=".7" points="0,140 ${points} 690,140"/>
        <polyline fill="none" stroke="#226ac7" vector-effect="non-scaling-stroke" stroke-width="2" points="${points}"/></svg>`
}
function resourceView(id) {
    if(id==='processes') {
        const rows=processRows.map(([name,img,pid,cpu,mb],i)=>{
            if(state.ended.includes(i)||!matches('process',name,pid)) return ''
            return itemRow('proc:'+i,img,name,'PID '+pid,
                (state.paused.includes(i)?t('已暂停'):cpu+'%')+'　'+mb+' MB',state.process===i)
        }).join('')
        const i=state.process
        const selected=processRows[i]
        const actions=selected&&matches('process',selected[0],selected[2])?
            `<span>${selected[0]}</span>`+textAction('proc-info','详细信息','sheet')+
            textAction('proc-pause',state.paused.includes(i)?'继续':'暂停')+textAction('proc-stop','结束进程','close'):''
        return {head:search('process','搜索进程'),body:rows||empty(),actions}
    }
    const actions=textAction('resample','刷新','refresh')+textAction('page:resources:processes','进程','apps')
    if(id==='overview') {
        const graphs=metrics.map(([key,label,img,value,device])=>
            btn('page:resources:'+key,`<span>${icon(img,21)}${t(label)}<b>${value}</b></span>
                ${resourcePlot(key)}<small>${device}</small>`,'metric')).join('')
        return {body:`<div class="metrics">${graphs}</div>`,actions}
    }
    const [,title,img,value,device,extra]=metrics.find(row=>row[0]===id)
    const labels={cpu:'频率',memory:'使用率',gpu:'频率',disk:'可用',traffic:'上传',power:'电量'}
    const body=`<div class="reading">${icon(img,34)}${device}<b>${value}</b></div>${resourcePlot(id)}
        <div class="times"><span>−60 s</span><span>0 s</span></div>`+detailRow(labels[id],extra)+
        detailRow(title,value)+(id==='disk'?itemRow('app:storage','storage','磁盘空间'):'')
    return {body,actions}
}
function selectStudyItem(key,index,cmd) {
    state[key]=+index
    render(`[data-cmd="${cmd}:${index}"]`)
    motion.highlight($(`.content [data-cmd="${cmd}:${index}"]`))
}
Object.assign(studyActions,{
    proc:i=>selectStudyItem('process',i,'proc'),
    'proc-info'(){
        const [name,img,pid,cpu,mb]=processRows[state.process]
        popup(name,icon(img,40)+detailRow('PID',pid)+detailRow('处理器',cpu+'%')+detailRow('内存',mb+' MB'))
    },
    'proc-pause'(){toggle(state.paused,state.process);render()},
    'proc-stop'(){
        const name=processRows[state.process][0]
        popup('结束进程',`<h2>${name}</h2>`,command('hide','取消')+command('proc-end','结束进程','',true))
    },
    'proc-end'(){
        state.ended.push(state.process)
        state.process=processRows.findIndex((_,i)=>!state.ended.includes(i))
        render()
    },
    resample(){state.sampleIndex+=5;render()}
})

addTool('packages','软件包管理器','box',[
    ['installed','已安装','ok'],['updates','更新','refresh'],['search','查找软件包','lens'],
    ['image','AppImage','box'],['launch','启动','play'],['presets','预设','gear'],
    ['dependencies','依赖关系','apps'],['properties','应用属性','card'],['shortcut','快捷方式','arrow'],['terminal','终端记录','window']
],packageView)
const packageData=[
    ['Brave','globe','1.84','AUR'],['Ghostty','window','1.2','extra'],['LocalSend','sharing','1.17','AUR'],
    ['Syncthing','refresh','2.0','extra'],['Krita','palette','5.2','extra'],['mpv','play','0.40','extra'],
    ['Inkscape','pen','1.4','extra'],['Audacity','music','3.7','extra']
]
const releases=['1.85','1.3']
function packageView(id) {
    const log=textAction('page:packages:terminal','终端记录','window')
    if(id==='terminal') return {body:`<pre class="terminal">${state.packageLog.map(escapeText).join('\n')||t('暂无记录')}</pre>`,
        actions:textAction('clear-log','清空','bin')}
    const app=packageData[state.packageIndex??0]
    if(id==='dependencies') return dependencyView(app)
    const fields=(...rows)=>studyFields('packages',id,...rows)
    const details={
        image:[['文件','~/Applications/Luna.AppImage'],['自动更新 AppImage',true],['添加到开始菜单',true]],
        launch:[['启动参数','--lang=zh-CN'],['工作目录','~/Applications'],['在终端中运行',false]],
        presets:[['预设',['默认','Wayland','X11']],['环境变量','LANG=zh_CN.UTF-8']],
        properties:[['名称',app[0]],['显示图标',true],['显示在应用程序中',true]],
        shortcut:[['命令',app[0].toLowerCase()],['快捷键','Super + B'],['在终端中运行',false]]
    }
    if(details[id]) {
        const specific=['properties','shortcut'].includes(id)
        const controls=specific?studyFields('packages',id+app[0],...details[id]):fields(...details[id])
        const nav=id==='image'?textAction('app-image',state.appImage?'移除':'安装','box'):
            textAction(specific?'page:packages:installed':'page:packages:image','返回','back')
        const related=specific?itemRow('page:packages:dependencies','apps','依赖关系'):''
        return {body:`<div class="reading">${icon(specific?app[1]:'box',44)}${specific?app[0]:'Luna.AppImage'}</div>`+controls+related,
            actions:nav+log}
    }
    const items=packageData.map(([name,img,version,repo],i)=>{
        const installed=state.installed.includes(i)
        const pending=installed&&releases[i]&&!state.updated.includes(i)
        if(id==='installed'&&!installed||id==='updates'&&!pending||!matches('pkg',name,repo)) return ''
        const v=state.updated.includes(i)?releases[i]:version
        const action=id==='updates'?'更新':installed?'移除':'安装'
        return `<div class="package">${itemRow('pkg-props:'+i,img,name,repo+' · '+v+(id==='updates'?' → '+releases[i]:''))}
            ${command('package:'+i,action)}</div>`
    }).join('')
    return {body:items||empty(id==='updates'?'已是最新版本':'没有匹配的项目'),head:search('pkg','查找软件包'),actions:log}
}
Object.assign(studyActions,{
    'pkg-props'(i){state.packageIndex=+i;state.dependency='';run('page:packages:properties')},
    package(index){
        const i=+index
        const upgrade=page('packages')==='updates'
        if(upgrade) state.updated.push(i)
        else toggle(state.installed,i)
        const status=upgrade?'updated':state.installed.includes(i)?'installed':'removed'
        state.packageLog.push('✓  '+packageData[i][0]+'   '+status)
        render()
        notify('已应用到预览')
    },
    'app-image'(){
        state.appImage=!state.appImage
        state.packageLog.push('✓  Luna.AppImage   '+(state.appImage?'installed':'removed'))
        render()
    },
    'clear-log'(){state.packageLog=[];render()}
})

addTool('security','ClamAV','shield',[
    ['protect','防护','shield'],['scan','扫描','lens'],['threats','威胁','lock'],['vt','VirusTotal','globe'],
    ['log','服务日志','sheet'],['folders','监控文件夹','folder'],['access','访问扫描','files'],
    ['engine','扫描引擎','gear'],['updates','更新设置','refresh'],['detection','检测','signal'],
    ['types','文件类型','documents'],['limits','限制','toolbox']
],securityView)
function securityView(id) {
    const controls={
        folders:[['文件夹','~/Downloads'],['包括子文件夹',true]],
        access:[['访问时扫描',true],['自动隔离',false]],
        engine:[['多线程扫描',true],['扫描压缩包',true]],
        updates:[['自动更新',true],['检查间隔',['每天','每周','手动']]],
        detection:[['检测可疑应用',true],['检测宏',true]],
        types:[['文档',true],['压缩包',true],['可执行文件',true]],
        limits:[['最大文件',100,10,500,10,'MB'],['递归深度',10,1,30,1,'']],
        vt:[['文件','~/Downloads/Azul.webp'],['自动查询',false]],
        scan:[['扫描范围',['下载','主目录','全盘扫描']],['包括子文件夹',true]],
        protect:[['实时防护',true]]
    }
    const protection=studyValue('security','protect','实时防护',true)
    let body=studyFields('security',id,...(controls[id]||[]))
    let actions=''
    if(id==='protect') {
        body=`<div class="reading">${icon('shield',48)}ClamAV<b>${t(protection?'防护已开启':'已暂停')}</b></div>`+body+
            itemRow('page:security:threats','lock','威胁','',String(state.threats.length))+
            itemRow('page:security:updates','refresh','更新设置',state.definitions?'10:24':'09:00')
        actions=command('page:security:scan','扫描','lens',true)
    }
    if(id==='scan') {
        body+=['detection','types','limits'].map(key=>{
            const [,title,img]=section('security',key)
            return itemRow('page:security:'+key,img,title)
        }).join('')
        if(state.scanCount) body+=detailRow('已扫描',state.scanCount)+detailRow('威胁',state.threats.length)
        actions=command('scan-run','开始扫描','play',true)
    }
    if(id==='threats') body=state.threats.map(name=>`<div class="package">${icon('shield',27)}${name}
        ${command('isolate','隔离')}</div>`).join('')||empty('未发现威胁')
    if(id==='vt') {
        if(state.vt) body+=detailRow('演示结果','0 / 72')
        actions=command('vt-check','查询','lens',true)
    }
    if(id==='updates') actions=command('definitions','检查更新','refresh')
    if(id==='log') body=state.log.map(key=>detailRow('10:24',key)).join('')||empty('暂无记录')
    return {body,actions}
}
function logSecurity(message) {
    state.log.unshift(message)
    render()
    notify(message)
}
Object.assign(studyActions,{
    'scan-run'(){
        const scope=studyValue('security','scan','扫描范围',0)
        state.scanCount=[32,1854,31275][scope]
        logSecurity('扫描完成')
    },
    isolate(){state.threats=[];logSecurity('已隔离')},
    definitions(){state.definitions=true;logSecurity('已是最新版本')},
    'vt-check'(){state.vt=true;render()}
})

const dependencies={
    Brave:['gtk3','nss'],Ghostty:['gtk4','libx11'],LocalSend:['gtk3','libayatana-appindicator'],
    Syncthing:['glibc'],Krita:['qt6-base','libpng'],mpv:['ffmpeg','libx11'],Inkscape:['gtk3','libpng'],
    Audacity:['ffmpeg','gtk3'],gtk3:['glibc','libx11'],gtk4:['glibc','libpng'],libpng:['glibc']
}
function dependencyView(app) {
    const name=state.dependency||app[0]
    const links=items=>items.map(key=>itemRow('dependency:'+key,'box',key)).join('')||empty('无')
    const parents=Object.keys(dependencies).filter(key=>dependencies[key].includes(name))
    const body=`<div class="reading">${icon('box',34)}${name}</div>
        <div class="relations">${groupBox('依赖项',links(dependencies[name]||[]))}${groupBox('依赖此包',links(parents))}</div>`
    const actions=textAction('dependency:','返回','back')+textAction('page:packages:installed','已安装','ok')
    return {body,actions}
}
studyActions.dependency=name=>{
    state.dependency=name
    render()
}
