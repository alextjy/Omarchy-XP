// M04K–O move the live surface between two measured rectangles.
// Axis bias changes the order in which the edges travel, never the endpoints.
const zoomStyles=[
    {id:'M04K',name:'同步',open:245,close:185,small:125,minimize:195,restore:255,
        curve:'cubic-bezier(.22,.68,.24,1)',axis:0,
        note:'四边同步移动，保留 M04 的节奏，方便跟随整个窗口。'},
    {id:'M04L',name:'横展',open:255,close:200,small:125,minimize:205,restore:260,
        curve:'cubic-bezier(.24,.52,.24,1)',axis:.48,
        note:'蓝色标题栏先展宽，正文跟着展开，方便辨认窗口。'},
    {id:'M04M',name:'纵展',open:240,close:195,small:115,minimize:200,restore:250,
        curve:'cubic-bezier(.23,.58,.25,1)',axis:-.42,
        note:'先拉开高度，再铺满宽度，适合从任务栏向上打开长列表。'},
    {id:'M04N',name:'牵引',open:285,close:235,small:130,minimize:255,restore:300,
        curve:'cubic-bezier(.26,.44,.23,1)',axis:0,taper:.72,
        note:'远端先展开，靠近图标的一边跟上，收起时整扇窗口汇入按钮。'},
    {id:'M04O',name:'迅捷',open:185,close:150,small:90,minimize:160,restore:195,
        curve:'cubic-bezier(.18,.62,.26,1)',axis:-.09,taper:.24,
        note:'轻微错开两端的起步时间，缩短全程，适合频繁切换窗口。'}
]

function sourceBounds(node) {
    if(!node) return
    const glyph=node.querySelector('.icon,.thumbnail,.avatar')
    const rect=(glyph||node).getBoundingClientRect()
    if(rect.width&&rect.height) return rect
}

// Read the actual projected edges before interrupting a running animation.
// A new target (e.g. minimize during launch) can be on a different side of the screen.
function currentZoom(el,css) {
    const rect=el.getBoundingClientRect()
    const matrix=new DOMMatrix(css.transform)
    const width=parseFloat(css.width), height=parseFloat(css.height)
    const bottom=matrix.transformPoint(new DOMPoint(0,height))
    const shift=bottom.x/bottom.w-matrix.m41/matrix.m44
    return {
        top:{x:rect.left-Math.min(0,shift),y:rect.top,width:width*matrix.m11/matrix.m44},
        bottom:{x:rect.left+Math.max(0,shift),y:rect.bottom,width:width*matrix.m11/bottom.w}
    }
}

function zoomFrames(el,small,large,style,enter,previous) {
    const transform=getComputedStyle(el).transform
    const base=new DOMMatrix(transform==='none'?undefined:transform)
    const left=large.left-base.e, top=large.top-base.f
    const {width,height}=large
    if(wholeStudy) {
        // Fit a miniature at the measured source center. Every point shares
        // one scale and one time curve, including when direction reverses.
        const scale=Math.min(small.width/width,small.height/height)
        const pose=(x,y,factor)=>({
            transformOrigin:'0 0',
            transform:`translate3d(${x-left}px,${y-top}px,0) scale(${factor})`
        })
        const miniature=pose(small.left+(small.width-width*scale)/2,
            small.top+(small.height-height*scale)/2,scale)
        const full=pose(large.left,large.top,1)
        const last=previous&&pose(previous.top.x,previous.top.y,previous.top.width/width)
        return [last||(enter?miniature:full),enter?full:miniature]
    }
    const direction=enter?1:-1
    const up=small.top+small.height/2>large.top+height/2
    const taper=previous?0:(style.taper||0)*direction*(up?1:-1)
    const axis=previous?0:style.axis*direction
    const start=enter?small:large, end=enter?large:small
    const frames=[]
    function edge(side,p) {
        const from=previous?.[side]||{x:start.left,y:start[side],width:start.width}
        const shift=axis*p*(1-p)
        return {
            x:from.x+(end.left-from.x)*(p+shift),
            y:from.y+(end[side]-from.y)*(p-shift),
            width:from.width+(end.width-from.width)*(p+shift)
        }
    }
    // Keep viewport translation outside the projection. Interpolating a distant
    // translation inside a perspective matrix can pull the last few pixels past the target.
    const perspective=taper||previous&&previous.top.width!==previous.bottom.width
    const steps=perspective?64:axis?48:1
    for(let i=0;i<=steps;i++) {
        const t=i/steps
        const p=perspective?(enter?t*t:1-(1-t)**2):t
        const bend=taper*p*(1-p)
        const a=edge('top',p+bend), b=edge('bottom',p-bend)
        const sx=a.width/width, sy=(b.y-a.y)/height
        let transform=`translate3d(${a.x-left}px,${a.y-top}px,0) scale(${sx},${sy})`
        if(perspective) {
            const ratio=a.width/b.width
            const shear=(b.x-a.x)*ratio/(height*sx)
            transform+=` matrix3d(1,0,0,0,${shear},${ratio},0,${(ratio-1)/height},0,0,1,0,0,0,0,1)`
        }
        frames.push({transformOrigin:'0 0',transform,offset:p})
    }
    return frames
}
