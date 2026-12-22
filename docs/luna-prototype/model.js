const variants = {
    A: ['常用优先', '先给常用操作和最近内容。点开具体对象才出现工具，减少每次打开窗口时要读的字。', '银壳器物', '银灰机身配彩色附件，先看主体，再看用途。'],
    B: ['接续上次', '把最近打开或调整过的项目按时间排好。回来继续工作时，第一行就是上次停下的地方。', '彩签文件夹', '金色文件夹露出不同工具，像一排可抽取的档案。'],
    C: ['大图直达', '把最常去的地方做成位置固定的大图标。认出轮廓就能点，触屏和远距离使用都更轻松。', '水晶球', '蓝绿玻璃与圆形轮廓让入口在大尺寸下容易辨认。'],
    D: ['就地展开', '每行只留名称和当前值。点一下就地调整，收起后还能看到相邻项目，适合逐项处理。', '抽屉与书脊', '书脊和抽屉代表可展开的内容，前景物件标明类别。'],
    E: ['先看再开', '用一排缩略图切换主预览。先看内容、状态或延迟，再决定打开哪一个，减少试错。', '检视镜', '用放大镜和齿轮标出可检查、可调整的对象。'],
    F: ['即搜即用', '光标直接落在搜索框，输入几个字就能找到具体设置、文件或设备。方向键和回车完成操作。', '闪电与箭头', '斜向的金色闪电和绿色箭头提示快速执行。'],
    G: ['并排工作', '把经常连着做的两件事放在一起。左边保留参考，右边动手改，两个位置可以独立切换。', '成对器件', '大小相近的两个物件前后错开，表达并行工作。'],
    H: ['拇指操作', '把常用视图放到下沿。单手操作时，手指自然落在切换处，视线留给内容。', '百宝箱', '从箱子里露出的实物强调取用动作，宽底轮廓适合横排。'],
    I: ['贴边速用', '在屏幕边上开一扇小窗，只放高频动作。查地址、改开关或记一笔时，原来的工作仍在眼前。', '掌上工具', '细长机身、小卡片和图钉适合窄面板的紧凑排列。'],
    J: ['看图操作', '把选择放在桌面实景、照片和网络连线上。点到哪里就操作哪里，省去把名称和位置对上的过程。', '场景缩影', '用相片、屏幕和小型网络场景预告打开后的内容。']
}
const apps = {
    theme:'主题设置', files:'我的电脑', network:'网上邻居',
    proxy:'宽带连接', shelf:'随手栏', start:'开始菜单'
}
const names = iconLibrary.apps
const letters = iconLibrary.keys
const params = new URLSearchParams(location.search)
const validApp = names.includes(params.get('app')) ? params.get('app') : 'files'
const state = {
    variant: letters.includes(params.get('variant')) ? params.get('variant') : 'A',
    app:validApp, base:['shelf','start'].includes(validApp) ? 'files' : validApp,
    lang:['zh-TW','en'].includes(params.get('lang')) ? params.get('lang') : 'zh-CN',
    mode:['icons','compare'].includes(params.get('view')) ? params.get('view') : 'demo',
    pages:{}, first:{}, second:{theme:'snap', files:'pictures', network:'route', proxy:'activity', shelf:'tasks', start:'places'},
    selected:{theme:'desktop', files:'pictures', network:'studio', proxy:'tokyo', shelf:'notes', start:'theme'},
    query:{}, browse:'', fold:{}, segment:{}, recent:{}, maximized:false, minimized:false, closed:false,
    history:[], future:[], overlay:false, favorite:['documents','download','pictures','audio','video','desktop'],
    wallpaper:0, settings:{}, draft:{}, connected:true, node:'tokyo', measured:false, statusFilter:'all',
    clipboard:'', copied:[], starred:[1], notes:[null], note:0, tasks:[null,null,null], done:[2], files:[],
    pinned:false, starredOnly:false, showList:false, iconSize:48
}
const pictures = ['01-bliss','07-azul','06-autumn','05-follow','02-home','04-stonehenge','03-red-moon-desert']
const wallNames = ['极乐草原','碧海蓝天','秋日','追随','家园','巨石阵','红月沙漠']
function wall(i=state.wallpaper) {
    return `../../backgrounds/${pictures[i]}.webp`
}
function t(key) {
    const pair = words[key]
    if (!pair || state.lang==='zh-CN') return key
    return pair[state.lang==='en' ? 1 : 0] || pair[1] || key
}
function escapeText(s) {
    return String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
}
function btn(action,body,css='',title='',active=null,extra='') {
    const label = title ? ` title="${escapeText(t(title))}" aria-label="${escapeText(t(title))}"` : ''
    const selected = active===null ? '' : ` aria-pressed="${!!active}"`
    return `<button type="button" data-cmd="${escapeText(action)}" class="${css}"${label}${selected} ${extra}>${body}</button>`
}
function command(action,text,symbol='',primary=false,disabled=false) {
    return btn(action,(symbol?icon(symbol,17):'')+t(text),'cmd'+(primary?' primary':''),'',null,disabled?'disabled':'')
}
function quick(action,symbol,text,active=null) {
    return btn(action,icon(symbol,18),'small',text,active)
}
function groupBox(title,body) {
    return `<section class="field-group"><h3>${t(title)}</h3>${body}</section>`
}
function textAction(action,label,arrow=false) {
    return btn(action,t(label)+(arrow?'<i class="chevron"></i>':''),'text-action')
}
function backButton(action) {
    return btn(action,'<i class="chevron"></i>','back-button','返回')
}
function foot(content) {
    return content?`<div class="foot">${content}</div>`:''
}
function options(list,current) {
    return list.map(([id,text])=>`<option value="${id}" ${id==current?'selected':''}>${t(text)}</option>`).join('')
}
function search(scope,label) {
    return `<label class="search">${icon('lens',18)}<input type="search" data-find="${scope}" aria-label="${t(label)}" placeholder="${t(label)}" autocomplete="off" value="${escapeText(state.query[scope]||'')}"></label>`
}
function matches(scope,...keys) {
    const q = state.query[scope]?.trim().toLowerCase()
    return !q || keys.some(key=>String(t(key)).toLowerCase().includes(q))
}
function empty(message='没有匹配的项目') {
    return `<p class="empty">${t(message)}</p>`
}
function page(app) {
    return state.pages[app] || sections[app][0][0]
}
function section(app,id=page(app)) {
    return sections[app].find(item=>item[0]===id)
}
function chooser(app,current,other=false,items=sections[app]) {
    return `<select data-page="${app}" data-other="${+other}" aria-label="${t(other?'右侧页面':'选择页面')}">${options(items,current)}</select>`
}
const langChoices = [['zh-CN','简体中文'],['zh-TW','繁體中文'],['en','English']]
function languageSelect() {
    return `<select data-language aria-label="${t('显示语言')}">${options(langChoices,state.lang)}</select>`
}

// Destinations and quick actions are shared between all ten designs.
const browseLabels = {
    theme:'全部设置',files:'全部位置',network:'管理网络',proxy:'管理代理',shelf:'全部内容',start:'所有程序'
}
const searchLabels = {
    theme:'搜索设置',files:'搜索文件或位置',network:'搜索设备、IP 或用户',proxy:'搜索节点或设置',shelf:'搜索随手栏',start:'搜索应用程序'
}
const frequent = {
    theme:['desktop','widgets','sounds','snap','layout','input'],
    network:['studio','pixel','nas','laptop'],
    proxy:['tokyo','hk','osaka','sg','sea','de'],
    shelf:['notes','tasks','clipboard','temp'],
    start:['files','browser','terminal','network','proxy','theme']
}
const earlier = {
    theme:['snap','desktop','input','sounds','widgets'],
    files:['pictures-1','documents-1','download','pictures-2','audio-0'],
    network:['studio','pixel','nas','laptop'],
    proxy:['tokyo','hk','sg','osaka','sea'],
    shelf:['notes','clipboard','tasks','temp'],
    start:['browser','files','theme','terminal','shelf']
}
function entry(app,id) {
    if(app==='start'&&startTargets[id]) return [id,...startTargets[id].slice(0,2)]
    if(app==='files') {
        if(drives[id]) return driveItem(id)
        if(id.includes('-')) {
            const [folder,index]=id.split('-')
            return filesIn(folder)[index]
        }
    }
    if(app==='network'||app==='proxy') {
        const match=items(app).find(r=>r[0]===id)
        if(match) return match
    }
    return section(app,id)
}
function actionFor(app,id) {
    if(app==='files') return 'open:'+id
    if(app==='start'&&startTargets[id]) return startTargets[id][2]
    if(app==='network'&&peers.some(r=>r[0]===id)) return 'info:network:'+id
    if(app==='proxy'&&nodes.some(r=>r[0]===id)) return 'switch:'+id
    return 'page:'+app+':'+id
}
function historyItems(app) {
    return [...new Set([...(state.recent[app]||[]),...earlier[app]])].slice(0,5)
}
function remember(app,id) {
    state.recent[app]=[id,...historyItems(app).filter(key=>key!==id)].slice(0,5)
}
function shortcutsFor(app) {
    if(app==='files') return state.favorite.length?state.favorite.slice(0,6):Object.keys(drives)
    if(app==='start'&&state.variant==='D') return ['apps','places','appearance','setup','system']
    return frequent[app]
}
function titleLine(title,actions='',back='') {
    return `<div class="title-line">${back?backButton(back):''}<h2>${t(title)}</h2>${actions}</div>`
}
function browseLink(app) {
    return textAction('browse:'+app,browseLabels[app],true)
}
function searchButton(app) {
    return btn('find:'+app,'<i class="magnifier"></i>','search-button',searchLabels[app])
}
function toolsFor(app) {
    const forward=app==='files'&&state.future.length?quick('forward','next','前进'):''
    return forward+searchButton(app)+browseLink(app)
}
function subtext(app,item) {
    if(app==='network'&&item.length>4) return item[5]==='离线'?t('离线'):item[3]
    if(app==='proxy'&&item.length>4) return latency(item)
    if(app==='shelf') return escapeText(shelfSummary(item[0]))
    return t(item[3]||'')
}
function rowButton(app,item,action='',detail=true,trailing='') {
    const [id,label]=item
    const sub=detail?subtext(app,item):''
    return btn(action||actionFor(app,id),thumb(item,30)+
        `<b>${t(label)}</b>${sub?`<small>${sub}</small>`:''}${trailing}`,'record')
}
function rowList(app,ids,detail=true) {
    return ids.map(id=>rowButton(app,entry(app,id),'',detail)).join('')||empty()
}
function tiles(app,ids,size=58) {
    return `<div class="tiles">${ids.map(id=>{
        const item=entry(app,id)
        const detail=['network','proxy'].includes(app)?`<small>${subtext(app,item)}</small>`:''
        const active=app==='proxy'&&state.node===id
        return btn(actionFor(app,id),thumb(item,size)+`<span>${t(item[1])}</span>${detail}`,'tile','',active||null)
    }).join('')}</div>`
}
function recentView(app) {
    const times=['10:24','09:51','09:36','18:25','17:03']
    return `<div class="timeline">${historyItems(app).map((id,i)=>{
        const item=entry(app,id)
        const day=i===0?t('今天'):i===3?t('昨天'):''
        return `<div><small>${day}</small><time>${times[i]}</time>${rowButton(app,item)}</div>`
    }).join('')}</div>`
}
function fieldsOf(app,id) {
    if(app==='theme'&&id==='desktop') return ['桌面壁纸','显示语言','图标列数','使用大图标','启用动态壁纸','对齐到网格','自动排列','排序方式','行数']
    return (forms[app]?.[id]||[]).flatMap(group=>[group[0],...group.slice(1).map(f=>f[0])])
}
function findResults(app) {
    const scope='find-'+app
    let entries=sections[app]
    if(app==='files') entries=entries.slice(1).concat(Object.keys(folders).flatMap(filesIn))
    if(app==='network'&&state.connected) entries=peers.concat(entries)
    if(app==='proxy') entries=nodes.concat(entries)
    if(app==='start') entries=Object.keys(startTargets).map(id=>entry('start',id)).concat(startEntries('places'),entries)
    const rows=entries.filter(r=>matches(scope,r[0],r[1],...r.slice(3),...fieldsOf(app,r[0]),app==='shelf'?shelfSummary(r[0]):'',
        app==='network'&&r.length>4?'guest@example.org':''))
    return rows.map(r=>app==='start'&&r[3]?startItem(r):rowButton(app,r)).join('')||empty()
}
function finder(app,full=false) {
    const typed=state.query['find-'+app]?.trim()
    const header=`<div class="finder">${full?backButton('leave-browse'):''}${search('find-'+app,searchLabels[app])}</div>`
    if(typed) return header+`<div class="results">${findResults(app)}</div>`
    if(!full) return header+`<div class="subhead">${t('最近使用')}${browseLink(app)}</div>
        <div class="results">${rowList(app,historyItems(app).slice(0,4))}</div>`
    if(app==='theme') return header+themeGroups.map(([title,rows])=>`<div class="subhead">${t(title)}</div>
        <div class="directory results">${rows.map(r=>rowButton(app,r,'',false)).join('')}</div>`).join('')
    if(app==='files') {
        const places=sections.files.slice(1).map(([key])=>entry(app,key))
        const disks=Object.keys(drives).map(driveItem)
        const folders=places.filter(([key])=>!drives[key])
        const grid=fileGrid(folders,38)+`<div class="subhead">${t('设备和驱动器')}</div>`+fileGrid(disks,38)
        return header+`<div class="results">${state.showList?rowList(app,places.map(r=>r[0])):grid}</div>
            <div class="actions">${textAction('list',state.showList?'图标':'列表')}${textAction('connect-drive','连接网络驱动器')}</div>`
    }
    let extra=''
    if(app==='network') extra=networkToggle()+textAction('refresh','刷新')
    if(app==='proxy') extra=proxyMode()+textAction('latency','测延迟')
    return header+(extra?`<div class="actions">${extra}</div>`:'')+
        `<div class="results">${sections[app].map(r=>rowButton(app,r)).join('')}</div>`
}
