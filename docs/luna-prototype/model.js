const variants = {
    B3A1:['柔光经典','图文按钮并排，保留 B3A 的双行明细与右侧大小列，方便核对文件。','珍珠白','圆润的白色外壳配上浅浅的倒角，保留草地屏幕和线圈本的实物轮廓。'],
    B3A2:['紧凑工具栏','收紧行距，工具栏只展开当前视图的名称，给并排浏览留出空间。','银蓝金属','用微斜视角露出机身侧面，以银色反光和蓝色暗边表现厚度。'],
    B3A3:['宽幅明细','用较大的缩略图和浅蓝选框引导视线，名称下方合并日期与大小。','水晶釉彩','以弧形反光和透亮的深色边缘表现厚度，让明亮色块像抛光的玻璃。']
}
const pageNotes = {
    tiles:{
        B3A1:'大图下方保留文件名、日期和大小，挑图时也能核对文件信息。',
        B3A2:'缩小图块间距，窄窗口里也能并排比较更多张图片。',
        B3A3:'加宽图块，选中时用浅蓝边框圈住图片和说明，方便按画面找文件。'
    },
    columns:{
        B3A1:'每级目录向右展开一栏，浅蓝底色标出经过的文件夹，便于切回上一级。',
        B3A2:'用深蓝栏头标明当前目录，紧凑行距让同级文件更容易一起看到。',
        B3A3:'加高栏头，让目录层级更清楚。选中文件时，右边一栏显示预览。'
    },
    split:{
        B3A1:'蓝色细框标出当前窗格，搜索和底栏操作都跟着它切换。',
        B3A2:'深蓝栏头标出当前窗格，压低行高后，四宫格里也能多看几行。',
        B3A3:'浅蓝渐变栏头与选框呼应，便于辨认底栏操作会作用在哪个窗格。'
    },
    theme:{
        B3A1:'设置名称靠左，控件靠右。细线帮助你从名称找到同一行的开关。',
        B3A2:'缩短设置行和分区间距，小窗口里也能一次核对更多选项。',
        B3A3:'浅蓝色标出左栏的当前分区，调整选项时随时能看出自己在哪一页。'
    },
    network:{
        B3A1:'设备名下方显示系统和延迟，IP 地址单独对齐，方便逐台核对。',
        B3A2:'缩短设备名与系统信息的间距，让更多设备同时可见。',
        B3A3:'浅蓝框把设备名和地址连在一起，点底部操作前可以再次确认设备。'
    },
    proxy:{
        B3A1:'城市名下方显示英文地名和线路编号，右侧单独对齐延迟。',
        B3A2:'缩短两行之间的距离，方便在同一屏比较更多线路的延迟。',
        B3A3:'浅蓝框标出当前线路，底部保留节点和延迟，往下滚动也能看见。'
    },
    start:{
        B3A1:'左侧逐级打开 Omarchy 菜单，右侧每个收藏都显示名称和路径。',
        B3A2:'缩短两行之间的距离，给收藏路径多留几行空间。',
        B3A3:'浅蓝色衬托收藏，用半透明图标区分入口，便于按图形定位。'
    },
    shelf:{
        B3A1:'米黄底色贯穿四栏，细线分隔内容。右上角图钉可将随手栏固定在屏幕上方。',
        B3A2:'紧凑栏头与浅色横线给笔记和待办留出空间，固定后仍能操作下方窗口。',
        B3A3:'把纸白色书写区嵌入米黄面板，四栏各自滚动，方便边看边记。'
    }
}
function designNote(key) {
    const app=state.app
    const settings=(app==='network'||app==='proxy')&&!collection(app,page(app))
    const context=app==='files'?state.browser.view:settings?'theme':app
    return t(pageNotes[context]?.[key]||variants[key][1])
}
const apps = {
    theme:'主题设置', files:'我的电脑', network:'网上邻居',
    proxy:'宽带连接', shelf:'随手栏', start:'开始菜单'
}
const names = iconLibrary.apps
const letters = iconLibrary.keys
const params = new URLSearchParams(location.search)
const motionDemo=params.has('motion')||(!params.has('variant')&&!params.has('view'))
const wholeStudy=motionDemo&&!params.has('motion')
const validApp = names.includes(params.get('app')) ? params.get('app') : 'files'
function newFilePane(folder,selected=[]) {
    return {folder,selected,query:'',anchor:selected[0]||'',history:[],future:[],sort:{}}
}
function filePane() {
    return state.browser.panes[state.browser.active]
}
const state = {
    variant: !motionDemo&&letters.includes(params.get('variant')) ? params.get('variant') : 'B3A1',
    app:validApp, base:['shelf','start'].includes(validApp) ? 'files' : validApp,
    lang:['zh-TW','en'].includes(params.get('lang')) ? params.get('lang') : 'zh-CN',
    mode:!motionDemo&&['icons','compare'].includes(params.get('view')) ? params.get('view') : 'demo',
    pages:{theme:'desktop',network:'devices',proxy:'groups',start:'root'},
    selected:{network:'studio'},
    browser:{view:'list',active:0,count:1,across:1,panes:[newFilePane('pictures',['pictures-6'])]},
    query:{}, maximized:false, minimized:false, closed:false,
    positions:{}, launchers:{}, minimizedScroll:[], fileNames:{}, trash:['documents-4'], stopped:[],
    overlay:false, favorite:['desktop','audio','documents','pictures','download'],
    wallpaper:0, settings:{}, draft:{}, connected:true, node:'tokyo', measured:false, statusFilter:'all',
    clipboard:'', copied:[], starred:[1], notes:[null], note:0, tasks:[null,null,null], done:[2], files:[],
    taskDraft:'', pinned:false, starredOnly:false, iconSize:64, iconGroup:'apps'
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
function textAction(action,label,symbol='') {
    return btn(action,(symbol?icon(symbol,18):'')+t(label),'text-action')
}
function foot(content) {
    return content?`<div class="foot">${content}</div>`:''
}
function options(list,current) {
    return list.map(([id,text])=>`<option value="${id}" ${id==current?'selected':''}>${t(text)}</option>`).join('')
}
function queryText(scope) {
    return scope==='find-files'?filePane().query:state.query[scope]||''
}
function search(scope,label) {
    return `<label class="search">${icon('lens',18)}<input type="search" data-find="${scope}" aria-label="${t(label)}" placeholder="${t(label)}" autocomplete="off" value="${escapeText(queryText(scope))}"></label>`
}
function matches(scope,...keys) {
    const q = queryText(scope).trim().toLowerCase()
    return !q || keys.some(key=>String(t(key)).toLowerCase().includes(q))
}
function empty(message='没有匹配的项目') {
    return `<p class="empty">${t(message)}</p>`
}
function page(app) {
    if(app==='files') return filePane().folder
    return state.pages[app] || sections[app][0][0]
}
function section(app,id=page(app)) {
    if(app==='files'&&subfolders[id]) return [id,subfolders[id][1],'folder']
    return sections[app].find(item=>item[0]===id)
}
const langChoices = [['zh-CN','简体中文'],['zh-TW','繁體中文'],['en','English']]
function languageSelect() {
    return `<select data-language aria-label="${t('显示语言')}">${options(langChoices,state.lang)}</select>`
}

const searchLabels = {
    theme:'搜索设置', files:'按名称筛选 (/)', network:'搜索设备或 IP', proxy:'搜索节点',
    shelf:'搜索随手栏', start:'搜索应用程序'
}
function fieldsOf(app,id) {
    if(app==='theme'&&id==='desktop') return ['桌面壁纸','显示语言','图标列数','启用动态壁纸','电池供电时',...desktopFields.map(f=>f[0])]
    return (forms[app]?.[id]||[]).flatMap(group=>[group[0],...group.slice(1).map(f=>f[0])])
}
function findSections(app) {
    const scope='find-'+app
    const rows=sections[app].map(([id,title,img])=>{
        const hit=fieldsOf(app,id).find(label=>matches(scope,label))
        if(!hit&&!matches(scope,title,id)) return ''
        const detail=hit&&hit!==title?`<small>${t(hit)}</small>`:''
        return btn('page:'+app+':'+id,icon(img,24)+t(title)+detail,'result')
    }).join('')
    return rows||empty()
}
