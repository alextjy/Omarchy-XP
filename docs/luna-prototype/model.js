const variants = {
    A: ['常用位置', '左侧只展开常用分区。选中后，操作集中在窗口底边，浏览时能多看一行内容。', '银壳器物', '银灰机身配彩色附件，先看主体，再看用途。'],
    B: ['明细清单', '左栏收窄，右侧每项一行。名称、大小和状态纵向对齐，方便逐行核对。', '彩签文件夹', '金色文件夹露出不同工具，像一排可抽取的档案。'],
    C: ['大图点选', '左栏图标在上，文字在下。右侧放大图片和操作目标，方便看图辨认和触屏点选。', '水晶球', '蓝绿玻璃与圆形轮廓让入口在大尺寸下容易辨认。'],
    D: ['分组展开', '左栏按用途折叠分组，右侧把同类项目放在一起。处理多组设置时能记住当前位置。', '抽屉与书脊', '书脊和抽屉代表可展开的内容，前景物件标明类别。'],
    E: ['选中预览', '左侧提示分区内容，右侧放大当前对象。先看清图片、设备或线路，再决定下一步。', '检视镜', '用放大镜和齿轮标出可检查、可调整的对象。']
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
    pages:{theme:'desktop',files:'pictures',network:'devices',proxy:'groups',shelf:'notes',start:'apps'},
    selected:{files:['pictures-6'],network:'studio',proxy:'tokyo',start:'files'},
    query:{}, expanded:{}, maximized:false, minimized:false, closed:false,
    positions:{}, fileNames:{}, trash:['documents-4'], view:{}, anchor:'pictures-6', stopped:[],
    history:[], future:[], overlay:false, favorite:['documents','download','pictures','audio','video','desktop'],
    wallpaper:0, settings:{}, draft:{}, connected:true, node:'tokyo', measured:false, statusFilter:'all',
    clipboard:'', copied:[], starred:[1], notes:[null], note:0, tasks:[null,null,null], done:[2], files:[],
    pinned:false, starredOnly:false, iconSize:48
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
