// Generic presentation adapter. Every application declaration and action comes
// from the C++ facade. This module has no transport or network capability.
export const protocolVersion = 1;
export const eventKinds = Object.freeze({edit:1, select:2, toggle:3, activate:4,
    preset:5, submit:6, record:7, click:8, double_click:9, wheel:10,
    navigate:11, key:12, service:13, close:14, measure:15, scroll:16,
    pointer:17, text_hover:18, monitor_close:19, monitor_quarantine:20, press:21, monitor_wheel:22,
    key_edge:23, release_keys:24, key_heartbeat:25});
const arrowKeys=new Map([['ArrowLeft',5],['ArrowRight',6],['ArrowUp',7],['ArrowDown',8]]);
// Extra pointer phases for bitmap sweeps. The shared application owns
// click/drag disambiguation and double-click timing.
const sweepPhase={leave:3,press:4,release:5,cancel:6,reset:7};
const decimal = value => typeof value === 'string' && /^(0|[1-9][0-9]{0,19})$/.test(value);
const utf8 = new TextEncoder();
const documentExtent=16*1024*1024;
export function validText(value, limit, multiline = true) {
    return typeof value === 'string' && !value.includes('\0') &&
        utf8.encode(value).byteLength <= limit && (multiline || !/[\r\n]/.test(value));
}
function element(doc, tag, text) {
    const node = doc.createElement(tag);
    if (text !== undefined) node.textContent = text;
    return node;
}
function text(node,value) {if(node.textContent!==value)node.textContent=value;}
function place(node,rect,origin={x:0,y:0},limit=16384) {
    if(!rect)return;
    for(const key of ['x','y','w','h'])if(!Number.isFinite(rect[key])||Math.abs(rect[key])>limit)throw new RangeError('Invalid presentation rectangle');
    Object.assign(node.style,{position:'absolute',left:`${rect.x-origin.x}px`,top:`${rect.y-origin.y}px`,width:`${Math.max(0,rect.w)}px`,height:`${Math.max(0,rect.h)}px`});
}
function children(parent,nodes) {
    for(let i=0;i<nodes.length;i++)if(parent.children[i]!==nodes[i])parent.insertBefore(nodes[i],parent.children[i]??null);
    while(parent.children.length>nodes.length)parent.lastElementChild.remove();
}
export class Renderer {
    constructor(root, send, {platformService = null, resize = null} = {}) {
        if (!root?.ownerDocument || typeof send !== 'function') throw new TypeError('A root and local event callback are required');
        this.root=root; this.doc=root.ownerDocument; this.send=send;
        this.platformService=platformService; this.generation='0'; this.sequence=0n;
        this.views=new Map();this.tabViews=new Map();this.documentViews=new Map();this.painted=new WeakMap(); this.serviceState=null; this.lastSnapshot=null;
        this.held=new Set();this.arrows=new Set();this.keySession=false;this.keyTimer=null;this.openChoice=null;
        this.releaseAll=()=>{
            for(const view of [...this.held])view.releaseKey?.();
            this.releaseArrows();
        };
        this.onVisibility=()=>{if(this.doc.hidden)this.releaseAll();};
        this.doc.defaultView?.addEventListener?.('blur',this.releaseAll);
        this.doc.defaultView?.addEventListener?.('pagehide',this.releaseAll);
        this.doc.addEventListener?.('visibilitychange',this.onVisibility);
        this.measured=new Map();this.measurements=new Map();
        this.measurePass=0;
        this.onFonts=()=>{this.measured.clear();if(this.lastSnapshot)this.apply(this.lastSnapshot);};
        this.doc.fonts?.addEventListener?.('loadingdone',this.onFonts);
        this.tabs=element(this.doc,'nav'); this.tabs.setAttribute('aria-label','Application pages');
        this.background=element(this.doc,'main'); this.controls=element(this.doc,'section');
        this.scrollPage=element(this.doc,'section');this.scrollPage.className='dp-scroll-page';
        this.scrollContent=element(this.doc,'div');this.scrollContent.className='dp-scroll-content';
        this.scrollPage.append(this.scrollContent);this.scrollPage.tabIndex=0;
        this.document=element(this.doc,'section'); this.overlay=element(this.doc,'section');
        this.background.className='dp-stage';this.controls.className='dp-controls';this.document.className='dp-document';
        this.overlay.className='dp-overlay'; this.overlay.setAttribute('role','dialog');
        this.services=element(this.doc,'section'); this.services.setAttribute('role','dialog');
        this.services.className='dp-service'; this.status=element(this.doc,'p');
        this.monitorHost=element(this.doc,'section');this.monitorHost.className='dp-monitor-host';
        this.status.setAttribute('role','status'); this.status.className='dp-status';
        this.background.append(this.tabs,this.controls,this.document);
        root.classList.add('datapump'); root.replaceChildren(this.background,this.overlay,this.services,this.monitorHost,this.status);
        // Intercept active arrows before a focused child (such as a history
        // scrollbar) can also act on the same key.
        this.captureArrow=e=>{if(this.onArrowDown(e))e.stopPropagation();};
        this.onKey=e=>{
            if(e.isComposing||e.keyCode===229||!this.lastSnapshot?.layers.showOverlay)return;
            const names=['','Escape','Enter',' ','Tab','ArrowLeft','ArrowRight','ArrowUp','ArrowDown','Backspace','Delete'];
            const code=names.indexOf(e.key);
            if(code>0 && e.target===this.root) {e.preventDefault();this.event('key','0',{amount:code,ctrl:e.ctrlKey,shift:e.shiftKey,alt:e.altKey});}
            else if(e.key==='Escape') {e.preventDefault();this.event('key','0',{amount:1,ctrl:e.ctrlKey,shift:e.shiftKey,alt:e.altKey});}
        };
        this.onArrowUp=e=>{
            if(!this.arrows.delete(e.key))return;
            e.preventDefault();
            this.event('key_edge','0',{amount:arrowKeys.get(e.key),checked:false});
        };
        this.onWindowKey=e=>{if(e.target===this.doc.body||e.target===this.doc.documentElement||e.target===this.doc.defaultView)this.onArrowDown(e);};
        this.onChoicePointer=e=>{if(e.target?.tagName?.toLowerCase()==='select'){this.openChoice=e.target;this.releaseArrows();}};
        this.onChoiceEnd=e=>{if(e.target===this.openChoice)this.openChoice=null;};
        this.onFocusInput=e=>{if(this.editingTarget(e.target)||this.monitorHost.contains?.(e.target))this.releaseArrows();};
        root.addEventListener('keydown',this.captureArrow,true);
        root.addEventListener('keydown',this.onKey);
        root.addEventListener('keyup',this.onArrowUp);
        root.addEventListener('pointerdown',this.onChoicePointer);
        root.addEventListener('change',this.onChoiceEnd);
        root.addEventListener('focusout',this.onChoiceEnd);
        root.addEventListener('focusin',this.onFocusInput);
        this.doc.defaultView?.addEventListener?.('keydown',this.onWindowKey);
        this.doc.defaultView?.addEventListener?.('keyup',this.onArrowUp);
        const Resize=root.ownerDocument.defaultView?.ResizeObserver;
        if(Resize&&resize) {this.observer=new Resize(entries=>{
            const box=entries[0]?.contentRect;if(!box)return;
            const width=Math.max(240,Math.min(4096,Math.round(box.width))),height=Math.max(240,Math.min(4096,Math.round(box.height)));
            const key=`${width}:${height}`;if(key===this.viewport)return;this.viewport=key;resize(width,height);
        });this.observer.observe(root);}
    }
    editingTarget(target) {
        const tag=target?.tagName?.toLowerCase();
        return Boolean(target?.isContentEditable||(!target?.readOnly&&(tag==='textarea'||
            (tag==='input'&&!['button','checkbox','radio','range','file','submit','reset'].includes((target.type||'text').toLowerCase())))));
    }
    onArrowDown(e) {
        const code=arrowKeys.get(e.key),target=e.target;
        if(target?.tagName?.toLowerCase()==='select') {
            if(['Enter',' '].includes(e.key)||(e.altKey&&e.key==='ArrowDown')) {
                this.openChoice=target;this.releaseArrows();
            }
            else if(e.key==='Escape')this.openChoice=null;
        }
        if(!code||!this.lastSnapshot?.keyEdgesActive||!this.lastSnapshot?.layers.enableBackground||
           (target?.nodeType&&this.monitorHost.contains(target))||
           e.isComposing||e.keyCode===229||e.ctrlKey||e.shiftKey||e.altKey||e.metaKey||this.editingTarget(target))return false;
        if(target?.tagName?.toLowerCase()==='select') {
            let open=false;
            try {open=target.matches?.(':open')??false;}catch {open=this.openChoice===target;}
            if(open)return false;
        }
        e.preventDefault();
        if(e.repeat||this.arrows.has(e.key))return true;
        this.arrows.add(e.key);
        this.event('key_edge','0',{amount:code,checked:true});
        this.keySession=true;
        this.startHeartbeat();
        return true;
    }
    startHeartbeat() {
        if(this.keyTimer!==null)return;
        this.keyTimer=this.doc.defaultView?.setInterval?.(()=>this.event('key_heartbeat','0'),1000)??null;
    }
    stopHeartbeatIfIdle() {
        if(this.keySession||this.held.size)return;
        if(this.keyTimer!==null)this.doc.defaultView?.clearInterval?.(this.keyTimer);
        this.keyTimer=null;
    }
    releaseArrows() {
        this.arrows.clear();
        if(this.keySession) {
            this.keySession=false;
            this.event('release_keys','0');
        }
        this.stopHeartbeatIfIdle();
    }
    envelope(kind,target,extra={}) {
        if(!decimal(target)||this.generation==='0')throw new TypeError('A current presentation target is required');
        const sequence=String(++this.sequence);
        return {version:protocolVersion,generation:this.generation,sequence,target,kind:eventKinds[kind],...extra};
    }
    event(kind,target,extra={}) {
        const envelope=this.envelope(kind,target,extra);this.send(envelope);return envelope.sequence;
    }
    controlEvent(view,kind,target,extra={}) {
        if(this.views.get(target)!==view||!view.node.isConnected||!view.enabled)return '0';
        return this.event(kind,target,extra);
    }
    error(message) {this.status.textContent=String(message);}
    apply(snapshot) {
        if(typeof snapshot==='string') {
            if(snapshot.length>8*1024*1024)throw new RangeError('Presentation exceeds its bound');
            snapshot=JSON.parse(snapshot);
        }
        if(snapshot?.version!==protocolVersion||!decimal(snapshot.generation)||!decimal(snapshot.ack)||
           !Array.isArray(snapshot.controls)||!Array.isArray(snapshot.overlay)||!Array.isArray(snapshot.tabs)||!snapshot.layers)
            throw new TypeError('Unsupported presentation envelope');
        if(BigInt(snapshot.generation)<BigInt(this.generation))return false;
        if(snapshot.generation===this.generation&&decimal(snapshot.revision)&&decimal(this.lastSnapshot?.revision)&&
           BigInt(snapshot.revision)<BigInt(this.lastSnapshot.revision))return false;
        const changed=this.generation!==snapshot.generation;
        // A generation withdraws all outstanding edits, dialogs and callbacks.
        if(changed) {
            this.copySequence=null;
            this.releaseAll();this.cancelService();this.measured.clear();
            for(const view of this.views.values()){view.invalidate=true;view.firstCopyRow=null;}
        }
        else if(!snapshot.keyEdgesActive&&this.keySession)this.releaseArrows();
        this.generation=snapshot.generation;this.sequence=this.sequence>BigInt(snapshot.ack)?this.sequence:BigInt(snapshot.ack);
        this.lastSnapshot=snapshot;this.doc.title=String(snapshot.title);
        if(snapshot.layout) {
            this.background.style.width=`${snapshot.layout.width}px`;this.background.style.height=`${snapshot.layout.height}px`;
            this.overlay.style.width=`${snapshot.layout.width}px`;this.overlay.style.height=`${snapshot.layout.height}px`;
            place(this.document,snapshot.layout.page);
            const padding=snapshot.layout.documentPadding;
            if(padding)Object.assign(this.document.style,{padding:`${padding.top}px ${padding.side}px ${padding.bottom}px`});
        }
        const tabs=new Set();
        children(this.tabs,snapshot.tabs.map(tab=>{
            tabs.add(tab.id);let button=this.tabViews.get(tab.id);
            if(!button){button=element(this.doc,'button');button.type='button';this.tabViews.set(tab.id,button);
                button.addEventListener('click',()=>{if(button.isConnected&&this.tabViews.get(tab.id)===button)this.event('navigate',tab.id);});}
            text(button,tab.label);place(button,tab.frame);
            button.setAttribute('aria-current',tab.selected?'page':'false');button.disabled=!snapshot.layers.enableBackground;
            return button;
        }));
        for(const [id] of this.tabViews)if(!tabs.has(id))this.tabViews.delete(id);
        const used=new Set();
        const scrollPage=snapshot.layout?.scrollPage;
        if(scrollPage) {
            const viewport=snapshot.layout.page;
            if(!viewport)throw new TypeError('A scrolling page requires a viewport');
            place(this.scrollPage,viewport);
            if(this.scrollPageId!==scrollPage) {this.scrollPage.scrollTop=0;this.scrollPageId=scrollPage;}
            const ordinary=snapshot.controls.filter(c=>!c.persistent);
            const persistent=snapshot.controls.filter(c=>c.persistent);
            const nodes=ordinary.map(c=>this.renderControl(c,used,snapshot.layers.enableBackground,false,viewport));
            children(this.scrollContent,nodes);
            // Absolute controls do not contribute to the scrollable content height.
            const bottom=ordinary.reduce((end,c)=>Math.max(end,c.geometry?.frame?
                c.geometry.frame.y+c.geometry.frame.h-viewport.y+16:0),viewport.h);
            this.scrollContent.style.height=`${bottom}px`;
            const fixed=persistent.map(c=>this.renderControl(c,used,snapshot.layers.enableBackground));
            children(this.controls,[this.scrollPage,...fixed]);
        } else {
            this.scrollPageId=null;
            this.renderControls(this.controls,snapshot.controls,used,snapshot.layers.enableBackground);
        }
        const documents=new Set();
        this.measurements.clear();
        children(this.document,snapshot.document?[this.renderDocument(snapshot.document,used,snapshot.layers.enableBackground,0,'root',documents)]:[]);
        this.document.hidden=!snapshot.document;
        for(const [id] of this.documentViews)if(!documents.has(id))this.documentViews.delete(id);
        this.renderControls(this.overlay,snapshot.overlay,used,snapshot.layers.enableOverlay);
        for(const [id,view] of this.views)if(!used.has(id)){view.releaseKey?.();view.node.remove();this.views.delete(id);}
        this.background.hidden=!snapshot.layers.showBackground;
        this.background.inert=!snapshot.layers.enableBackground;
        this.overlay.hidden=!snapshot.layers.showOverlay;
        this.overlay.inert=!snapshot.layers.enableOverlay;
        this.renderService(snapshot.service);
        if(this.copySequence&&BigInt(snapshot.ack)>=BigInt(this.copySequence))this.copySequence=null;
        this.renderMonitor(snapshot.detachedMonitor);
        this.layoutLists();
        this.measureQueue=[...this.measurements];this.measureCursor=0;++this.measurePass;
        this.measureDocument();
    }
    layoutLists() {
        for(const view of this.views.values()) {
            const pending=view.listLayout;if(!pending||!view.input.isConnected)continue;
            const width=view.input.scrollWidth;if(width<=0)continue;
            // Reconciliation and layer visibility must precede DOM measurement.
            // Hidden lists retain pending work until a visible snapshot arrives.
            if(pending.measure)for(const row of view.rows.values())row.style.width=`${width}px`;
            let position=pending.follow?view.input.scrollHeight:pending.before;
            if(pending.reveal>=0) {
                const viewport=view.input.clientHeight;
                const maximum=Math.max(0,view.input.scrollHeight-viewport);
                const top=pending.reveal*pending.rowHeight;
                position=Math.min(position,maximum);
                if(top<position||pending.rowHeight>viewport)position=top;
                else if(top+pending.rowHeight>position+viewport)position=top+pending.rowHeight-viewport;
                position=Math.min(position,maximum);
            }
            view.recordsKey=pending.recordsKey;view.listLayout=null;
            view.listSelection=pending.selection;
            view.input.scrollTop=position;
        }
    }
    renderControls(parent,controls,used,enabled) {
        const nodes=controls.map(control=>this.renderControl(control,used,enabled));
        // Moving existing nodes preserves native composition, caret and scroll.
        children(parent,nodes);
    }
    renderControl(c,used,layerEnabled,inDocument=false,origin) {
        if(!decimal(c.id)||typeof c.kind!=='string')throw new TypeError('Invalid control declaration');
        used.add(c.id);
        let view=this.views.get(c.id);
        if(view&&(view.kind!==c.kind||view.history!==c.history||view.invalidate||
            (c.kind==='action'&&Boolean(view.momentary)!==Boolean(c.momentary))||
            view.styled!==Boolean(c.styledText&&c.readOnly))) {
            const input=view.kind===c.kind?view.input:null;
            const focused=input&&this.doc.activeElement===input;
            const selection=focused&&typeof input.selectionStart==='number'?
                [input.selectionStart,input.selectionEnd]:null;
            const restore=input?{focused,selection,scroll:input.scrollTop}:null;
            const listSelection=view.listSelection;
            view.releaseKey?.();view.node.remove();
            view=this.makeControl(c);this.views.set(c.id,view);
            if(c.kind==='list')view.listSelection=listSelection;
            if(restore)view.restore=restore;
        }
        if(!view){view=this.makeControl(c);this.views.set(c.id,view);}
        view.data=c;view.history=c.history;view.invalidate=false;
        view.node.className=`dp-control dp-${c.kind}${inDocument?' dp-document-control':''}${c.geometry?.border?' dp-bordered':''}`;
        view.node.style.fontSize=`${c.fontSize||13}px`;text(view.label,c.label);
        const help=c.help||'';
        if(view.node.title!==help)view.node.title=help;
        if(c.geometry) {
            const g=c.geometry,limit=inDocument?documentExtent:16384;place(view.node,g.frame,origin,limit);
            if(view.input&&c.kind!=='scrollbar')place(view.input,g.widget,g.frame,limit);
            if(view.value)place(view.value,g.widget,g.frame,limit);
            place(view.label,g.label,g.frame,limit);view.label.hidden=!g.hasLabel||c.kind==='label'||c.kind==='menu';
            if(c.kind==='toggle'){view.label.hidden=false;place(view.label,{...g.widget,x:g.widget.x+24,w:g.widget.w-24},g.frame,limit);}
            if(view.presets)place(view.presets,g.suggestions,g.frame,limit);
            if(view.caption){place(view.caption,g.caption,g.frame,limit);view.caption.hidden=!g.hasCaption;view.caption.className=g.captionOverlay?'dp-caption-overlay':'dp-caption';}
        } else if(inDocument) {
            view.node.style.position='relative';view.node.style.width='100%';view.node.style.height='100%';
        }
        const enabled=Boolean(c.enabled&&layerEnabled);
        if(!enabled)view.releaseKey?.();
        view.enabled=enabled;
        if(!enabled||!c.pannable)view.panGesture=null;
        if(view.input)view.input.disabled=!enabled;
        if(!enabled&&this.doc.activeElement===view.input)view.input.blur?.();
        if(c.kind==='text'&&view.styled) {
            this.renderStyledText(view,c);
        } else if(c.kind==='text') {
            view.input.readOnly=Boolean(c.readOnly);
            const pending=BigInt(view.pending||'0')>BigInt(this.lastSnapshot.ack);
            const overridden=!enabled&&Boolean(c.disabledText);
            const editing=this.doc.activeElement===view.input||this.doc.activeElement===view.presets;
            const transient=enabled&&!c.multiline&&!c.readOnly&&!editing&&!pending&&!view.composing&&Boolean(c.transientText);
            const shownText=overridden?c.disabledText:transient?c.transientText:c.text;
            // A disabled presentation is authoritative even while an earlier
            // edit is awaiting acknowledgment. Restore the base on withdrawal.
            // A readout has no local draft. A late editor/IME event must never
            // keep an old message underneath a new status or permission label.
            if(c.readOnly||overridden||view.presentationOverride||(!view.composing&&!pending)) {
                if(view.input.value!==shownText) {
                    const start=view.input.selectionStart,end=view.input.selectionEnd,scroll=view.input.scrollTop;
                    view.input.value=shownText;
                    if(this.doc.activeElement===view.input)view.input.setSelectionRange(Math.min(start,shownText.length),Math.min(end,shownText.length));
                    view.input.scrollTop=scroll;
                }
                if(c.appendOnlyText)view.editBase=view.input.value;
            }
            view.presentationOverride=overridden;
            view.transientShown=transient;
            if(c.cursorEnd!=='0'&&c.cursorEnd!==view.cursorEnd&&!view.composing) {
                view.input.setSelectionRange(view.input.value.length,view.input.value.length);view.cursorEnd=c.cursorEnd;
            }
            this.options(view.presets,c.options||[],'▾');view.presets.hidden=!c.options?.length;view.presets.disabled=!enabled;
        } else if(c.kind==='choice'||c.kind==='menu') {
            this.options(view.input,c.options||[],c.kind==='menu'?c.label:null);view.input.value=c.kind==='menu'?'':c.selected;
            view.input.style.color=c.foreground||'';
            if(c.kind==='choice'&&c.geometry&&!c.geometry.hasLabel&&c.label)view.input.setAttribute('aria-label',c.label);
        } else if(c.kind==='toggle')view.input.checked=Boolean(c.checked);
        else if(c.kind==='action')text(view.input,c.label);
        else if(c.kind==='label') {
            view.value.style.color=c.labelForeground||'';
            view.value.style.fontWeight=c.bold?'bold':'normal';
            text(view.value,c.displayText||c.text||c.label);
        }
        else if(c.kind==='bitmap') {
            view.input.setAttribute('aria-label',c.label||'Application plot');
            view.input.tabIndex=enabled&&this.lastSnapshot.keyEdgesActive?0:-1;
            this.paint(view.input,c.bitmap,c.wideBitmap===true);view.caption.textContent=c.caption||'';
        }
        else if(c.kind==='scrollbar') {
            this.updateScrollbar(view,c.scroll,enabled);
            const {maximum,page}=c.scroll;
            const widget=c.geometry?.widget;
            const horizontal=Boolean(c.horizontalScrollbar);
            view.horizontal=horizontal;
            view.input.className=horizontal?'dp-scroll-track dp-scroll-horizontal':'dp-scroll-track';
            view.input.setAttribute('aria-orientation',horizontal?'horizontal':'vertical');
            text(view.scrollEnd,horizontal?'▶':'▼');
            const length=widget?(horizontal?widget.w:widget.h):0;
            const thickness=widget?(horizontal?widget.h:widget.w):0;
            const arrowSize=c.click&&thickness>0&&length>=3*thickness?thickness:0;
            const trackLength=length-arrowSize;
            if(widget) {
                place(view.input,horizontal?{...widget,w:trackLength}:{...widget,h:trackLength},c.geometry.frame);
                place(view.scrollEnd,horizontal?{...widget,x:widget.x+trackLength,w:arrowSize}:
                    {...widget,y:widget.y+trackLength,h:arrowSize},c.geometry.frame);
            }
            view.scrollEnd.hidden=!arrowSize;
            view.scrollEnd.disabled=!enabled;
            this.paintScrollbarRange(view,maximum,page,trackLength,c.label,enabled);
        }
        else if(c.kind==='list') {
            if(view.input.isConnected&&view.input.scrollWidth>0) {
                const before=view.input.scrollTop;
                view.listScroll={before,follow:Boolean(c.followTail&&before+view.input.clientHeight>=view.input.scrollHeight-3)};
            }
            const saved=view.listScroll??{before:0,follow:Boolean(c.followTail)};
            const before=saved.before,follow=Boolean(c.followTail&&saved.follow);
            const records=c.records||[],rowHeight=c.rowHeight||28;
            const recordsKey=JSON.stringify([records,rowHeight,c.geometry?.widget?.w,c.geometry?.widget?.h]);
            const measure=recordsKey!==view.recordsKey,keep=new Set();
            const selection=c.revealSelection?c.selected:'';
            const reveal=selection&&selection!==view.listSelection?records.findIndex(record=>record.id===selection):-1;
            for(const record of records) {
                keep.add(record.id);let row=view.rows.get(record.id);
                if(!row){row=element(this.doc,'button');row.type='button';row.setAttribute('role','option');view.rows.set(record.id,row);
                    row.addEventListener('click',event=>{
                        const live=view.data.records.find(item=>item.id===record.id);
                        if(event.detail===1)view.firstCopyRow=view.data.copyOnActivate&&live?.enabled&&live.activatable?row:null;
                        if(live)this.controlEvent(view,view.data.activateOnSelect&&live.activatable?'record':'select',c.id,{value:live.id});
                    });
                    row.addEventListener('dblclick',event=>{
                        const current=view.data;
                        if(!current.copyOnActivate||current.activateOnSelect||view.firstCopyRow!==row)return;
                        view.firstCopyRow=null;
                        const live=current.records.find(item=>item.id===record.id);
                        if(view.rows.get(record.id)!==row||!live?.enabled||!live.activatable)return;
                        const sequence=this.controlEvent(view,'record',current.id,{value:live.id});
                        if(event.isTrusted&&sequence!=='0')this.copySequence=sequence;
                    });}
                if(view.firstCopyRow===row&&(!enabled||!record.enabled||!record.activatable))view.firstCopyRow=null;
                row.disabled=!enabled||!record.enabled;row.setAttribute('aria-selected',record.id===c.selected?'true':'false');
                row.style.height=`${rowHeight}px`;if(measure)row.style.width='100%';const cells=[];
                for(let index=0;index<record.cells.length;index++) {
                    const cell=record.cells[index];let node=row.children[index];if(!node)node=element(this.doc,'span');
                    text(node,cell.text);node.className=`dp-tone-${cell.tone}`;
                    node.style.fontWeight=cell.bold?'bold':'normal';node.style.fontSize=`${cell.fontSize||13}px`;
                    node.style.whiteSpace=cell.wrap?'pre-wrap':'';node.style.overflowWrap=cell.wrap?'anywhere':'';
                    if(Number.isFinite(cell.x))Object.assign(node.style,{position:'absolute',left:`${cell.x}px`,top:`${cell.y}px`,height:`${cell.h}px`,width:cell.w>0?`${cell.w}px`:`calc(100% - ${cell.x-cell.w}px)`,minWidth:cell.w>0||cell.wrap?'0':'max-content',marginRight:cell.w<0?`${-cell.w}px`:'0'});
                    cells.push(node);
                }
                children(row,cells);
            }
            for(const [id,row] of view.rows)if(!keep.has(id)){
                if(view.firstCopyRow===row)view.firstCopyRow=null;
                row.remove();view.rows.delete(id);
            }
            children(view.input,records.map(record=>view.rows.get(record.id)));
            // Intrinsic text widths include the shared trailing margin. The
            // final attached/visible pass gives every row one scrollable extent.
            view.listLayout=measure||reveal>=0?{recordsKey,follow,before,measure,reveal,rowHeight,selection}:null;
            if(!view.listLayout)view.listSelection=selection;
        }
        if(view.restore) {const state=view.restore,reveal=(view.listLayout?.reveal??-1)>=0;queueMicrotask(()=>{
            if(!view.node.isConnected)return;
            if(state.focused) {
                view.input.focus({preventScroll:true});
                if(state.selection) {
                    const length=view.input.value.length;
                    view.input.setSelectionRange(Math.min(state.selection[0],length),Math.min(state.selection[1],length));
                }
            }
            if(!reveal)view.input.scrollTop=state.scroll;
        });delete view.restore;}
        return view.node;
    }
    options(select,options,prompt=null) {
        const key=JSON.stringify([prompt,options]);if(select.optionKey===key)return;select.optionKey=key;
        const nodes=[];
        if(prompt!==null){const item=element(this.doc,'option',prompt);item.value='';item.style.color='CanvasText';nodes.push(item);}
        for(const option of options){const item=element(this.doc,'option',option.label);item.value=option.id;item.disabled=!option.enabled;item.style.color=option.foreground||(option.enabled?'CanvasText':'GrayText');nodes.push(item);}
        children(select,nodes);
    }
    updateTransient(view) {
        const c=view.data;
        if(this.views.get(c.id)!==view||!view.node.isConnected||!view.enabled||c.multiline||c.readOnly||view.composing)return;
        const editing=this.doc.activeElement===view.input||this.doc.activeElement===view.presets;
        if(editing) {
            if(view.transientShown) {view.input.value=c.text;view.transientShown=false;}
        } else if(BigInt(view.pending||'0')<=BigInt(this.lastSnapshot.ack)) {
            view.input.value=c.transientText||c.text;
            view.transientShown=Boolean(c.transientText);
        }
    }
    makeControl(c) {
        const view={kind:c.kind,data:c,node:element(this.doc,'div'),label:element(this.doc,'label'),pending:'0',composing:false,
            styled:Boolean(c.styledText&&c.readOnly)};
        view.node.append(view.label);view.label.htmlFor=`dp-${c.id}`;
        const input=(tag,type)=>{const item=element(this.doc,tag);if(type)item.type=type;item.id=`dp-${c.id}`;view.input=item;view.node.append(item);return item;};
        if(c.kind==='text'&&view.styled) {
            const readout=input('div');readout.className='dp-styled-text';readout.tabIndex=0;
            readout.setAttribute('role','textbox');readout.setAttribute('aria-readonly','true');
            readout.setAttribute('aria-multiline',String(Boolean(c.multiline)));
            readout.setAttribute('aria-label',c.label);
        } else if(c.kind==='text') {
            const edit=input(c.multiline?'textarea':'input',c.multiline?null:'text');edit.spellcheck=false;edit.autocomplete='off';
            const commit=()=>{
                const d=view.data;
                if(d.readOnly||view.composing||!view.enabled||this.views.get(d.id)!==view||!view.node.isConnected)return;
                if(!validText(edit.value,d.byteLimit,d.multiline)) {
                    this.error('Text exceeds this field’s input policy');edit.value=view.editBase??d.text;return;
                }
                const value={value:edit.value};
                if(d.appendOnlyText) {
                    value.amount=1+utf8.encode(view.editBase??'').byteLength;
                    view.editBase=edit.value;
                }
                view.pending=this.event('edit',d.id,value);
            };
            edit.addEventListener('compositionstart',()=>{if(!view.data.readOnly)view.composing=true;});
            edit.addEventListener('compositionend',()=>{view.composing=false;commit();});
            edit.addEventListener('input',event=>{if(!event.isComposing)commit();});
            edit.addEventListener('keydown',event=>{
                if(event.isComposing||view.composing||event.keyCode===229)return;
                const d=view.data;
                if(event.key==='Enter'&&!event.shiftKey&&(event.ctrlKey?d.submitCtrlEnter:d.submitEnter)) {
                    event.preventDefault();commit();this.controlEvent(view,'submit',d.id,{ctrl:event.ctrlKey,shift:event.shiftKey});
                }
            });
            view.presets=element(this.doc,'select');view.presets.className='dp-text-presets';
            view.presets.setAttribute('aria-label',c.label?c.label+' presets':'Text presets');view.node.append(view.presets);
            // Transient readouts never become edits. Restore the configured
            // value before either the editor or preset menu receives input.
            for(const widget of [edit,view.presets]) {
                widget.addEventListener('focus',()=>this.updateTransient(view));
                widget.addEventListener('blur',()=>queueMicrotask(()=>this.updateTransient(view)));
            }
            view.presets.addEventListener('pointerdown',()=>{
                if(view.transientShown) {edit.value=view.data.text;view.transientShown=false;}
            });
            view.presets.addEventListener('change',()=>{
                const value=view.presets.value;
                view.presets.value='';
                if(value)this.controlEvent(view,'preset',view.data.id,{value});
            });
        } else if(c.kind==='choice')input('select').addEventListener('change',()=>this.controlEvent(view,'select',view.data.id,{value:view.input.value}));
        else if(c.kind==='menu')input('select').addEventListener('change',()=>{
            const d=view.data,option=d.options.find(item=>item.id===view.input.value);
            if(this.views.get(d.id)===view&&view.node.isConnected&&d.enabled&&option?.enabled)this.event('activate',option.id);
            view.input.value='';
        });
        else if(c.kind==='toggle')input('input','checkbox').addEventListener('change',()=>this.controlEvent(view,'toggle',view.data.id,{checked:view.input.checked}));
        else if(c.kind==='action') {
            const button=input('button','button');view.momentary=Boolean(c.momentary);
            if(!view.momentary)button.addEventListener('click',()=>this.controlEvent(view,'activate',view.data.id));
            else {
                let source=null;
                const down=origin=>{
                    if(source!==null||!view.enabled||this.views.get(view.data.id)!==view||!view.node.isConnected)return false;
                    source=origin;this.held.add(view);this.startHeartbeat();
                    this.controlEvent(view,'press',view.data.id,{checked:true});return true;
                };
                view.releaseKey=()=>{
                    if(source===null)return;
                    source=null;this.held.delete(view);this.stopHeartbeatIfIdle();
                    // Release remains necessary even when this control was
                    // disabled or removed since the corresponding press.
                    this.event('press',view.data.id,{checked:false});
                };
                button.addEventListener('pointerdown',e=>{
                    if(e.button!==0||e.isPrimary===false)return;
                    if(down(e.pointerId)) {
                        e.preventDefault();button.focus?.();
                        try {button.setPointerCapture?.(e.pointerId);} catch {}
                    }
                });
                for(const type of ['pointerup','pointercancel','lostpointercapture'])
                    button.addEventListener(type,e=>{if(source===e.pointerId)view.releaseKey();});
                button.addEventListener('keydown',e=>{
                    if(e.key!==' '||e.isComposing)return;
                    e.preventDefault();if(!e.repeat)down('space');
                });
                button.addEventListener('keyup',e=>{if(e.key===' '){e.preventDefault();if(source==='space')view.releaseKey();}});
                button.addEventListener('blur',view.releaseKey);
            }
        }
        else if(c.kind==='label') {view.value=element(this.doc,'pre');view.node.append(view.value);}
        else if(c.kind==='list') {input('div').setAttribute('role','listbox');view.rows=new Map();}
        else if(c.kind==='scrollbar')this.makeScrollbar(view,input('div'));
        else if(c.kind==='bitmap') {
            const canvas=input('canvas');canvas.setAttribute('role','img');
            view.caption=element(this.doc,'p');view.node.append(view.caption);
            const sweep=(amount,event)=>{
                const d=view.data;
                if(!d.bitmapWheel||!d.pointerCoordinates||!decimal(d.pointerRevision))return false;
                const position=event&&this.bitmapPosition(view,event);
                if(!position&&(amount===sweepPhase.press||amount===sweepPhase.reset))return false;
                view.lastPointer=null;
                return this.controlEvent(view,'pointer',d.id,{amount,value:position||d.pointerRevision,checked:false})!=='0';
            };
            canvas.addEventListener('click',event=>{if(!view.data.pointerCoordinates&&view.data.click&&event.detail===1)this.controlEvent(view,'click',view.data.id);});
            canvas.addEventListener('pointerdown',event=>{
                if(view.data.secondaryPointer&&event.button===2) {
                    event.preventDefault();this.bitmapPointer(view,event,true,false,true);return;
                }
                // Return keyboard control to the practice surface after editing.
                if(view.enabled&&this.lastSnapshot?.keyEdgesActive&&(!('button' in event)||event.button===0))
                    canvas.focus({preventScroll:true});
                if(view.data.pointerCoordinates&&(!('button' in event)||event.button===0)) {
                    if(view.data.pannable) {
                        const frame=this.panFrame(view,event);
                        if(frame) {
                            view.lastPointer=null;
                            this.bitmapPointer(view,event,false,true);
                            view.panGesture={frame,x:event.clientX,y:event.clientY,
                                id:event.pointerId,dragging:false};
                            canvas.setPointerCapture?.(event.pointerId);
                        }
                        return;
                    }
                    if(view.data.bitmapWheel) {
                        if(view.sweepPointer!=null||event.isPrimary===false||!sweep(sweepPhase.press,event))return;
                        view.sweepPointer=event.pointerId??0;
                        canvas.setPointerCapture?.(event.pointerId);
                        return;
                    }
                    this.bitmapPointer(view,event,true);canvas.setPointerCapture?.(event.pointerId);
                }
            });
            canvas.addEventListener('contextmenu',event=>{if(view.data.secondaryPointer)event.preventDefault();});
            canvas.addEventListener('pointermove',event=>{
                if(view.data.pannable||view.panGesture) {
                    this.panMove(view,event);
                    return;
                }
                const dragging=Boolean(event.buttons&1);
                if(view.data.bitmapWheel&&dragging&&view.sweepPointer!==(event.pointerId??0))return;
                if(view.data.pointerCoordinates)this.bitmapPointer(view,event,dragging,dragging);
            });
            canvas.addEventListener('pointerenter',event=>{
                if(view.data.bitmapWheel&&view.data.pointerCoordinates&&!(event.buttons&1))
                    this.bitmapPointer(view,event,false);
            });
            canvas.addEventListener('pointerleave',()=>sweep(sweepPhase.leave));
            canvas.addEventListener('pointerup',event=>{
                if(view.sweepPointer===(event.pointerId??0)) {
                    view.sweepPointer=null;
                    sweep(sweepPhase.release,event);
                    return;
                }
                const gesture=view.panGesture;
                if(!gesture||gesture.id!==event.pointerId||('button' in event&&event.button!==0))return;
                this.panMove(view,event);
                if(view.panGesture===gesture&&!gesture.dragging&&view.data.pannable&&
                   this.panFrame(view,event)===gesture.frame) {
                    view.lastPointer=null;
                    this.bitmapPointer(view,{clientX:gesture.x,clientY:gesture.y},true);
                }
                view.panGesture=null;
            });
            for(const type of ['pointercancel','lostpointercapture'])
                canvas.addEventListener(type,event=>{
                    if(view.sweepPointer===(event.pointerId??0)) {
                        view.sweepPointer=null;
                        sweep(sweepPhase.cancel);
                    }
                    if(view.panGesture?.id===event.pointerId)view.panGesture=null;
                });
            canvas.addEventListener('dblclick',event=>{
                if(view.data.bitmapWheel) {
                    // The OS may recognize a slower double than the application's fallback.
                    if(event.button===0&&sweep(sweepPhase.reset,event))event.preventDefault();
                } else if(view.data.doubleClick)this.controlEvent(view,'double_click',view.data.id);
            });
            canvas.addEventListener('wheel',event=>{
                const ctrl=Boolean(event.ctrlKey),up=event.deltaY<0,d=view.data;
                const available=ctrl&&d.ctrlWheel?(up?d.ctrlWheel.up:d.ctrlWheel.down):d.wheel;
                if(!event.deltaY||!available)return;
                const step={amount:up?1:-1,ctrl};
                if(d.bitmapWheel) {
                    step.value=this.bitmapPosition(view,event);
                    if(!d.pointerCoordinates||!step.value)return;
                }
                if(this.controlEvent(view,'wheel',d.id,step)!=='0')event.preventDefault();
            },{passive:false});
        } else throw new TypeError('Unknown presentation primitive');
        return view;
    }
    renderStyledText(view,c) {
        const key=JSON.stringify([c.text,c.spans,c.textPalette,c.cursorEnd]);
        if(view.styledKey===key)return;
        const bytes=utf8.encode(c.text||''),decoder=new TextDecoder('utf-8',{fatal:true});
        const spans=c.spans||[],palette=c.textPalette||{};
        if(!Array.isArray(spans)||spans.length>65536)throw new RangeError('Invalid styled text ranges');
        const nodes=[];let at=0;
        const piece=(begin,end,span={})=>{
            if(begin===end)return;
            const node=element(this.doc,'span',decoder.decode(bytes.subarray(begin,end)));
            const tone=span.sos?'sos':span.transmitted?'transmitted':span.authenticated?'authenticated':'unsigned';
            node.className='dp-'+tone;
            node.style.color=palette[tone]||'';
            if(!span.sos&&span.authenticated) {
                node.style.textShadow=`-.4px 0 ${palette.outline}, .4px 0 ${palette.outline}, 0 -.4px ${palette.outline}, 0 .4px ${palette.outline}`;
            }
            if(span.sos||span.authenticated) {
                const hover=()=>{
                    if(node.isConnected&&view.styledKey===key)
                        this.controlEvent(view,'text_hover',view.data.id,{amount:begin,value:c.cursorEnd||'0'});
                };
                node.addEventListener('pointerenter',hover);node.addEventListener('focus',hover);
            }
            nodes.push(node);
        };
        for(const span of spans) {
            if(!Number.isSafeInteger(span.begin)||!Number.isSafeInteger(span.end)||span.begin<at||span.end<span.begin||span.end>bytes.length)
                throw new RangeError('Invalid styled text range');
            piece(at,span.begin);piece(span.begin,span.end,span);at=span.end;
        }
        piece(at,bytes.length);
        const scroll=view.input.scrollTop;
        const follow=scroll+view.input.clientHeight>=view.input.scrollHeight-3;
        children(view.input,nodes);view.input.style.backgroundColor=palette.background||'';
        view.input.scrollTop=follow?view.input.scrollHeight:scroll;
        view.styledKey=key;
    }
    panFrame(view,event) {
        const picture=view.data.bitmap,rect=view.input.getBoundingClientRect();
        if(!view.enabled||!view.data.pannable||!picture||!decimal(view.data.pointerRevision)||
           ![rect.left,rect.top,rect.width,rect.height,event.clientX,event.clientY].every(Number.isFinite)||
           rect.width<=0||rect.height<=0||event.clientX<rect.left||event.clientY<rect.top||
           event.clientX>=rect.left+rect.width||event.clientY>=rect.top+rect.height)return null;
        return [rect.left,rect.top,rect.width,rect.height,picture.width,picture.height].join(':');
    }
    panMove(view,event) {
        const gesture=view.panGesture;
        if(!gesture||gesture.id!==event.pointerId)return;
        if(this.panFrame(view,event)!==gesture.frame) {
            view.panGesture=null;
            return;
        }
        if(!gesture.dragging&&Math.hypot(event.clientX-gesture.x,event.clientY-gesture.y)<4)return;
        gesture.dragging=true;
        this.bitmapPointer(view,event,true,true);
    }
    bitmapPosition(view,event) {
        const c=view.data,picture=c.bitmap;
        if(!view.enabled||!picture||!decimal(c.pointerRevision))return;
        const rect=view.input.getBoundingClientRect();
        if(!Number.isFinite(rect.width)||!Number.isFinite(rect.height)||rect.width<=0||rect.height<=0)return;
        const x=Math.floor((event.clientX-rect.left)*picture.width/rect.width);
        const y=Math.floor((event.clientY-rect.top)*picture.height/rect.height);
        if(!Number.isFinite(x)||!Number.isFinite(y)||x<0||y<0||x>=picture.width||y>=picture.height)return;
        return `${c.pointerRevision} ${x} ${y} ${picture.width} ${picture.height}`;
    }
    bitmapPointer(view,event,click,dragging=false,right=false) {
        const c=view.data,value=this.bitmapPosition(view,event);
        if(!value)return;
        const signature=`${click}:${dragging}:${right}:${value}`;
        if(!right&&view.lastPointer===signature)return;
        view.lastPointer=signature;
        if(view.detached) {
            if(this.monitorState!==view.detached||!view.input.isConnected)return;
            this.event('pointer',c.id,{value,checked:click,amount:dragging?1:0});
        } else this.controlEvent(view,'pointer',c.id,{value,checked:click,amount:right?2:dragging?1:0});
    }
    closeMonitorView() {
        const old=this.monitorState;this.monitorState=null;
        if(old?.window&&!old.window.closed)old.window.close();
        this.monitorHost.replaceChildren();
    }
    renderMonitor(data) {
        if(!data) {this.closeMonitorView();return;}
        if(!decimal(data.id)||!decimal(data.pointerRevision))throw new TypeError('Invalid detached monitor');
        let state=this.monitorState;
        if(!state) {
            state={data,window:null};this.monitorState=state;
            const fallback=element(this.doc,'div');fallback.className='dp-detached-monitor';
            state.fallback=fallback;
            state.notice=element(this.doc,'p','Open the monitor in a separate window to keep it beside the modem.');
            state.open=element(this.doc,'button','Open separate window');state.open.type='button';
            state.open.addEventListener('click',()=>{if(this.monitorState===state)this.openMonitorWindow(state);});
            fallback.append(state.notice,state.open);
            state.view=this.makeMonitorView(this.doc,state);fallback.append(state.view.panel);
            this.monitorHost.replaceChildren(fallback);
            // Browsers may allow this while the command's user activation is
            // still current. The explicit button remains available otherwise.
            this.openMonitorWindow(state);
        } else if(state.data.openRequest!==data.openRequest) {
            state.data=data;
            if(state.window&&!state.window.closed)state.window.focus?.();
            else this.openMonitorWindow(state);
        }
        state.data=data;
        const view=state.view;
        view.data={...data,pointerCoordinates:true};view.enabled=true;
        text(view.heading,data.title);text(view.caption,data.caption||'');
        text(view.readoutLabel,data.readoutLabel||'');
        if(view.readout.value!==data.readout)view.readout.value=data.readout||'';
        text(view.quarantine,data.quarantineLabel);view.quarantine.disabled=!data.quarantineEnabled;
        this.updateMonitorScrollbar(view,data);
        this.paint(view.input,data.bitmap);
        if(state.window&&!state.window.closed)state.window.document.title=data.title;
    }
    makeMonitorView(doc,state) {
        const panel=element(doc,'section');panel.className='dp-monitor';
        Object.assign(panel.style,{display:'flex',flexDirection:'column',gap:'8px',padding:'12px',height:'100%',boxSizing:'border-box',background:'Canvas',color:'CanvasText',font:'13px system-ui,sans-serif'});
        const heading=element(doc,'h2'),canvas=element(doc,'canvas'),caption=element(doc,'p');
        const readoutLabel=element(doc,'label'),readout=element(doc,'input'),quarantine=element(doc,'button');
        readout.type='text';readout.readOnly=true;readoutLabel.append(readout);
        const close=element(doc,'button','Close monitor');close.type=quarantine.type='button';
        Object.assign(canvas.style,{width:'100%',minHeight:'200px',flex:'1 1 auto',imageRendering:'auto',touchAction:'none'});
        Object.assign(readout.style,{display:'block',width:'100%',boxSizing:'border-box'});
        const label=element(doc,'span');readoutLabel.insertBefore(label,readout);
        const plotRow=element(doc,'div'),track=element(doc,'div');
        Object.assign(plotRow.style,{display:'flex',flexDirection:'row',gap:'6px',flex:'1 1 auto',minHeight:'200px'});
        Object.assign(canvas.style,{width:'0',minWidth:'0',minHeight:'200px',flex:'1 1 0'});
        Object.assign(track.style,{position:'relative',width:'18px',flex:'0 0 18px'});
        plotRow.append(canvas,track);
        panel.append(heading,plotRow,caption,readoutLabel,quarantine,close);
        const view={panel,heading,input:canvas,caption,readoutLabel:label,readout,quarantine,enabled:true,detached:state,data:{}};
        const scrollbar={node:plotRow,input:track,enabled:true,detached:state,data:{},pending:'0',scrollPosition:0};
        view.scrollbar=scrollbar;
        this.makeScrollbar(scrollbar,track);
        // A separately opened monitor has its own document without the
        // application's stylesheet.
        Object.assign(track.style,{background:'color-mix(in srgb, CanvasText 8%, Canvas)',
            boxShadow:'inset 0 0 0 1px GrayText',touchAction:'none'});
        Object.assign(scrollbar.thumb.style,{position:'absolute',insetInline:'2px',
            background:'GrayText',borderRadius:'3px',cursor:'grab'});
        scrollbar.scrollEnd.hidden=true;
        canvas.addEventListener('pointerdown',event=>{
            if(!('button' in event)||event.button===0) {this.bitmapPointer(view,event,true);canvas.setPointerCapture?.(event.pointerId);}
        });
        canvas.addEventListener('pointermove',event=>this.bitmapPointer(view,event,Boolean(event.buttons&1),Boolean(event.buttons&1)));
        canvas.addEventListener('wheel',event=>{
            const up=event.deltaY<0;
            if(this.monitorState!==state||!event.deltaY||!state.data.wheel?.[up?'up':'down'])return;
            this.event('monitor_wheel',state.data.id,{amount:up?1:-1});event.preventDefault();
        },{passive:false});
        close.addEventListener('click',()=>{if(this.monitorState===state)this.event('monitor_close',state.data.id);});
        quarantine.addEventListener('click',()=>{if(this.monitorState===state&&state.data.quarantineEnabled)this.event('monitor_quarantine',state.data.id);});
        return view;
    }
    openMonitorWindow(state) {
        if(this.monitorState!==state||state.window&&!state.window.closed)return;
        let popup;
        try {popup=this.doc.defaultView?.open?.('','', 'popup,width=900,height=680');}catch {}
        if(!popup||popup.closed) {
            text(state.notice,'The browser blocked the monitor window. Select Open separate window, or use the monitor here.');
            return;
        }
        state.window=popup;
        const old=state.view;state.view=this.makeMonitorView(popup.document,state);
        popup.document.body.replaceChildren(state.view.panel);
        Object.assign(popup.document.body.style,{margin:'0',height:'100vh'});
        state.fallback.hidden=true;old.panel.remove();
        popup.addEventListener?.('pagehide',()=>{
            if(this.monitorState===state) {this.event('monitor_close',state.data.id);state.window=null;}
        });
        if(this.lastSnapshot?.detachedMonitor)this.renderMonitor(this.lastSnapshot.detachedMonitor);
    }
    paintScrollbar(view) {
        const {maximum}=view.data.scroll;
        const fraction=maximum>0?view.scrollPosition/maximum:0;
        const start=`${100*fraction*(1-view.thumbFraction)}%`,size=`${100*view.thumbFraction}%`;
        if(view.horizontal) {
            Object.assign(view.thumb.style,{top:'2px',bottom:'2px',left:start,width:size,height:'auto',right:'auto'});
        } else {
            Object.assign(view.thumb.style,{top:start,height:size,left:'',right:'',bottom:'',width:''});
        }
        view.input.setAttribute('aria-valuenow',String(view.scrollPosition));
    }
    updateScrollbar(view,range,enabled) {
        const {maximum,page,position}=range??{};
        if(![maximum,page,position].every(Number.isSafeInteger)||maximum<0||page<1||position<0||position>maximum)
            throw new RangeError('Invalid scrollbar range');
        if(!enabled||BigInt(view.pending)<=BigInt(this.lastSnapshot.ack))view.scrollPosition=position;
        view.scrollPosition=Math.min(view.scrollPosition,maximum);
    }
    paintScrollbarRange(view,maximum,page,height,label,enabled) {
        view.thumbFraction=Math.min(1,Math.max(page/(maximum+page),14/(height||1)));
        view.input.setAttribute('aria-label',label||'Scroll position');
        view.input.setAttribute('aria-valuemax',String(maximum));
        view.input.setAttribute('aria-disabled',String(!enabled||maximum===0));
        view.input.tabIndex=enabled&&maximum>0?0:-1;
        this.paintScrollbar(view);
    }
    updateMonitorScrollbar(view,data) {
        const scroll=view.scrollbar;
        if(!data.history) {
            scroll.enabled=false;scroll.input.tabIndex=-1;
            scroll.input.setAttribute('aria-disabled','true');scroll.thumb.style.height='100%';return;
        }
        scroll.enabled=true;
        scroll.data={id:data.id,scroll:data.history,click:false,wheelStep:data.wheelStep||1};
        this.updateScrollbar(scroll,data.history,true);
        // The detached track fills its flex row. Use the plotted height as a
        // conservative minimum-thumb estimate until the browser lays it out.
        const height=scroll.input.getBoundingClientRect().height||320;
        this.paintScrollbarRange(scroll,data.history.maximum,data.history.page,height,'Waterfall history',true);
    }
    makeScrollbar(view,track) {
        track.className='dp-scroll-track';
        track.setAttribute('role','slider');
        track.setAttribute('aria-orientation','vertical');
        track.setAttribute('aria-valuemin','0');
        const doc=track.ownerDocument;
        view.thumb=element(doc,'div');
        view.thumb.className='dp-scroll-thumb';
        track.append(view.thumb);
        view.scrollEnd=element(doc,'button','▼');
        view.scrollEnd.type='button';
        view.scrollEnd.className='dp-scroll-end';
        view.scrollEnd.setAttribute('aria-label','Follow newest observation');
        view.node.append(view.scrollEnd);
        const available=()=>view.enabled&&view.data.scroll.maximum>0;
        const showPosition=(pending,position)=>{
            if(pending==='0')return;
            view.pending=pending;
            view.scrollPosition=position;
            this.paintScrollbar(view);
        };
        const sendEvent=(kind,extra={})=>{
            if(view.detached) {
                if(this.monitorState!==view.detached||!view.input.isConnected||!view.enabled)return '0';
                return this.event(kind,view.data.id,extra);
            }
            return this.controlEvent(view,kind,view.data.id,extra);
        };
        const sendPosition=(value,dragging)=>{
            const position=Math.min(view.data.scroll.maximum,Math.max(0,value));
            showPosition(sendEvent('scroll',{amount:position,checked:dragging}),position);
        };
        view.scrollEnd.addEventListener('click',()=>{
            if(view.scrollEnd.hidden||!view.data.click)return;
            view.drag=null;
            showPosition(sendEvent('click'),view.data.scroll.maximum);
        });
        const pointerFraction=event=>{
            const {left,width,top,height}=track.getBoundingClientRect();
            return view.horizontal?(width>0?(event.clientX-left)/width:0):
                (height>0?(event.clientY-top)/height:0);
        };
        const dragPosition=fraction=>{
            const travel=1-view.thumbFraction;
            return travel>0?Math.round((fraction-view.drag.offset)/travel*view.data.scroll.maximum):view.scrollPosition;
        };
        track.addEventListener('pointerdown',event=>{
            if(!available()||view.drag||event.button!==0||event.isPrimary===false)return;
            event.preventDefault();
            track.focus({preventScroll:true});
            track.setPointerCapture(event.pointerId);
            const fraction=pointerFraction(event);
            const thumbStart=view.scrollPosition/view.data.scroll.maximum*(1-view.thumbFraction);
            const onThumb=fraction>=thumbStart&&fraction<=thumbStart+view.thumbFraction;
            view.drag={pointer:event.pointerId,offset:onThumb?fraction-thumbStart:view.thumbFraction/2};
            sendPosition(dragPosition(fraction),true);
        });
        track.addEventListener('pointermove',event=>{
            if(!view.drag||event.pointerId!==view.drag.pointer)return;
            const position=Math.min(view.data.scroll.maximum,Math.max(0,dragPosition(pointerFraction(event))));
            if(position!==view.scrollPosition)sendPosition(position,true);
        });
        const release=event=>{
            if(!view.drag||event.pointerId!==view.drag.pointer)return;
            view.drag=null;
            sendPosition(view.scrollPosition,false);
        };
        for(const type of ['pointerup','pointercancel','lostpointercapture'])track.addEventListener(type,release);
        track.addEventListener('wheel',event=>{
            const delta=view.horizontal?(event.deltaX||event.deltaY):event.deltaY;
            if(event.ctrlKey||!available()||view.drag||!delta)return;
            event.preventDefault();
            sendPosition(view.scrollPosition+Math.sign(delta)*(view.data.wheelStep||1),false);
        },{passive:false});
        track.addEventListener('keydown',event=>{
            if(!available()||view.drag)return;
            const {maximum,page}=view.data.scroll;
            const current=view.scrollPosition;
            const positions={ArrowUp:current-1,ArrowLeft:current-1,ArrowDown:current+1,ArrowRight:current+1,
                PageUp:current-page,PageDown:current+page,Home:0,End:maximum};
            if(!Object.hasOwn(positions,event.key))return;
            event.preventDefault();
            sendPosition(positions[event.key],false);
        });
    }
    paint(canvas,picture,wideBitmap=false) {
        if(!picture)return;
        const {width,height,rgb,rgbRuns}=picture,runs=rgbRuns!==undefined,data=runs?rgbRuns:rgb;
        const maxPixels=640*320,maxWidth=wideBitmap?1280:640;
        if(!Number.isInteger(width)||!Number.isInteger(height)||width<1||height<1||width>maxWidth||height>320||
            width*height>maxPixels||typeof data!=='string'||data.length>maxPixels*4||(runs&&rgb!==undefined))
            throw new RangeError('Invalid bounded bitmap');
        const previous=this.painted.get(canvas),revision=picture.revision??data;
        if(previous&&previous.revision===revision&&previous.width===width&&previous.height===height&&previous.sampling===picture.sampling)return;
        const raw=atob(data);
        if(runs?raw.length%4!==0:raw.length!==width*height*3)throw new RangeError('Bitmap byte count mismatch');
        const context=canvas.getContext('2d');if(!context)return;
        const image=context.createImageData(width,height);
        let dest=0;
        for(let source=0;source<raw.length;) {
            const count=runs?raw.charCodeAt(source++)+1:1;
            if(dest+count*4>image.data.length)throw new RangeError('Bitmap run exceeds bounds');
            const red=raw.charCodeAt(source++),green=raw.charCodeAt(source++),blue=raw.charCodeAt(source++);
            for(let i=0;i<count;++i){image.data[dest++]=red;image.data[dest++]=green;image.data[dest++]=blue;image.data[dest++]=255;}
        }
        if(dest!==image.data.length)throw new RangeError('Bitmap byte count mismatch');
        // Updating the picture need not erase the existing backing canvas.
        if(canvas.width!==width)canvas.width=width;
        if(canvas.height!==height)canvas.height=height;
        canvas.style.imageRendering=picture.sampling==='discrete'?'pixelated':'auto';
        context.putImageData(image,0,0);
        this.painted.set(canvas,{revision,width,height,sampling:picture.sampling});
    }
    renderDocument(node,used,enabled,depth=0,path='root',retained=new Set()) {
        if(depth>64)throw new RangeError('Document nesting limit exceeded');
        enabled=enabled&&node.enabled!==false;
        const tag=node.kind==='action'?'button':'div';
        const key=node.id?`action:${node.id}`:path;retained.add(key);
        let view=this.documentViews.get(key);
        if(!view||view.kind!==node.kind){view={kind:node.kind,node:element(this.doc,tag)};this.documentViews.set(key,view);
            if(['text','action','bitmap'].includes(node.kind)){view.content=element(this.doc,node.kind==='bitmap'?'canvas':'span');view.node.append(view.content);}
            if(node.kind==='action'){view.node.type='button';view.node.addEventListener('click',()=>{if(view.node.isConnected&&this.documentViews.get(key)===view&&!view.node.disabled)this.event('activate',view.data.id);});}}
        view.data=node;const result=view.node;result.className=`dp-document-${node.kind} dp-tone-${node.tone} dp-fill-${node.fill||0}`;
        Object.assign(result.style,{minWidth:'0',fontSize:`${Math.max(1,Math.round(node.fontSize??12))}px`,fontWeight:node.bold?'bold':'normal',
            padding:'0',margin:'0',border:'0',overflow:'hidden',outline:node.border?'1px solid GrayText':'none',outlineOffset:'-1px'});
        if(node.geometry) {
            place(result,node.geometry.frame,undefined,documentExtent);result.hidden=!node.geometry.allocated;
            // A relatively positioned root contributes its measured height to
            // scrolling. Descendants use only shared parent-relative rectangles.
            if(depth===0)result.style.position='relative';
            if(view.content)place(view.content,node.geometry.content,undefined,documentExtent);
        }
        if(node.kind==='action')result.disabled=!enabled||node.available===false;
        if(node.kind==='bitmap')this.paint(view.content,node.bitmap);
        else if(node.kind==='text'||node.kind==='action') {
            view.content.style.setProperty('--dp-document-ink',node.foreground||'');
            text(view.content,node.text||'');
            if(node.measure){if(!decimal(node.measure.id)||!Number.isInteger(node.measure.width)||node.measure.width<1||node.measure.width>4096)throw new RangeError('Invalid text measurement request');this.measurements.set(node.measure.id,node);}
        } else if(node.kind==='control')children(result,node.control?[this.renderControl(node.control,used,enabled,true)]:[]);
        else children(result,(node.children||[]).map((child,index)=>this.renderDocument(child,used,enabled,depth+1,`${path}:${index}`,retained)));
        return result;
    }
    measureDocument() {
        for(const id of this.measured.keys())if(!this.measurements.has(id))this.measured.delete(id);
        const values=[];let attempted=0;
        const clock=this.doc.defaultView?.performance;
        const now=clock?.now?.bind(clock),deadline=now?now()+4:Infinity;
        // Yield even on a slow glyph engine so audio forwarding and input can
        // run between batches. Always attempt one item to guarantee progress.
        while(this.measureCursor<this.measureQueue.length&&attempted<512&&(!attempted||!now||now()<deadline)) {
            const [id,node]=this.measureQueue[this.measureCursor++];
            if(this.measured.has(id))continue;
            ++attempted;
            if(!this.measureProbe){this.measureProbe=element(this.doc,'div');this.measureProbe.className='dp-document-measure';this.measureProbe.setAttribute('aria-hidden','true');this.root.append(this.measureProbe);}
            const probe=this.measureProbe;
            Object.assign(probe.style,{width:`${node.measure.width}px`,fontSize:`${Math.max(1,Math.round(node.fontSize??12))}px`,fontWeight:node.bold?'bold':'normal'});
            text(probe,node.text||'');
            const height=Math.ceil(probe.getBoundingClientRect?.().height||0);
            if(!Number.isFinite(height)||height<=0)continue; // Hidden host; retry when visible.
            if(height>16384)throw new RangeError('Wrapped text exceeds its measurement bound');
            this.measured.set(id,height);
            if(height!==node.measure.height)values.push(`${id} ${height}\n`);
        }
        if(values.length)this.event('measure','0',{value:values.join('')});
        if(this.measureCursor<this.measureQueue.length) {
            const pass=this.measurePass,environment=this.doc.defaultView;
            const schedule=environment?.requestAnimationFrame?.bind(environment)||environment?.setTimeout?.bind(environment);
            schedule?.(()=>{if(this.measurePass===pass)this.measureDocument();});
        }
    }
    cancelService() {
        this.serviceState?.abort.abort();this.serviceState=null;this.services.replaceChildren();this.services.hidden=true;
    }
    renderService(request) {
        if(!request){this.cancelService();return;}
        if(this.serviceState?.id===request.id)return;
        this.cancelService();const state={id:request.id,generation:this.generation,abort:new AbortController()};this.serviceState=state;
        this.services.hidden=false;this.services.append(element(this.doc,'h2',request.title));
        const current=()=>this.serviceState===state&&!state.abort.signal.aborted&&this.generation===state.generation;
        const finish=result=>{if(!current())return;
            if(!result?.handled)this.event('service',request.id,result);this.cancelService();};
        const cancel=element(this.doc,'button','Cancel');cancel.type='button';cancel.addEventListener('click',()=>finish({cancelled:true}));
        if(request.kind==='prompt') {
            const input=element(this.doc,'input');input.type='text';input.value=request.value;input.setAttribute('aria-label',request.title);
            const accept=element(this.doc,'button','Continue');accept.type='button';accept.addEventListener('click',()=>{if(validText(input.value,request.byteLimit,false))finish({value:input.value});else this.error('Input exceeds this request’s policy');});
            this.services.append(input,accept);
        } else {
            if(request.kind==='clipboard'){const text=element(this.doc,'textarea');text.value=request.value;text.readOnly=true;text.setAttribute('aria-label',request.title);this.services.append(text);}
            const action=element(this.doc,'button',request.kind==='clipboard'?'Copy':request.kind==='save_file'?'Choose destination':'Choose file');action.type='button';
            const perform=async()=>{
                // A queued click may outlive its dialog. Check permission
                // before handing any bytes to the platform, as well as on reply.
                if(!current()||action.disabled)return;
                action.disabled=true;
                try {
                    if(this.platformService) {
                        const result=await this.platformService(request,state.abort.signal,value=>this.envelope('service',request.id,{value}));
                        if(request.kind==='clipboard'&&result?.error&&!result.handled&&!result.cancelled)throw new Error(result.error);
                        finish(result);
                    }
                    else if(request.kind==='clipboard'&&this.doc.defaultView.navigator.clipboard){await this.doc.defaultView.navigator.clipboard.writeText(request.value);finish({value:''});}
                    else {action.disabled=false;this.error(request.kind==='clipboard'?'Select and copy the displayed text with your browser':'This host has not supplied the requested file service');}
                } catch(error){if(!state.abort.signal.aborted){action.disabled=false;this.error(error?.message||'The platform request was denied');}}
            };
            action.addEventListener('click',perform);this.services.append(action);
            // Only the exact response to a local double-click can attempt a
            // direct write. A denied write leaves selectable text and Copy.
            if(request.kind==='clipboard'&&this.copySequence&&request.copySequence===this.copySequence) {
                this.copySequence=null;
                void perform();
            }
        }
        this.services.append(cancel);
    }
    destroy() {
        ++this.measurePass;this.releaseAll();
        const win=this.doc.defaultView;
        win?.removeEventListener?.('blur',this.releaseAll);
        win?.removeEventListener?.('pagehide',this.releaseAll);
        win?.removeEventListener?.('keydown',this.onWindowKey);
        win?.removeEventListener?.('keyup',this.onArrowUp);
        this.doc.removeEventListener?.('visibilitychange',this.onVisibility);
        this.closeMonitorView();this.cancelService();this.observer?.disconnect();
        this.doc.fonts?.removeEventListener?.('loadingdone',this.onFonts);
        this.root.removeEventListener('keydown',this.captureArrow,true);
        this.root.removeEventListener('keydown',this.onKey);
        this.root.removeEventListener('keyup',this.onArrowUp);
        this.root.removeEventListener('pointerdown',this.onChoicePointer);
        this.root.removeEventListener('change',this.onChoiceEnd);
        this.root.removeEventListener('focusout',this.onChoiceEnd);
        this.root.removeEventListener('focusin',this.onFocusInput);
        this.root.replaceChildren();
        this.views.clear();this.tabViews.clear();this.documentViews.clear();this.measured.clear();
    }
}
