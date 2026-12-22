const variants = {
    A: ['左栏与底栏', '左边换分区，底部执行操作。反复切换时，鼠标总能回到熟悉的位置。', '银壳器物', '银灰机身配彩色附件，先看主体，再看用途。'],
    B: ['页签导航', '把同级页面排成页签，内容占满整窗。适合来回核对相邻设置。', '彩签文件夹', '金色文件夹露出不同工具，像一排可抽取的档案。'],
    C: ['图形目录', '先用大图标和摘要辨认入口，进入后只看当前任务。适合偶尔使用的功能。', '水晶球', '蓝绿玻璃与圆形轮廓让入口在大尺寸下容易辨认。'],
    D: ['就地展开', '点一行，在原位查看详情和操作。上下文留在眼前，方便逐项检查。', '抽屉与书脊', '书脊和抽屉代表可展开的内容，前景物件标明类别。'],
    E: ['对象与属性', '在列表中换对象，右边跟着换详情。视线固定在同一处，容易看出差别。', '检视镜', '用放大镜和齿轮标出可检查、可调整的对象。'],
    F: ['键盘直达', '输入关键词收窄结果，用上下键选择，回车打开。熟悉名称后可以跳过层级。', '闪电与箭头', '斜向的金色闪电和绿色箭头提示快速执行。'],
    G: ['双页对照', '两个窗格各自选页。对照设置、整理文件或一边记笔记一边列待办，省去来回切换。', '成对器件', '大小相近的两个物件前后错开，表达并行工作。'],
    H: ['底部导航', '把导航和动作放在内容下方，给上方留出整块阅读空间，触控时手指少遮挡。', '百宝箱', '从箱子里露出的实物强调取用动作，宽底轮廓适合横排。'],
    I: ['边缘面板', '常用开关和最近项目靠屏幕边缘展开，需要细调时再深入，给原来的工作留出空间。', '掌上工具', '细长机身、小卡片和图钉适合窄面板的紧凑排列。'],
    J: ['看图操作', '直接选桌面部位、文件缩略图或网络节点。把操作放在对象附近，减少从名称猜结果。', '场景缩影', '用相片、屏幕和小型网络场景预告打开后的内容。']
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
    pages:{}, second:{theme:'snap', files:'pictures', network:'route', proxy:'activity', shelf:'tasks', start:'places'},
    selected:{files:'pictures', network:'studio', proxy:'tokyo', start:'theme'},
    query:{}, expanded:{}, compact:false, maximized:false, minimized:false, closed:false,
    history:[], future:[], favorite:['documents','download','pictures','audio','video','desktop'],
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
function link(action,text,symbol='',active=null) {
    return btn(action,(symbol?icon(symbol):'')+`<span>${t(text)}</span>`,'link', '',active)
}
function heading(title,symbol='',tools='') {
    return `<div class="heading">${symbol?icon(symbol,32):''}<h2>${t(title)}</h2>${tools}</div>`
}
function groupBox(title,body) {
    return `<fieldset><legend>${t(title)}</legend>${body}</fieldset>`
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
function tabList(app,items,current,css='tabs',size=18,prefix='page') {
    return `<nav class="${css}">${items.map(([id,title,img])=>btn(prefix+':'+app+':'+id,
        (size?icon(img,size):'')+`<span>${t(title)}</span>`,'tab','',current===id)).join('')}</nav>`
}
function chooser(app,current,other=false,items=sections[app]) {
    return `<select data-page="${app}" data-other="${+other}" aria-label="${t(other?'右侧页面':'选择页面')}">${options(items,current)}</select>`
}
const returnButton = app=>command('home:'+app,'返回','back')
const langChoices = [['zh-CN','简体中文'],['zh-TW','繁體中文'],['en','English']]
function languageSelect() {
    return `<select data-language aria-label="${t('显示语言')}">${options(langChoices,state.lang)}</select>`
}
