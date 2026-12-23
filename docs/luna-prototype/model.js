const variants = {
    B1: ['标准明细', '保留 B 的窄栏和单行明细。文件操作固定在右下方，换选文件时列表保持原位。', '金色彩签', '金色文件夹配大幅工具图形，靠轮廓识别入口。'],
    B2: ['紧凑对齐', '缩短行距，文件可按名称、修改日期或大小排序。较小的窗口也能多看几行。', '短签索引', '小色签标记用途，横向夹口适合紧凑列表。'],
    B3: ['双行阅读', '把时间、系统和路径放在名称下方，放大缩略图。相似的项目更容易辨认。', '折角纸页', '折角纸页衬托前景图形，让图标在放大时仍有层次。'],
    B4: ['分组浏览', '文件按时间、设备按状态、节点按地区排列。先找到一组，再看其中几行。', '侧脊分册', '左侧彩色书脊标出类别，白色标签留给功能图形。'],
    B5: ['突出当前项', '保留名称与关键状态，用深蓝标出当前项。选中后，底栏补充详情和操作。', '蓝晶夹', '半透明蓝色夹面配亮色工具，与深蓝选中条呼应。']
}
const panelNotes = {
    start:{
        B1:'左侧进入 Omarchy 子菜单，右侧收藏随时可以打开。主题设置固定在右下角。',
        B2:'缩小图标和行高，九个分区能在较低的窗口里完整排开。',
        B3:'收藏名称下面显示路径，同名文件夹也能分清。',
        B4:'用两条细线隔开日常操作、软件管理和系统入口，保留原有顺序。',
        B5:'收藏中高亮「我的电脑」当前打开的位置，便于确认所在目录。'
    },
    shelf:{
        B1:'四栏各自滚动。边看剪贴板边写笔记，待办和临时文件也一直可见。',
        B2:'剪贴板只显示内容，缩短每一行，给下方的工作窗口多留空间。',
        B3:'增大正文与行距，保留剪贴板来源，方便对照长笔记和摘录。',
        B4:'浅蓝标题条分开四个模块，笔记加横线，方便逐行对照待办。',
        B5:'淡化分隔线和来源文字，突出正在编辑的内容与星标。'
    }
}
function designNote(key) {
    return t(panelNotes[state.app]?.[key]||variants[key][1])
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
    variant: letters.includes(params.get('variant')) ? params.get('variant') : 'B1',
    app:validApp, base:['shelf','start'].includes(validApp) ? 'files' : validApp,
    lang:['zh-TW','en'].includes(params.get('lang')) ? params.get('lang') : 'zh-CN',
    mode:['icons','compare'].includes(params.get('view')) ? params.get('view') : 'demo',
    pages:{theme:'desktop',files:'pictures',network:'devices',proxy:'groups',start:'root'},
    selected:{files:['pictures-6'],network:'studio'},
    query:{}, expanded:{}, maximized:false, minimized:false, closed:false,
    positions:{}, fileNames:{}, trash:['documents-4'], view:{}, sort:{}, anchor:'pictures-6', stopped:[],
    history:[], future:[], overlay:false, favorite:['desktop','audio','documents','pictures','download'],
    wallpaper:0, settings:{}, draft:{}, connected:true, node:'tokyo', measured:false, statusFilter:'all',
    clipboard:'', copied:[], starred:[1], notes:[null], note:0, tasks:[null,null,null], done:[2], files:[],
    taskDraft:'', pinned:false, starredOnly:false, iconSize:48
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
