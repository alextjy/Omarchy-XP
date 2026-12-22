function railGroup(title,items) {
    return `<section class="rail-group"><h3>${t(title)}</h3>${items}</section>`
}
function rail(app) {
    const current=page(app)
    if(app==='theme') {
        const results=themeGroups.map(([title,rows])=>{
            const list=rows.filter(r=>matches('theme',...r,...fieldsOf(r[0])))
            return list.length?railGroup(title,tabList(app,list,current,'links',21)):''
        }).join('')
        return `<aside class="rail">${search('theme','搜索设置')}${results||empty()}</aside>`
    }
    if(app==='files') return `<aside class="rail">
        ${railGroup('系统任务',link('app:theme','主题设置','theme')+link('app:network','网上邻居','network')+link('app:proxy','宽带连接','proxy'))}
        ${railGroup('其他位置',link('page:files:home','我的电脑','files',current==='home')+
            link('page:files:documents','文档','documents')+link('page:files:pictures','图片','pictures')+link('page:files:bin','回收站','bin'))}
        ${railGroup('详细信息',`<div class="rail-summary"><b>${t(section(app)[1])}</b><p>${current==='home'?'Omarchy XP':filesIn(current).map(x=>x[1]).slice(0,2).join(' · ')}</p></div>`)}
    </aside>`
    const net=app==='network'
    const split=net?5:4
    return `<aside class="rail">${railGroup(net?'网络任务':'Mihomo',tabList(app,sections[app].slice(0,split),current,'links',22))}
        ${railGroup(net?'账户与工具':'管理',tabList(app,sections[app].slice(split),current,'links',22))}
        ${railGroup(net?'本机':'使用中',`<div class="rail-summary">${net?'luna-pc<br>100.80.0.1':t(nodes.find(r=>r[0]===state.node)[1])+'<br>PROXY'}</div>`)}
    </aside>`
}
function fieldsOf(id) {
    return (forms.theme[id]||[]).flatMap(g=>[g[0],...g.slice(1).map(f=>f[0])])
}
function pageToolbar(app,id) {
    if(app==='files') return locationBar(id)
    if(collection(app,id)) return netFilter(app)
    return ''
}
function pageContent(app,id,view='') {
    if(app==='network' && id==='devices' && !state.connected)
        return `<div class="disconnected">${icon('network',58)}<h2>${t('已断开')}</h2>${command('connect','连接','play',true)}</div>`
    if(app==='proxy'&&id==='activity') return activity()
    if(!collection(app,id)) return settingsForm(app,id)
    const list=filterItems(app,id)
    if(view==='inline') return itemRows(app,list,view)
    if(view==='visual') return app==='files'?fileShow(id):topology(app,list)
    if(app==='files'&&!fileListMode()) {
        if(state.variant==='H' && id==='home' && !state.query.files) {
            const recent=filesIn('pictures').slice(0,4).map(r=>fileTile(r,78)).join('')
            return groupTitle('最近使用')+`<div class="recent">${recent}</div>`+fileGrid(id,list.filter(r=>drives[r[0]]))
        }
        return fileGrid(id,list,view)
    }
    return itemRows(app,list)
}
function pageActions(app,id) {
    if(app==='files') return fileActions(id)
    if(collection(app,id)) {
        if(app==='network'&&!state.connected) return ''
        return selectionTools(app,currentItem(app,filterItems(app,id)))
    }
    return formActions(app,id)
}
function foot(content) {
    return content?`<div class="foot">${content}</div>`:''
}
function pane(app,id,view='',title=true,footer=true) {
    const [,label,img]=section(app,id)
    const header=title&&!collection(app,id)?heading(label,img):''
    return `<section class="pane">${header}${pageToolbar(app,id)}
        <div class="paper scroll" data-scroll="${app}-${id}">${pageContent(app,id,view)}</div>
        ${footer?foot(pageActions(app,id)):''}</section>`
}
function netBand(app) {
    return ['network','proxy'].includes(app)?netHeader(app):''
}
function paneTabs(app,id,bottom=false) {
    if(app==='files') {
        const ids=bottom?['home',...state.favorite,'bin']:['home','documents','pictures','download']
        if(!ids.includes(id)) ids.push(id)
        return tabList(app,ids.map(key=>section(app,key)),id,bottom?'bottom-tabs':'tabs',bottom?26:19)
    }
    if(app==='theme') {
        const [,rows]=themeGroups.find(([,group])=>group.some(r=>r[0]===id))
        const categories=themeGroups.map(([title,group])=>[group[0][0],title,group[0][2]])
        return `<div class="theme-tabs">${tabList(app,categories,rows[0][0],bottom?'bottom-tabs':'tabs',bottom?26:19)}
            ${chooser(app,id,false,rows)}</div>`
    }
    return tabList(app,sections[app],id,bottom?'bottom-tabs':'tabs',bottom?26:17)
}
function catalog(app,list,compact=false,action='page') {
    return `<div class="catalog ${compact?'dense':''}">${list.map(([id,title,img,sub])=>
        btn(action+':'+app+':'+id,icon(img,compact?27:44)+`<span><b>${t(title)}</b>${sub?`<small>${t(sub)}</small>`:''}</span>`,'catalog-item')).join('')||empty()}</div>`
}
function directory(app) {
    if(state.pages[app]) return `<div class="toolbar">${returnButton(app)} ${chooser(app,page(app))}</div>`+pane(app,page(app))
    if(app==='files') return pane(app,'home','large',false)
    const groups=app==='theme'?themeGroups:[[apps[app],sections[app]]]
    let highlights=''
    if((app==='network'&&state.connected)||app==='proxy') {
        const rows=items(app).slice(0,4).map(r=>[r[0],r[1],r[2],app==='network'?r[5]:r[state.measured?6:5]+' ms'])
        highlights=groupTitle(app==='network'?'网络设备':'代理组')+catalog(app,rows,true,'info')
    }
    return netBand(app)+`<section class="directory scroll">${highlights}${groups.map(([label,list])=>
        groupTitle(label)+catalog(app,list)).join('')}</section>`
}
function inlineLayout(app,id) {
    const isList=collection(app,id)
    if(app!=='theme'&&isList) return netBand(app)+(app==='files'?'':paneTabs(app,id))+pageToolbar(app,id)+
        `<section class="scroll inline-list">${pageContent(app,id,'inline')}</section>`
    const rows=sections[app].map(([key,label,img,desc])=>{
        const open=key===id&&!state.expanded[app]
        const body=open?`<div class="expand-body">${pageContent(app,key)}${foot(pageActions(app,key))}</div>`:''
        return btn('expand:'+app+':'+key,icon(img,24)+`<b>${t(label)}</b><small>${t(desc||'')}</small><i>${open?'−':'+'}</i>`,'expand', '',open)+body
    })
    return `<section class="scroll accordion">${rows.join('')}</section>`
}
function inspectorLayout(app,id) {
    if(!collection(app,id)||(app==='network'&&!state.connected)) {
        const list=sections[app].filter(r=>matches('inspect',...r,...fieldsOf(r[0])))
        return `<div class="split inspect"><aside>${search('inspect','筛选')}
            <div class="scroll">${tabList(app,list,id,'links',24)}${list.length?'':empty()}</div></aside>
            ${pane(app,id)}</div>`
    }
    const rows=filterItems(app,id)
    return netBand(app)+(app==='files'?'':paneTabs(app,id))+pageToolbar(app,id)+`<div class="split inspect">
        <div class="scroll">${itemRows(app,rows,'compact')}</div>
        <div class="scroll">${objectDetails(app,currentItem(app,rows))}</div></div>`
}
function searchLayout(app,id) {
    const scope='find-'+app
    let records=[]
    if(app==='files') {
        const all=state.query[scope]?Object.keys(folders).flatMap(filesIn):[]
        records=places().concat(all).map(r=>['open:'+r[0],r])
    } else {
        if((app==='network'&&state.connected)||app==='proxy') records=items(app).map(r=>['info:'+app+':'+r[0],r])
        records.push(...sections[app].map(r=>['page:'+app+':'+r[0],r]))
    }
    const results=records.filter(([,r])=>matches(scope,...r,...fieldsOf(r[0])))
    const input=search(scope,app==='theme'?'搜索设置':'搜索')
    const content=results.map(([action,[key,label,img,sub]],i)=>
        btn(action,icon(img,25)+`<b>${t(label)}</b><small>${t(sub||'')}</small><kbd>↵</kbd>`,'result','',i===0)).join('')
    if(state.pages[app]&&!state.query[scope]) return netBand(app)+`<div class="toolbar">${returnButton(app)}${input}</div>`+pane(app,id)
    return `<div class="finder">${input}</div><section class="scroll results">${content||empty()}</section>`
}
function twoPanes(app,id) {
    const pair=(current,other)=>`<div class="paired"><div class="toolbar">${icon(section(app,current)[2],23)}${chooser(app,current,other)}</div>
        <div class="scroll paper">${pageContent(app,current)}</div>${foot(pageActions(app,current))}</div>`
    return netBand(app)+`<div class="split twins">${pair(id,false)}${pair(state.second[app],true)}</div>`
}
function edgeLayout(app,id) {
    if(state.pages[app]) return netBand(app)+`<div class="toolbar">${returnButton(app)}${chooser(app,id)}</div>`+pane(app,id,'',false)
    let quickPanel=''
    if(app==='theme') {
        quickPanel=wallpaperStrip()+field('theme','desktop',['显示桌面图标',true])+field('theme','sounds',['启用系统音效',true])+
            field('theme','snap',['启用边缘吸附',true])+field('theme','layout',['窗口间距',8,0,32,1,'px'])
    } else if(app==='files') {
        quickPanel=groupTitle('最近使用')+filesIn('pictures').slice(0,2).map(r=>fileTile(r,40)).join('')
    } else if(app==='network'&&!state.connected) {
        quickPanel=netHeader(app)
    } else {
        quickPanel=netHeader(app)+itemRows(app,items(app).slice(0,3),'compact')+
            `<div class="actions">${selectionTools(app,currentItem(app,items(app)))}</div>`
    }
    return `<section class="scroll edge-body">${quickPanel}${groupTitle(apps[app])}${tabList(app,sections[app],'','links',22)}</section>`
}
function visualLayout(app,id) {
    if(app==='theme'&&!state.pages[app]) return `<section class="scroll visual-settings">${miniDesktop(true)}${wallpaperStrip()}
        ${catalog('theme',[section('theme','widgets'),section('theme','edge'),section('theme','input')],true)}</section>
        ${foot(chooser(app,id)+command('page:theme:desktop','全部设置','theme'))}`
    if(!collection(app,id)) return `<div class="toolbar">${returnButton(app)}${chooser(app,id)}</div>`+pane(app,id)
    return (app==='files'?'':netBand(app)+paneTabs(app,id))+pane(app,id,'visual')
}
function layout(app) {
    const id=page(app)
    switch(state.variant) {
        case 'A': return netBand(app)+`<div class="split classic">${rail(app)}${pane(app,id,'',true,false)}</div>`+
            foot(pageActions(app,id)+command('close','关闭'))
        case 'B': return netBand(app)+paneTabs(app,id)+pane(app,id)
        case 'C': return directory(app)
        case 'D': return inlineLayout(app,id)
        case 'E': return inspectorLayout(app,id)
        case 'F': return searchLayout(app,id)
        case 'G': return twoPanes(app,id)
        case 'H': return netBand(app)+pane(app,id,app==='files'?'large':'',false)+paneTabs(app,id,true)
        case 'I': return edgeLayout(app,id)
        case 'J': return visualLayout(app,id)
    }
}
