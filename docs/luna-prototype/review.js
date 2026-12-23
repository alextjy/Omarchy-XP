const review=motion?createReview():null

function createReview() {
    document.documentElement.classList.add('motion-review')
    const footer=document.querySelector('#variants')
    footer.classList.toggle('follow-review',refining)
    const sceneIds=scenes.map(([id])=>id)
    let scene=[...sceneIds,'all'].includes(params.get('scene'))?params.get('scene'):'tour'
    const rates=[1,.5,.25]
    if(rates.includes(Number(params.get('speed')))) motion.rate=Number(params.get('speed'))
    let snapshot=null
    let timer
    let playingAll=false
    let stepTitle=''
    let language
    const busy=()=>!!snapshot

    function controls() {
        const buttons=motionStyles.map(preset=>`<button type="button" data-motion="${preset.id}" title="${t(preset.note)}">
            <small>${preset.id}</small><b>${t(preset.name)}</b></button>`).join('')
        return `<nav class="motion-styles" aria-label="${t('动效方案')}">${buttons}</nav>
            <div class="replay-tools">
                <div class="motion-note"><span></span><small></small></div>
                <div class="replay-controls">
                    <select data-scene aria-label="${t('动画场景')}">${options([...scenes,['all','全部场景']],scene)}</select>
                    <select data-rate aria-label="${t('播放速度')}">${options(rates.map(rate=>[rate,rate+'×']),motion.rate)}</select>
                    <button class="play-one" type="button" data-play="one"></button>
                    <button type="button" data-play="all"></button>
                </div>
            </div>`
    }
    function update() {
        if(language!==state.lang) {
            footer.innerHTML=controls()
            language=state.lang
        }
        const preset=motion.style
        const current=footer.querySelector(`[data-motion="${preset.id}"]`)
        if(current.getAttribute('aria-pressed')!=='true') {
            for(const button of footer.querySelectorAll('[data-motion]')) {
                button.setAttribute('aria-pressed',String(button===current))
            }
            current.scrollIntoView({block:'nearest',inline:'nearest'})
        }
        footer.querySelector('.motion-note span').textContent=t(preset.note)
        const timings=[
            `${t('展开')} ${preset.open} ms`,
            springStudy?`${t('回弹')} ${preset.rebound} px`:`${t('收起')} ${preset.close} ms`
        ]
        if(refining) timings.push(`${t('最小化')} ${preset.minimize} ms`,`${t('还原')} ${preset.restore} ms`)
        else timings.push(`${t('局部')} ${preset.small} ms`)
        const timing=motion.reduced?t('减少动画'):timings.join('　')
        footer.querySelector('.motion-note small').textContent=stepTitle?`${t(stepTitle)}　·　${timing}`:timing
        const replay=footer.querySelector('[data-play=one]')
        const all=footer.querySelector('[data-play=all]')
        replay.innerHTML=busy()&&!playingAll?'■ '+t('停止'):'▶ '+t('播放')
        all.textContent=playingAll?'■ '+t('停止连播'):t(refining?'五套连播':'十套连播')
        footer.querySelector('[data-scene]').value=scene
        footer.querySelector('[data-rate]').value=motion.rate
    }
    function topControls() {
        return `<label class="reduce"><input type="checkbox" data-reduce ${motion.reduced?'checked':''}>${t('减少动画')}</label>
            ${quick('reset-demo','back','重置预览')}${languageSelect()}`
    }
    function locationParams() {
        const app=snapshot?.app||state.app
        return {motion:motion.style.id,scene,app,lang:state.lang,speed:motion.rate}
    }
    function cancel() {
        clearTimeout(timer)
        motion.settle()
        if(dialog.open) dialog.close()
        clearMessage(true)
    }
    function stop() {
        if(!busy()) return
        cancel()
        Object.assign(state,snapshot)
        snapshot=null
        stepTitle=''
        playingAll=false
        stage.inert=false
        dialog.inert=false
        render('',true)
    }
    // Timed playback uses a temporary desktop. Restore the reviewer's own files and drafts on exit.
    function play(all=false) {
        if(!busy()) snapshot=structuredClone(state)
        cancel()
        stage.inert=true
        dialog.inert=true
        playingAll=all
        const chosen=scene==='all'?scenes.slice(1):scenes.filter(([id])=>id===scene)
        let remaining=all?motionStyles.length:1
        let index=0
        function nextScene() {
            const [,title,app,steps]=chosen[index]
            const lang=state.lang
            Object.assign(state,structuredClone(initial),{app,base:app,lang,mode:'demo',variant:'B3A1'})
            stepTitle=title
            render('',true)
            function step(i) {
                if(i===steps.length) {
                    timer=setTimeout(()=>{
                        if(++index===chosen.length) {
                            index=0
                            if(--remaining===0) return stop()
                            cycle(1)
                        }
                        cancel()
                        nextScene()
                    },560/motion.rate)
                    return
                }
                const [delay,cmd]=steps[i]
                timer=setTimeout(()=>{
                    try {
                        sceneAction(cmd)
                        step(i+1)
                    } catch(error) {
                        stop()
                        throw error
                    }
                },delay/motion.rate)
            }
            step(0)
        }
        nextScene()
    }
    function cycle(by) {
        const i=motionStyles.indexOf(motion.style)
        motion.style=motionStyles[(i+by+motionStyles.length)%motionStyles.length]
    }
    function select(preset) {
        motion.style=preset
        play()
    }
    function toggle(all) {
        if(busy()&&all===playingAll) stop()
        else play(all)
    }
    function keyboard(event) {
        const key=event.key
        if(key==='Escape'&&busy()) {
            stop()
            return true
        }
        const menu=$('.fly-context:not([data-leaving])')
        if(!busy()&&menu) {
            if(key==='Escape') {
                dismissFlyout()
                fileTarget('.file-tile[aria-pressed=true]')?.focus({preventScroll:true})
                return true
            }
            if(['ArrowDown','ArrowUp'].includes(key)) {
                moveInList(event,Array.from(menu.querySelectorAll('.text-action')))
                return true
            }
            if(key==='Tab') dismissFlyout()
        }
        if(event.target.matches('input,select,textarea,[contenteditable]')||event.altKey||event.ctrlKey||event.metaKey) return false
        if(!busy()&&dialog.open) return false
        const index='1234567890'.indexOf(key)
        if(index>=0&&index<motionStyles.length) {
            if(!event.repeat) select(motionStyles[index])
            return true
        }
        if(['ArrowLeft','ArrowRight'].includes(key)&&!event.target.closest('.directory')) {
            event.preventDefault()
            cycle(key==='ArrowLeft'?-1:1)
            play()
            return true
        }
        if(key===' '&&event.target===document.body) {
            event.preventDefault()
            if(busy()) stop()
            else play()
            return true
        }
        return busy()
    }
    function setReduced(value) {
        motion.reduced=value
        clearMessage(true)
        const input=document.querySelector('[data-reduce]')
        if(input) input.checked=value
        update()
    }
    function init() {
        bindFlyouts()
        footer.addEventListener('click',event=>{
            const item=event.target.closest('[data-motion],[data-play]')
            if(!item) return
            if(item.dataset.motion) select(motionStyles.find(p=>p.id===item.dataset.motion))
            else toggle(item.dataset.play==='all')
        })
        footer.addEventListener('change',event=>{
            const el=event.target
            if(el.hasAttribute('data-scene')) scene=el.value
            else if(el.hasAttribute('data-rate')) motion.rate=Number(el.value)
            else return
            play(playingAll)
        })
        const header=$('#apps')
        header.addEventListener('change',event=>{
            if(event.target.hasAttribute('data-reduce')) setReduced(event.target.checked)
            if(event.target.hasAttribute('data-language')) stop()
        })
        header.addEventListener('click',event=>{
            if(busy()&&event.target.closest('[data-cmd]')) stop()
        })
        motion.preference.addEventListener('change',event=>setReduced(event.matches))
        document.addEventListener('visibilitychange',()=>{
            if(document.hidden) {
                stop()
                motion.settle()
                clearMessage(true)
            }
        })
    }
    return {update,topControls,locationParams,init,keyboard,busy}
}
