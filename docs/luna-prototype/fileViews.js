// A view switch keeps the active folder. Split panes also keep their own histories.
const fileViews=[['list','列表'],['tiles','平铺'],['columns','分栏'],['split','分屏']]
const arrangements=[['side','左右分屏',2,2],['stack','上下分屏',2,1],['quad','四宫格分屏',4,2]]
const maxPanes=64
function setSplit(count,across) {
    const browser=state.browser
    const targets=['pictures','documents','download','audio','trips','coast','desktop','nas','projects','video','backup','home']
    const used=new Set(browser.panes.map(pane=>pane.folder))
    const available=targets.filter(id=>!used.has(id))
    while(browser.panes.length<count) browser.panes.push(newFilePane(available.shift()||'home'))
    if(browser.active>=count) {
        const active=filePane()
        browser.panes[browser.active]=browser.panes[0]
        browser.panes[0]=active
        browser.active=0
    }
    Object.assign(browser,{view:'split',count,across})
}
function visitFolder(id,record) {
    const pane=filePane()
    pane.query=''
    if(id===pane.folder) {
        pruneFileSelection(pane)
        return
    }
    if(record) {
        pane.future=[]
        pane.history.push(pane.folder)
    }
    Object.assign(pane,{folder:id,selected:[],anchor:''})
}
function viewGlyph(key) {
    return `<i class="view-glyph glyph-${key}" aria-hidden="true"></i>`
}
function splitPicker() {
    const {count,across,view}=state.browser
    const choices=arrangements.map(([key,label,n,width])=>btn(`split:${n}:${width}`,
        viewGlyph(key)+t(label),'split-choice',label,view==='split'&&count===n&&across===width))
    const panes=count>1?count:6
    const columns=count>1?across:3
    return `<div class="split-picker scroll" hidden>
        <div class="presets">${choices.join('')}</div>
        <form data-custom-split>
            <b>${t('自定义分屏')}</b>
            <label>${t('窗格数')} (2–${maxPanes})<input type="number" name="panes" min="2" max="${maxPanes}" required value="${panes}"></label>
            <label>${t('每行')}<input type="number" name="across" min="1" max="${panes}" required value="${columns}"></label>
            <button class="cmd primary">${t('应用')}</button>
        </form></div>`
}
function fileToolbar() {
    const pane=filePane()
    const folder=pane.folder
    const up=folder==='home'?'':quick('page:files:'+(subfolders[folder]?.[0]||'home'),'up','上一级')
    const title=t(section('files',folder)[1])
    const path=folderPath(folder)||title
    const tabs=fileViews.map(([key,label])=>{
        const split=key==='split'
        const title=split&&state.lang==='en'?'Split':t(label)
        const face=viewGlyph(key)+`<span>${title}</span>`+(split?'<i class="caret"></i>':'')
        return btn(split?'split-menu':'display:'+key,face,'view-tab',title,state.browser.view===key,
            split?'aria-expanded="false"':'')
    })
    const sort=`<label class="file-sort" title="${t('排序方式')}">${viewGlyph('sort')}
        <select data-sort aria-label="${t('排序方式')}">${options(orders,pane.sort[folder]||'')}</select></label>`
    return `<header class="pane-head file-tools">
        <div class="path-heading">${up}<h2 title="${path}">${title}</h2></div>
        <div class="display-modes" role="group" aria-label="${t('展示方式')}">${tabs.join('')}</div>
        ${sort}${search('find-files',folder==='home'?'搜索文件或位置':searchLabels.files)}
        </header>`
}
function columnBrowser(pane) {
    const path=folderChain(pane.folder)
    const columns=path.map((folder,i)=>{
        const current=folder===pane.folder
        const entries=current?filteredFiles(pane):filesIn(folder)
        const title=t(section('files',folder)[1])
        const rows=fileContents(entries,'column',pane,path[i+1])
        return `<section class="directory" data-folder="${folder}" aria-label="${title}">
            ${btn('page:files:'+folder,title,'directory-header',folderPath(folder)||title)}
            <div class="files-view column scroll">${rows}</div></section>`
    })
    if(pane.selected.length===1) {
        const item=fileItem(pane.selected[0])
        const name=escapeText(item[1])
        columns.push(`<aside class="file-inspect scroll">
            ${btn('open:'+item[0],thumb(item,72)+`<b>${name}</b>`,'inspect-open','预览')}
            <small>${modifiedLabel(item[0])} · ${item[3]}</small></aside>`)
    }
    return columns.join('')
}
function splitPane(pane,index) {
    const {folder}=pane
    const active=state.browser.active===index
    const label=t(section('files',folder)[1])
    const heading=icon(section('files',folder)[2],18)+`<span>${label}</span>`
    const up=folder==='home'?'':quick('page:files:'+(subfolders[folder]?.[0]||'home'),'up','上一级')
    return `<section data-pane="${index}" class="file-pane ${active?'active':''}" aria-label="${label}">
        <div class="pane-title">${btn('pane:'+index,heading,'activate-pane',folderPath(folder)||label,active)}${up}</div>
        <div class="files-view mini scroll" data-folder="${folder}">${fileContents(filteredFiles(pane),'mini',pane)}</div>
    </section>`
}
function splitBrowser() {
    const {count,across,panes}=state.browser
    const rows=[]
    for(let i=0;i<count;i+=across) {
        const row=panes.slice(i,Math.min(i+across,count)).map((pane,j)=>splitPane(pane,i+j))
        rows.push(`<div class="split-row">${row.join('')}</div>`)
    }
    return rows.join('')
}
function explorerBody() {
    const pane=filePane()
    const view=state.browser.view
    let body
    if(view==='columns') body=columnBrowser(pane)
    else if(view==='split') body=splitBrowser()
    else body=fileContents(filteredFiles(pane),view,pane)
    return `${fileToolbar()}<div class="content scroll browser-${view}" data-section="${pane.folder}">${body}</div>
        ${fileActions()}${splitPicker()}`
}
