const variants = {
    B3A:['柔光明细','保留 B3 的双行和右对齐数值。细线分隔条目，浅蓝底标出选择，便于横向核对。','柔光器物','保留屏幕、调色板和线圈本的轮廓，用一道高光表现材质。'],
    B3B:['纸页索引','缩短双行之间的空隙，给小窗口多留几行。可按日期、大小或名称排序。','折纸色块','用折角、叠页和投影表示厚度，暖色纸面让文件和笔记更醒目。'],
    B3C:['浅蓝透光','加宽缩略图，选中行使用浅蓝边框。切换设备或照片时，视线跟着色块移动。','透明叠色','用半透明形状的交叠表现玻璃厚度，亮边只留在受光面。'],
    B3D:['清晰分组','左栏可折叠，右侧按日期、状态或地区分组。深蓝选中行便于在长列表中定位。','蓝墨描边','深蓝轮廓包住浅色物件，用琥珀色标出旋钮和接点，小图也清楚。'],
    B3E:['留白阅读','把大小与时间合在第二行，主要信息靠左对齐。靠行距区分条目，减少来回扫视。','双色切面','用大色块画出主体，深一档的颜色代表折面和背光。']
}
const pageNotes = {
    theme:{
        B3A:'设置名称靠左，控件靠右。细线帮助你从名称找到同一行的开关。',
        B3B:'缩短设置行和分区间距，小窗口里也能一次核对更多选项。',
        B3C:'浅蓝色标出左栏的当前分区，调整选项时随时能看出自己在哪一页。',
        B3D:'左栏可以折叠，右侧按功能分组。选项多时可以先找组名。',
        B3E:'常用项放在前面。需要时展开下一组，继续调整细节。'
    },
    network:{
        B3A:'设备名下方显示系统和延迟，IP 地址单独对齐，方便逐台核对。',
        B3B:'缩短设备名与系统信息的间距，让更多设备同时可见。',
        B3C:'浅蓝框把设备名和地址连在一起，点底部操作前可以再次确认设备。',
        B3D:'按本机、在线和离线分组，深蓝底突出即将操作的设备。',
        B3E:'加粗设备名，用行距分开设备。名称相近时可以直接看下一行的系统。'
    },
    proxy:{
        B3A:'城市名下方显示英文地名和线路编号，右侧单独对齐延迟。',
        B3B:'缩短两行之间的距离，方便在同一屏比较更多线路的延迟。',
        B3C:'浅蓝框标出当前线路，底部保留节点和延迟，往下滚动也能看见。',
        B3D:'按地区分组，先找到目的地，再比较同一区域的延迟。',
        B3E:'地名和编号共用左边线，用留白分开线路，便于连续阅读。'
    },
    start:{
        B3A:'左侧逐级打开 Omarchy 菜单，右侧每个收藏都显示名称和路径。',
        B3B:'缩短两行之间的距离，给收藏路径多留几行空间。',
        B3C:'浅蓝色衬托收藏，用半透明图标区分入口，便于按图形定位。',
        B3D:'用细线分开菜单分区，深蓝底提示当前打开的收藏目录。',
        B3E:'弱化分隔线，目录名和路径共用左边线，方便上下查找。'
    },
    shelf:{
        B3A:'四栏独立滚动。保留摘录来源，写笔记时也能核对剪贴板。',
        B3B:'浅色横线对齐笔记，紧凑的待办行给下方工作窗口留出空间。',
        B3C:'浅蓝栏头和较大的图标标出四个模块，方便在不同工具间移动视线。',
        B3D:'四栏用细线区分，当前编辑栏的标题同步高亮，方便键盘操作。',
        B3E:'保留四栏与摘录来源，减少行间分隔线，让长段文字更连贯。'
    }
}
function designNote(key) {
    const app=state.app
    const settings=(app==='network'||app==='proxy')&&!collection(app,page(app))
    return t(pageNotes[settings?'theme':app]?.[key]||variants[key][1])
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
    variant: letters.includes(params.get('variant')) ? params.get('variant') : 'B3A',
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
