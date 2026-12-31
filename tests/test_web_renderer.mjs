import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import vm from 'node:vm';
import {Renderer,validText,eventKinds} from '../web/renderer.mjs';
import {encodeEvent,encodeViewport,encodeAudio,FrameDecoder,decodeFrame,maxFrame} from '../web/protocol.mjs';
class Node {
    constructor(doc,tag){this.ownerDocument=doc;this.tagName=tag;this.children=[];this.parentNode=null;this.listeners={};this.style={setProperty(name,value){this[name]=value;}};this.attributes={};const classes=new Set();this.classList={add:(...names)=>names.forEach(name=>classes.add(name)),contains:name=>classes.has(name)};this.value='';this.selectionStart=this.selectionEnd=this.scrollTop=0;this.clientHeight=this.scrollHeight=this.scrollWidth=100;this.textContent='';this.hidden=false;}
    set innerHTML(_){throw new Error('Renderer must never interpret HTML');}
    get isConnected(){return this===this.ownerDocument.root||Boolean(this.parentNode?.isConnected);}
    get scrollTop(){for(let node=this;node;node=node.parentNode)if(node.hidden)return 0;return this._scrollTop??0;}
    set scrollTop(value){this._scrollTop=value;}
    get scrollWidth(){for(let node=this;node;node=node.parentNode)if(node.hidden)return 0;return this.isConnected?(this._scrollWidth??100):0;}
    set scrollWidth(value){this._scrollWidth=value;}
    get lastElementChild(){return this.children.at(-1);}
    setAttribute(k,v){this.attributes[k]=v;}
    append(...nodes){for(const n of nodes)this.insertBefore(n,null);}
    insertBefore(node,before){node.remove();const at=before?this.children.indexOf(before):-1;if(at<0)this.children.push(node);else this.children.splice(at,0,node);node.parentNode=this;}
    remove(){if(this.parentNode){this.detachments=(this.detachments||0)+1;this.parentNode.children=this.parentNode.children.filter(n=>n!==this);this.parentNode=null;}}
    replaceChildren(...nodes){for(const n of this.children)n.parentNode=null;this.children=[];this.append(...nodes);}
    addEventListener(type,fn,capture){const k=capture===true?'capture:'+type:type;(this.listeners[k]??=[]).push(fn);}
    removeEventListener(type,fn,capture){const k=capture===true?'capture:'+type:type;this.listeners[k]=(this.listeners[k]||[]).filter(f=>f!==fn);}
    dispatch(type,extra={}){
        const event={target:this,preventDefault(){this.prevented=true;},stopPropagation(){this.stopped=true;},...extra};
        const path=[this];
        for(let node=this.parentNode;node;node=node.parentNode)path.push(node);
        for(const node of [...path].reverse()) {
            for(const fn of node.listeners['capture:'+type]||[])fn(event);
            if(event.stopped)return event;
        }
        for(const node of path) {
            for(const fn of node.listeners[type]||[])fn(event);
            if(event.stopped||!extra.bubbles)break;
        }
        return event;
    }
    focus(){this.ownerDocument.activeElement=this;}
    blur(){if(this.ownerDocument.activeElement===this)this.ownerDocument.activeElement=null;}
    getBoundingClientRect(){return {height:this.ownerDocument.measureText?.(this)||0};}
    setSelectionRange(start,end){this.selectionStart=start;this.selectionEnd=end;}
    getContext(){return {createImageData:(w,h)=>({data:new Uint8ClampedArray(w*h*4)}),putImageData:image=>{this.image=image;this.paints=(this.paints||0)+1;}};}
}
const doc={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{}}};doc.root=new Node(doc,'root');
// Independent RGB vectors cover run boundaries, rows and bounded rejection.
for(const count of [1,255,256,257,640*320]) {
    const canvas=new Node(doc,'canvas'),data=[];
    for(let left=count;left;){const n=Math.min(256,left);data.push(n-1,0,127,255);left-=n;}
    const width=count===640*320?640:count,height=count===640*320?320:1;
    const r=new Renderer(doc.root,()=>{});
    r.paint(canvas,{width,height,rgbRuns:btoa(String.fromCharCode(...data)),sampling:'continuous'});
    assert.equal(canvas.image.data.length,count*4);
    for(let i=0;i<count;++i)assert.deepEqual(Array.from(canvas.image.data.slice(i*4,i*4+4)),[0,127,255,255]);
}
{
    const r=new Renderer(doc.root,()=>{}),canvas=new Node(doc,'canvas');
    for(const rgbRuns of ['','AA==','AQECAw==','AAECAwABAQID'])
        assert.throws(()=>r.paint(canvas,{width:1,height:1,rgbRuns}),RangeError);
    assert.throws(()=>r.paint(canvas,{width:1,height:1,rgb:'AAAA',rgbRuns:'AAECAw=='}),RangeError);
    assert.throws(()=>r.paint(canvas,{width:641,height:320,rgbRuns:'AAECAw=='}),RangeError);
    const width=1280,height=54,rgb=btoa('\u0000\u007f\u00ff'.repeat(width*height));
    const picture={width,height,rgb,sampling:'continuous'};
    assert.throws(()=>r.paint(canvas,picture),RangeError);
    r.paint(canvas,picture,true);
    assert.equal(canvas.image.data.length,width*height*4);
    assert.deepEqual(Array.from(canvas.image.data.slice(-4)),[0,127,255,255]);
    for(const key of ['width','height']) {
        let dimension=canvas[key];
        Object.defineProperty(canvas,key,{get:()=>dimension,set:value=>{
            dimension=value;canvas.dimensionWrites=(canvas.dimensionWrites||0)+1;
        }});
    }
    r.paint(canvas,{...picture,revision:'next'},true);
    assert.equal(canvas.dimensionWrites||0,0,'A same-size update cleared the existing canvas');
    const lastImage=canvas.image;
    assert.throws(()=>r.paint(canvas,{width:2,height:2,rgbRuns:'AAECAw=='},true),RangeError);
    assert.equal(canvas.dimensionWrites||0,0,'An invalid update resized the canvas');
    assert.equal(canvas.image,lastImage,'An invalid update replaced the previous image');
    assert.throws(()=>r.paint(canvas,{...picture,width:1281},true),RangeError);
    assert.throws(()=>r.paint(canvas,{...picture,height:161},true),RangeError);
}
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const choice={id:'9',kind:'choice',label:'Generic choice',enabled:true,selected:'experimental',foreground:'rgb(156,100,94)',
        options:[{id:'ordinary',label:'Ordinary',enabled:true,foreground:''},{id:'experimental',label:'Experimental',enabled:true,foreground:'rgb(156,100,94)'},{id:'unavailable',label:'Unavailable',enabled:false,foreground:''}]};
    const base={version:1,generation:'1',ack:'0',title:'Fixture',tabs:[],controls:[choice],overlay:[],document:null,service:null,
        layers:{showBackground:true,enableBackground:true,showOverlay:false,enableOverlay:false}};
    r.apply(base);const select=r.views.get('9').input;
    assert.equal(select.style.color,'rgb(156,100,94)');assert.equal(select.children[1].style.color,'rgb(156,100,94)');
    assert.equal(select.children[0].style.color,'CanvasText','Ordinary option inherited selected red');
    assert.equal(select.children[2].style.color,'GrayText');assert.equal(select.children[2].disabled,true);
    assert.equal(select.children[1].disabled,false);select.value='experimental';select.dispatch('change');
    assert.equal(events.at(-1).value,'experimental','Presentation changed option callback identity');
    r.apply({...base,controls:[{...choice,foreground:'',options:choice.options.map(o=>({...o,foreground:''}))}]});
    assert.equal(select.style.color,'');assert.equal(select.children[1].style.color,'CanvasText');r.destroy();
}
const sent=[];let renderer;
const control={id:'1',kind:'text',label:'Generic extension',help:'<img src=x>',enabled:true,stretch:1,multiline:true,readOnly:false,byteLimit:128,history:'0',cursorEnd:'0',text:'<script>literal</script>',options:[],submitEnter:false,submitCtrlEnter:true};
const snapshot={version:1,generation:'1',ack:'0',title:'Fixture',tabs:[],controls:[control],overlay:[],document:null,service:null,layers:{showBackground:true,enableBackground:true,showOverlay:false,enableOverlay:false}};
// Arrow edges belong to the focused window, and are withdrawn on input loss.
{
    const listeners=new Map(),timers=new Map();let timerId=0;
    const win={
        addEventListener:(type,fn)=>listeners.set(type,fn),
        removeEventListener:(type)=>listeners.delete(type),
        setInterval:fn=>{timers.set(++timerId,fn);return timerId;},
        clearInterval:id=>timers.delete(id),
        fire:(type,event={})=>listeners.get(type)?.(event)
    };
    const document={createElement(tag){return new Node(this,tag);},defaultView:win};
    document.root=new Node(document,'root');const events=[];
    const r=new Renderer(document.root,e=>events.push(e));
    const apply=extra=>r.apply({...snapshot,keyEdgesActive:true,...extra});
    const key=(type,extra={})=>document.root.dispatch(type,{key:'ArrowUp',...extra});
    apply();
    assert.equal(key('keydown').prevented,true);
    assert.equal(key('keydown',{repeat:true}).prevented,true);
    assert.deepEqual(events.map(e=>[e.kind,e.amount,e.checked]),[[eventKinds.key_edge,7,true]]);
    [...timers.values()][0]();assert.equal(events.at(-1).kind,eventKinds.key_heartbeat);
    assert.equal(key('keyup',{shiftKey:true}).prevented,true);
    assert.deepEqual([events.at(-1).kind,events.at(-1).checked],[eventKinds.key_edge,false]);
    // The session remains live after key-up, since a mark may be latched.
    win.fire('blur');assert.equal(events.at(-1).kind,eventKinds.release_keys);assert.equal(timers.size,0);
    const count=events.length;
    key('keyup');key('keydown',{ctrlKey:true});
    key('keydown',{target:new Node(document,'textarea')});
    assert.equal(events.length,count,'Editing or modified keys were intercepted');
    const choice=new Node(document,'select');choice.matches=()=>true;
    key('keydown',{target:choice});assert.equal(events.length,count,'Open choice was intercepted');
    choice.matches=()=>false;
    key('keydown',{target:choice});assert.equal(events.at(-1).kind,eventKinds.key_edge);
    win.fire('pagehide');assert.equal(events.at(-1).kind,eventKinds.release_keys);
    key('keydown',{key:'ArrowLeft'});apply({keyEdgesActive:false});
    assert.equal(events.at(-1).kind,eventKinds.release_keys);
    assert.equal(key('keydown').prevented,undefined,'Inactive page intercepted arrow');
    const scroll={id:'9',kind:'scrollbar',label:'History',enabled:true,click:true,scroll:{position:10,maximum:30,page:5}};
    apply({controls:[scroll]});
    const history=r.views.get(scroll.id).input;
    history.focus();events.length=0;
    history.dispatch('keydown',{key:'ArrowUp',bubbles:true});
    history.dispatch('keyup',{key:'ArrowUp',bubbles:true});
    assert.deepEqual(events.map(e=>e.kind),[eventKinds.key_edge,eventKinds.key_edge],
        'An arrow also scrolled the focused practice history');
    apply({controls:[scroll],keyEdgesActive:false});events.length=0;
    history.dispatch('keydown',{key:'ArrowUp',bubbles:true});
    assert.deepEqual(events.map(e=>[e.kind,e.amount]),[[eventKinds.scroll,9]],
        'Arrow navigation was lost outside practice');
    const example={id:'10',kind:'text',label:'Example text',enabled:true,multiline:false,
        readOnly:false,byteLimit:128,text:'AB',options:[]};
    apply({controls:[example]});
    const editor=r.views.get(example.id).input;
    key('keydown',{key:'ArrowUp'});events.length=0;
    editor.dispatch('focusin',{bubbles:true});
    assert.equal(events.at(-1).kind,eventKinds.release_keys,'Focusing an editor left practice keying active');
    events.length=0;
    for(const key of ['ArrowLeft','ArrowRight','ArrowUp','ArrowDown',' ']) {
        const event=editor.dispatch('keydown',{key,bubbles:true});
        assert.equal(event.prevented,undefined,'Practice intercepted an editable example key');
    }
    assert.equal(events.length,0,'Editing the example generated practice key edges');
    const plot={id:'11',kind:'bitmap',label:'Practice waterfall',enabled:true,
        bitmap:{width:1,height:1,rgb:'AAAA'}};
    apply({controls:[example,plot]});
    const canvas=r.views.get(plot.id).input;
    editor.focus();canvas.dispatch('pointerdown',{button:0,bubbles:true});
    assert.equal(document.activeElement,canvas,'Clicking the plot left the example focused');
    assert.equal(events.length,0,'Clicking a passive plot sent a tuning action');
    canvas.dispatch('keydown',{key:'ArrowDown',bubbles:true});
    canvas.dispatch('keyup',{key:'ArrowDown',bubbles:true});
    assert.deepEqual(events.map(e=>[e.kind,e.checked]),[[eventKinds.key_edge,true],[eventKinds.key_edge,false]],
        'Clicking the plot did not restore practice arrows');
    apply();key('keydown',{key:'ArrowDown'});r.destroy();
    assert.equal(events.at(-1).kind,eventKinds.release_keys);
    assert.equal(timers.size,0);assert.equal(listeners.size,0);
}
// The same wrapper stays under the pointer as a disabled action's reason changes.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const action={id:'39',kind:'action',label:'Transmit',enabled:false};
    const apply=patch=>r.apply({...snapshot,controls:[{...action,...patch}]});
    apply({help:'Choose a source'});
    const {node,input}=r.views.get(action.id);
    assert.equal(node.title,'Choose a source');assert.equal(input.disabled,true);
    apply({help:'Missing key'});
    assert.equal(node.title,'Missing key');assert.equal(r.views.get(action.id).node,node);
    input.dispatch('click');assert.equal(events.length,0);
    apply({enabled:true});assert.equal(node.title,'');assert.equal(input.disabled,false);
    r.destroy();
}
// Momentary controls release on every input-loss path, including withdrawal.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const key={id:'40',kind:'action',label:'Practice key',enabled:true,momentary:true};
    const apply=extra=>r.apply({...snapshot,controls:[key],...extra});
    const states=()=>events.map(e=>[e.kind,e.checked]);
    const pair=[[eventKinds.press,true],[eventKinds.press,false]];
    apply();const button=r.views.get(key.id).input;
    button.dispatch('pointerdown',{button:0,pointerId:3});
    button.dispatch('pointerdown',{button:0,pointerId:3});
    button.dispatch('pointerup',{pointerId:4});
    button.dispatch('pointercancel',{pointerId:3});
    button.dispatch('lostpointercapture',{pointerId:3});
    button.dispatch('click');assert.deepEqual(states(),pair,'Pointer cancellation or synthetic click repeated a key');
    button.dispatch('keydown',{key:' ',repeat:false});button.dispatch('keydown',{key:' ',repeat:true});
    button.dispatch('blur');button.dispatch('keyup',{key:' '});
    assert.deepEqual(states(),[...pair,...pair],'Keyboard blur or repeat did not release');
    button.dispatch('pointerdown',{button:0,pointerId:7});
    apply({controls:[{...key,enabled:false}]});
    assert.deepEqual(states(),[...pair,...pair,...pair],'Disabled control retained its key');
    apply();button.dispatch('keydown',{key:' ',repeat:false});
    apply({generation:'2',controls:[]});
    assert.deepEqual(states(),[...pair,...pair,...pair,...pair],'Withdrawn generation retained its key');
    button.dispatch('keydown',{key:' ',repeat:false});
    assert.equal(events.length,8,'Withdrawn button accepted a press');
    apply({generation:'2'});r.views.get(key.id).input.dispatch('keydown',{key:' '});
    r.destroy();assert.deepEqual(states(),[...pair,...pair,...pair,...pair,...pair],'Destroy retained a key');
}
// A held paddle renews the lease, and every input-loss path stops renewal.
{
    const listeners=new Map(),timers=new Map(),documentListeners=new Map();let timerId=0;
    const win={
        addEventListener:(type,fn)=>listeners.set(type,fn),
        removeEventListener:type=>listeners.delete(type),
        setInterval:fn=>{timers.set(++timerId,fn);return timerId;},
        clearInterval:id=>timers.delete(id),
        fire:type=>listeners.get(type)?.()
    };
    const document={createElement(tag){return new Node(this,tag);},defaultView:win,
        addEventListener:(type,fn)=>documentListeners.set(type,fn),
        removeEventListener:type=>documentListeners.delete(type)};
    document.root=new Node(document,'root');
    const events=[],r=new Renderer(document.root,e=>events.push(e));
    const paddle={id:'41',kind:'action',label:'Paddle',enabled:true,momentary:true};
    r.apply({...snapshot,keyEdgesActive:true,controls:[paddle]});
    const button=r.views.get(paddle.id).input;
    const press=()=>button.dispatch('pointerdown',{button:0,pointerId:1});
    const verifyRelease=()=>{
        assert.deepEqual([events.at(-1).kind,events.at(-1).checked],[eventKinds.press,false]);
        assert.equal(timers.size,0,'Released paddle kept renewing the lease');
    };
    press();
    assert.equal(timers.size,1);
    [...timers.values()][0]();
    assert.equal(events.at(-1).kind,eventKinds.key_heartbeat);
    button.dispatch('pointercancel',{pointerId:1});verifyRelease();
    press();win.fire('blur');verifyRelease();
    press();document.hidden=true;documentListeners.get('visibilitychange')();verifyRelease();
    document.hidden=false;
    press();win.fire('pagehide');verifyRelease();
    press();r.destroy();verifyRelease();
}
// Pointer coordinates use the displayed raster extent and its source revision.
// Browser scaling and pointer capture must not change the tuned frequency.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const plot={id:'41',kind:'bitmap',label:'Signal browser',enabled:true,pointerCoordinates:true,pointerRevision:'17',
        bitmap:{revision:'2',width:4,height:2,rgb:btoa('\0'.repeat(24))}};
    r.apply({...snapshot,controls:[plot]});const canvas=r.views.get(plot.id).input;
    canvas.getBoundingClientRect=()=>({left:100,top:50,width:200,height:100});
    canvas.dispatch('pointerdown',{clientX:250,clientY:75,button:0,pointerId:1});
    assert.deepEqual([events[0].kind,events[0].value,events[0].checked],[eventKinds.pointer,'17 3 0 4 2',true]);
    assert.equal(events[0].amount,0,'Initial press must remain a click');
    canvas.dispatch('pointermove',{clientX:250,clientY:75,buttons:1});
    assert.deepEqual([events[1].value,events[1].checked,events[1].amount],['17 3 0 4 2',true,1],
        'A drag at the press position must be distinguished from the initial click');
    canvas.dispatch('pointermove',{clientX:150,clientY:125,buttons:0});
    assert.deepEqual([events[2].value,events[2].checked,events[2].amount],['17 1 1 4 2',false,0]);
    canvas.dispatch('pointermove',{clientX:150,clientY:125,buttons:0});
    canvas.dispatch('pointermove',{clientX:300,clientY:125,buttons:0});
    assert.equal(events.length,3,'Duplicate or out-of-bounds hover emitted input');
    const ignored=canvas.dispatch('pointerdown',{clientX:150,clientY:125,button:2});
    assert.equal(events.length,3,'Ordinary bitmap accepted a secondary press');
    r.apply({...snapshot,controls:[{...plot,secondaryPointer:true}]});
    const secondary=canvas.dispatch('pointerdown',{clientX:150,clientY:125,button:2});
    assert.equal(secondary.prevented,true,'Secondary press did not suppress the context menu');
    assert.deepEqual([events[3].kind,events[3].value,events[3].checked,events[3].amount],
        [eventKinds.pointer,'17 1 1 4 2',true,2]);
    assert.equal(canvas.dispatch('contextmenu').prevented,true);
    canvas.dispatch('pointerdown',{clientX:150,clientY:125,button:2});
    assert.equal(events[4].amount,2,'Repeated secondary presses must remain actionable');
    r.apply({...snapshot,controls:[]});canvas.dispatch('pointerdown',{clientX:125,clientY:75,button:0});
    assert.equal(events.length,5,'A withdrawn bitmap emitted coordinates');r.destroy();
}
// A tuning sweep starts on the bar itself. Wheel steps carry the displayed
// revision even when the satellite changes under a stationary pointer.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const bar={id:'43',kind:'bitmap',label:'Tuning',enabled:true,wheel:true,bitmapWheel:true,
        pointerCoordinates:true,pointerRevision:'23',bitmap:{revision:'1',width:8,height:2,rgb:btoa('\0'.repeat(48))}};
    r.apply({...snapshot,controls:[bar]});const canvas=r.views.get(bar.id).input;
    canvas.getBoundingClientRect=()=>({left:0,top:0,width:80,height:10});
    const at=(clientX,buttons,clientY=2)=>({clientX,clientY,pointerId:1,button:0,buttons});
    canvas.dispatch('pointermove',at(10,1));
    canvas.dispatch('pointermove',at(20,0));
    canvas.dispatch('pointerdown',at(30,1));
    canvas.dispatch('pointermove',at(40,1,8));
    canvas.dispatch('pointerup',at(40,0,8));
    canvas.dispatch('lostpointercapture',at(40,0,8));
    canvas.dispatch('pointermove',at(50,1));
    assert.deepEqual(events.map(({checked,amount,value})=>[checked,amount,value]),[
        [false,0,'23 2 0 8 2'],[false,4,'23 3 0 8 2'],[true,1,'23 4 1 8 2'],[false,5,'23 4 1 8 2']
    ]);
    assert.equal(canvas.dispatch('wheel',{...at(15,0,10),deltaY:-1}).prevented,undefined);
    assert.equal(canvas.dispatch('wheel',{...at(15,0),deltaY:-1}).prevented,true);
    r.apply({...snapshot,controls:[{...bar,pointerRevision:'18446744073709551614'}]});
    assert.equal(canvas.dispatch('wheel',{...at(15,0,5),deltaY:1}).prevented,true);
    assert.deepEqual(events.slice(4).map(({kind,amount,value})=>[kind,amount,value]),[
        [eventKinds.wheel,1,'23 1 0 8 2'],[eventKinds.wheel,-1,'18446744073709551614 1 1 8 2']
    ]);
    canvas.dispatch('pointermove',at(20,0));
    canvas.dispatch('pointerleave',at(80,0));
    canvas.dispatch('pointerenter',at(20,0));
    assert.deepEqual(events.slice(6).map(({checked,amount,value})=>[checked,amount,value]),[
        [false,0,'18446744073709551614 2 0 8 2'],[false,3,'18446744073709551614'],
        [false,0,'18446744073709551614 2 0 8 2']
    ]);
    // Two clicks without pointer motion must both reach the shared timer.
    for(let i=0;i<2;++i) {
        canvas.dispatch('pointerdown',at(30,1,8));
        canvas.dispatch('pointerup',at(30,0,8));
    }
    assert.equal(canvas.dispatch('dblclick',at(30,0,8)).prevented,true);
    assert.deepEqual([events.at(-1).kind,events.at(-1).checked,events.at(-1).value],
        [eventKinds.pointer,false,'18446744073709551614 3 1 8 2']);
    assert.equal(canvas.dispatch('dblclick',at(-1,0)).prevented,undefined);
    assert.equal(canvas.dispatch('dblclick',{...at(30,0),button:2}).prevented,undefined);
    canvas.dispatch('pointerdown',at(30,1));
    canvas.dispatch('pointercancel',at(30,0));
    canvas.dispatch('pointerup',at(30,0));
    canvas.dispatch('pointerdown',at(30,1));
    canvas.dispatch('pointerup',at(-1,0));
    assert.deepEqual(events.slice(9).map(e=>e.amount),[4,5,4,5,7,4,6,4,5]);
    assert.equal(events.at(-1).value,'18446744073709551614');
    r.apply({...snapshot,controls:[{...bar,enabled:false}]});
    assert.equal(canvas.dispatch('wheel',{...at(20,0),deltaY:1}).prevented,undefined);
    assert.equal(canvas.dispatch('dblclick',at(30,0)).prevented,undefined);
    canvas.dispatch('pointerleave',at(80,0));
    assert.equal(events.length,18);
    r.apply({...snapshot,controls:[{...bar,bitmap:{revision:'2',width:8,height:9,rgb:btoa('\0'.repeat(216))}}]});
    canvas.getBoundingClientRect=()=>({left:0,top:0,width:80,height:90});
    canvas.dispatch('pointerdown',at(20,1,45));
    canvas.dispatch('pointermove',at(40,1,85));
    canvas.dispatch('pointerup',at(40,0,85));
    canvas.dispatch('wheel',{...at(15,0,45),deltaY:-1});
    assert.deepEqual(events.slice(18).map(({amount,value})=>[amount,value]),[
        [4,'23 2 4 8 9'],[1,'23 4 8 8 9'],[5,'23 4 8 8 9'],[1,'23 1 4 8 9']
    ]);
    r.destroy();
}
// Pan gestures wait for release to distinguish a click from rotation.
// The model checks both the press and release frames as the display advances.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const plot={id:'42',kind:'bitmap',label:'Satellite pan',enabled:true,pointerCoordinates:true,
        secondaryPointer:true,pannable:true,pointerRevision:'17',
        bitmap:{revision:'2',width:200,height:100,rgb:btoa('\0'.repeat(200*100*3))}};
    const apply=p=>r.apply({...snapshot,controls:[p]});
    apply(plot);const canvas=r.views.get(plot.id).input;
    let rect={left:100,top:50,width:200,height:100};
    canvas.getBoundingClientRect=()=>rect;
    const at=(clientX,clientY,extra={})=>({clientX,clientY,pointerId:1,...extra});
    canvas.dispatch('pointerdown',at(150,75,{button:0}));
    canvas.dispatch('pointermove',at(152,76,{buttons:1}));
    assert.equal(events.length,1);
    assert.deepEqual([events[0].value,events[0].checked,events[0].amount],['17 50 25 200 100',false,1]);
    apply({...plot,pointerRevision:'18'});
    canvas.dispatch('pointerup',at(152,76,{button:0}));
    assert.deepEqual([events[1].value,events[1].checked,events[1].amount],['18 50 25 200 100',true,0]);
    events.length=0;
    canvas.dispatch('pointerdown',at(150,75,{button:0}));
    apply({...plot,pointerRevision:'18'});
    canvas.dispatch('pointermove',at(170,85,{buttons:1}));
    assert.deepEqual([events[0].value,events[0].checked,events[0].amount],['18 50 25 200 100',false,1]);
    assert.deepEqual([events[1].value,events[1].checked,events[1].amount],['18 70 35 200 100',true,1]);
    canvas.dispatch('pointermove',at(180,90,{buttons:1}));
    canvas.dispatch('pointerup',at(180,90,{button:0}));
    assert.equal(events.length,3,'Rotation release produced a click');
    events.length=0;
    canvas.dispatch('pointerdown',at(150,75,{button:0}));
    canvas.dispatch('pointercancel',at(150,75));
    canvas.dispatch('pointerup',at(150,75,{button:0}));
    canvas.dispatch('pointerdown',at(150,75,{button:0}));
    rect={...rect,width:220};
    canvas.dispatch('pointerup',at(150,75,{button:0}));
    assert.ok(events.length===2&&events.every(e=>!e.checked&&e.amount===1),'Cancelled or resized gesture emitted a click');
    canvas.dispatch('pointerdown',at(150,75,{button:2}));
    assert.equal(events.at(-1).amount,2,'Secondary click remains available');
    r.destroy();
}
// Signed-text ranges use UTF-8 bytes. Literal rendering, selection and hover
// never reinterpret received content as markup or expose a key identity.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const styled={...control,text:'éCQ<script>SOS TX',readOnly:true,styledText:true,cursorEnd:'7',
        textPalette:{authenticated:'rgb(0,114,178)',unsigned:'rgb(255,153,0)',transmitted:'rgb(176,80,0)',background:'rgb(0,0,0)',outline:'rgb(255,255,255)',sos:'rgb(255,255,255)'},
        spans:[{begin:0,end:2,transmitted:true},{begin:2,end:4,authenticated:true},{begin:4,end:12,authenticated:false},
            {begin:12,end:15,sos:true},{begin:16,end:18,transmitted:true,authenticated:true}]};
    r.apply({...snapshot,controls:[styled]});const view=r.views.get('1'),parts=view.input.children;
    assert.equal(parts[0].style.color,'rgb(176,80,0)');
    parts[0].dispatch('pointerenter');assert.equal(events.length,0,'Transmitted text emitted signer hover');
    assert.equal(parts.map(part=>part.textContent).join(''),styled.text);
    assert.equal(parts[1].style.color,'rgb(0,114,178)');assert.match(parts[1].style.textShadow,/rgb\(255,255,255\)/);
    assert.equal(parts[2].style.color,'rgb(255,153,0)');assert.equal(parts[2].style.textShadow,undefined);
    parts[1].dispatch('pointerenter');assert.deepEqual([events[0].kind,events[0].amount,events[0].value],[eventKinds.text_hover,2,'7']);
    assert.equal(parts[3].style.color,'rgb(255,255,255)');assert.equal(parts[3].style.textShadow,undefined);
    assert.equal(view.input.style.backgroundColor,'rgb(0,0,0)');
    parts[3].dispatch('pointerenter');assert.deepEqual([events[1].kind,events[1].amount,events[1].value],[eventKinds.text_hover,12,'7']);
    const signedTx=parts[5];
    assert.equal(signedTx.style.color,'rgb(176,80,0)');assert.match(signedTx.style.textShadow,/rgb\(255,255,255\)/);
    signedTx.dispatch('pointerenter');assert.deepEqual([events[2].kind,events[2].amount],[eventKinds.text_hover,16]);
    const old=parts[1],oldSos=parts[3];r.apply({...snapshot,controls:[{...styled,text:'new',cursorEnd:'8',spans:[]}]});
    old.dispatch('pointerenter');oldSos.dispatch('pointerenter');
    assert.equal(events.length,3,'A withdrawn signed or SOS range hovered a different key');
    assert.throws(()=>r.apply({...snapshot,controls:[{...styled,spans:[{begin:1,end:3}]}]}));r.destroy();
}
// A blocked popup leaves a functional independent monitor in the current
// page. Its controls keep their opaque identity while modem controls change.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const monitor={id:'51',title:'Monitor',readoutLabel:'Public key',readout:'N0CALL-2026-12-18.pub',quarantineLabel:'Quarantine public key',
        quarantineEnabled:true,pointerRevision:'3',history:{position:60,maximum:60,page:20},
        bitmap:{revision:'1',width:2,height:1,rgb:btoa('\0'.repeat(6))}};
    r.apply({...snapshot,controls:[],detachedMonitor:monitor});const state=r.monitorState;
    assert.match(state.notice.textContent,/blocked/);assert.equal(state.view.readout.readOnly,true);
    assert.equal(state.view.readout.value,monitor.readout);
    state.view.quarantine.dispatch('click');assert.equal(events[0].kind,eventKinds.monitor_quarantine);
    const track=state.view.scrollbar.input;
    assert.equal(track.attributes['aria-label'],'Waterfall history');
    assert.equal(track.attributes['aria-valuenow'],'60');
    assert.equal(track.dispatch('keydown',{key:'Home'}).prevented,true);
    assert.deepEqual([events[1].kind,events[1].target,events[1].amount,events[1].checked],[eventKinds.scroll,'51',0,false]);
    r.apply({...snapshot,controls:[control],detachedMonitor:monitor});assert.equal(r.monitorState,state);
    const old=state.view.quarantine;r.apply({...snapshot,detachedMonitor:null});old.dispatch('click');
    track.dispatch('keydown',{key:'End'});
    assert.equal(events.length,2,'A closed monitor retained key or scrollbar actions');r.destroy();
}
{
    const events=[],popupDoc={createElement(tag){return new Node(this,tag);}};
    popupDoc.body=popupDoc.root=new Node(popupDoc,'body');
    const listeners={},popup={document:popupDoc,closed:false,addEventListener(type,callback){listeners[type]=callback;},close(){this.closed=true;listeners.pagehide?.();}};
    const main={createElement(tag){return new Node(this,tag);},defaultView:{open(){return popup;}}};main.root=new Node(main,'root');
    const r=new Renderer(main.root,e=>events.push(e));
    const monitor={id:'52',title:'Independent monitor',readout:'',quarantineEnabled:false,pointerRevision:'4',
        history:{position:60,maximum:60,page:20},
        bitmap:{revision:'1',width:2,height:1,rgb:btoa('\0'.repeat(6))}};
    r.apply({...snapshot,controls:[],detachedMonitor:monitor});
    assert.equal(popupDoc.body.children[0],r.monitorState.view.panel);assert.equal(r.monitorState.fallback.hidden,true);
    const canvas=r.monitorState.view.input;canvas.getBoundingClientRect=()=>({left:0,top:0,width:200,height:100});
    canvas.dispatch('pointerdown',{clientX:150,clientY:50,button:0});
    assert.deepEqual([events[0].kind,events[0].value,events[0].checked],[eventKinds.pointer,'4 1 0 2 1',true]);
    r.apply({...snapshot,controls:[],detachedMonitor:{...monitor,wheel:{up:true,down:true}}});
    assert.equal(canvas.dispatch('wheel',{deltaY:-12}).prevented,true);
    assert.deepEqual([events[1].kind,events[1].target,events[1].amount],[eventKinds.monitor_wheel,'52',1]);
    canvas.dispatch('wheel',{deltaY:12});
    assert.deepEqual([events[2].kind,events[2].amount],[eventKinds.monitor_wheel,-1]);
    canvas.dispatch('pointermove',{clientX:150,clientY:50,buttons:1});
    assert.deepEqual([events[3].kind,events[3].value,events[3].checked,events[3].amount],
        [eventKinds.pointer,'4 1 0 2 1',true,1],'Detached drag must remain distinct from the press');
    const track=r.monitorState.view.scrollbar.input;
    track.getBoundingClientRect=()=>({top:0,height:160});
    track.setPointerCapture=id=>{track.captured=id;};
    track.dispatch('pointerdown',{button:0,pointerId:9,clientY:140});
    assert.equal(track.captured,9);
    track.dispatch('pointermove',{pointerId:9,clientY:80});
    assert.deepEqual([events.at(-1).kind,events.at(-1).target,events.at(-1).amount,events.at(-1).checked],
        [eventKinds.scroll,'52',30,true]);
    r.apply({...snapshot,controls:[],detachedMonitor:monitor});
    assert.equal(track.attributes['aria-valuenow'],'30','A pending detached drag was overwritten');
    track.dispatch('pointerup',{pointerId:9});
    assert.deepEqual([events.at(-1).kind,events.at(-1).amount,events.at(-1).checked],[eventKinds.scroll,30,false]);
    track.dispatch('keydown',{key:'End'});
    assert.deepEqual([events.at(-1).kind,events.at(-1).amount],[eventKinds.scroll,60]);
    r.apply({...snapshot,controls:[control],detachedMonitor:monitor});assert.equal(r.monitorState.window,popup);
    let raises=0;popup.focus=()=>++raises;
    for(let i=0;i<2;++i)r.apply({...snapshot,controls:[],detachedMonitor:{...monitor,openRequest:'2'}});
    assert.equal(raises,1,'The monitor should regain focus once per explicit request');
    const count=events.length;
    r.destroy();assert.equal(popup.closed,true);assert.equal(events.length,count,'Programmatic popup disposal emitted a stale close');
}
renderer=new Renderer(doc.root,event=>sent.push(event));renderer.apply(snapshot);const input=renderer.views.get('1').input;
assert.equal(input.value,control.text);assert.equal(renderer.views.get('1').label.textContent,'Generic extension');
input.dispatch('compositionstart');input.value='入力';input.dispatch('input',{isComposing:true});assert.equal(sent.length,0);
input.dispatch('keydown',{key:'Enter',isComposing:true,ctrlKey:true});assert.equal(sent.length,0);
input.dispatch('compositionend');assert.equal(sent.length,1);assert.equal(sent[0].kind,eventKinds.edit);assert.equal(sent[0].value,'入力');
input.value='local edit';input.dispatch('input');renderer.apply({...snapshot,ack:'1',controls:[{...control,text:'server old'}]});assert.equal(input.value,'local edit','unacknowledged local input was overwritten');
const key=input.dispatch('keydown',{key:'Enter',ctrlKey:false,shiftKey:false});assert.equal(key.prevented,undefined,'ordinary multiline Enter must insert newline');
const before=sent.length;input.dispatch('keydown',{key:'Enter',ctrlKey:true,shiftKey:false});assert.equal(sent.length,before+2);assert.equal(sent.at(-1).kind,eventKinds.submit);
renderer.apply({...snapshot,generation:'2',ack:String(sent.length),controls:[{...control,history:'1',text:'restricted'}]});
const replacement=renderer.views.get('1').input;assert.notEqual(input,replacement);assert.equal(replacement.value,'restricted');
const after=sent.length;input.value='stale unsafe';input.dispatch('compositionend');assert.equal(sent.length,after,'withdrawn editor callback restored old text');
assert.equal(validText('\0',10),false);assert.equal(validText('é',1),false);assert.equal(validText('a\nb',10,false),false);
assert.throws(()=>renderer.apply({...snapshot,version:2}));renderer.destroy();
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const show=(label,text)=>r.apply({...snapshot,controls:[{...control,label,text,readOnly:true}]});
    show('Possible text','@A\nBits: 1;');
    const readout=r.views.get('1');
    assert.equal(readout.input.value,'@A\nBits: 1;');
    readout.input.dispatch('compositionstart');
    show('Signal details','Bits: 1100001111');
    assert.equal(readout.label.textContent,'Signal details');
    assert.equal(readout.input.value,'Bits: 1100001111');
    readout.input.dispatch('compositionend');readout.input.dispatch('input');
    assert.equal(events.length,0,'A read-only received field submitted an edit');
    r.destroy();
}
{
    const writes=[],events=[];
    const local={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{clipboard:{
        async writeText(text){writes.push(text);}
    }}}};
    local.root=new Node(local,'root');
    const r=new Renderer(local.root,e=>events.push(e));
    const request={id:'32',kind:'clipboard',title:'Copy received text',value:'first\nsecond;'};
    r.apply({...snapshot,service:request});
    const oldCopy=r.services.children.find(node=>node.textContent==='Copy');
    r.apply(snapshot);
    r.apply({...snapshot,service:{...request,id:'33',value:'first\nsecond_'}});
    oldCopy.dispatch('click');
    assert.deepEqual(writes,[],'A withdrawn clipboard dialog still called the platform');
    const copy=r.services.children.find(node=>node.textContent==='Copy');
    copy.dispatch('click');copy.dispatch('click');
    await Promise.resolve();
    assert.deepEqual(writes,['first\nsecond_']);
    assert.equal(events.length,1);assert.equal(events[0].target,'33');
    r.destroy();
}
{
    const local={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{}}};
    local.root=new Node(local,'root');
    const events=[],r=new Renderer(local.root,e=>events.push(e));
    const field={...control,multiline:false,text:'144 MHz',transientText:'144.125 MHz',
        options:[{id:'420 MHz',label:'420 MHz',enabled:true}]};
    const state={...snapshot,controls:[field]};
    r.apply(state);
    const view=r.views.get('1'),edit=view.input,preset=view.presets;
    assert.equal(edit.value,'144.125 MHz');
    edit.focus();edit.dispatch('focus');
    assert.equal(edit.value,'144 MHz');assert.equal(events.length,0);
    edit.value='145 MHz';edit.dispatch('input');
    assert.equal(events.at(-1).value,'145 MHz');
    edit.blur();edit.dispatch('blur');await Promise.resolve();
    assert.equal(edit.value,'145 MHz','An unacknowledged edit was overwritten by a readout');
    r.apply({...state,ack:'1',controls:[{...field,text:'145 MHz',transientText:'145.125 MHz'}]});
    assert.equal(edit.value,'145.125 MHz');
    preset.dispatch('pointerdown');
    assert.equal(edit.value,'145 MHz','Opening presets retained a diagnostic as the editor value');
    preset.focus();preset.dispatch('focus');
    preset.value='420 MHz';preset.dispatch('change');
    assert.equal(events.at(-1).kind,eventKinds.preset);assert.equal(events.length,2);
    preset.blur();preset.dispatch('blur');await Promise.resolve();
    assert.equal(edit.value,'145.125 MHz');
    r.apply({...state,ack:'2',controls:[{...field,text:'145 MHz',transientText:''}]});
    assert.equal(edit.value,'145 MHz','Stopping the readout did not restore the configured value');
    r.apply({...state,ack:'2',controls:[{...field,enabled:false,disabledText:'unavailable'}]});
    assert.equal(edit.value,'unavailable','Disabled text must take precedence over transient text');
    r.destroy();
}
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const plot={id:'10',kind:'bitmap',label:'Zoomable plot',enabled:true,wheel:true,ctrlWheel:{up:true,down:true}};
    const plain={id:'11',kind:'bitmap',label:'Display only',enabled:true,wheel:false};
    r.apply({...snapshot,controls:[plot,plain]});
    const zoomable=r.views.get(plot.id).input,display=r.views.get(plain.id).input;
    assert.equal(zoomable.dispatch('wheel',{deltaY:-8,ctrlKey:true}).prevented,true);
    assert.equal(zoomable.dispatch('wheel',{deltaY:4}).prevented,true);
    assert.deepEqual(events.map(({kind,amount,ctrl})=>[kind,amount,ctrl]),[
        [eventKinds.wheel,1,true],[eventKinds.wheel,-1,false]
    ]);
    assert.equal(display.dispatch('wheel',{deltaY:-8,ctrlKey:true}).prevented,undefined);
    assert.equal(zoomable.dispatch('wheel',{deltaY:0,deltaX:8,ctrlKey:true}).prevented,undefined);
    r.apply({...snapshot,controls:[{...plot,ctrlWheel:{up:true,down:false}}]});
    assert.equal(zoomable.dispatch('wheel',{deltaY:4,ctrlKey:true}).prevented,undefined);
    r.apply({...snapshot,controls:[{...plot,enabled:false}]});
    assert.equal(zoomable.dispatch('wheel',{deltaY:-8,ctrlKey:true}).prevented,undefined);
    assert.equal(events.length,2,'Unused or disabled plot wheel events were captured');
    r.destroy();
}
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const log={...control,appendOnlyText:true,text:'é'};
    r.apply({...snapshot,revision:'1',controls:[log]});
    const edit=r.views.get('1').input;
    edit.focus();edit.value='draft';edit.dispatch('input');
    assert.equal(events[0].amount,3,'Log edit base must count UTF-8 bytes');
    r.apply({...snapshot,revision:'2',controls:[{...log,text:'é\nSuite row\n'}]});
    edit.value='updated';edit.dispatch('input');
    assert.equal(events[1].amount,6,'A queued log edit lost its displayed base');
    edit.setSelectionRange(2,5);edit.scrollTop=17;
    r.apply({...snapshot,revision:'3',ack:'2',controls:[{...log,text:'updated\nSuite row\n'}]});
    assert.equal(edit.value,'updated\nSuite row\n');
    assert.deepEqual([edit.selectionStart,edit.selectionEnd,edit.scrollTop],[2,5,17]);
    assert.equal(r.apply({...snapshot,revision:'2',ack:'1',controls:[{...log,text:'draft\nSuite row\n'}]}),false);
    edit.value='latest';edit.dispatch('input');
    assert.equal(events[2].amount,19,'A stale snapshot reset the merged edit base');
    r.destroy();
}
// A generation change recreates read-only status labels alongside real
// inputs. Only an input can restore the old focus, selection or scroll.
{
    const r=new Renderer(doc.root,()=>{});
    const status={id:'2',kind:'label',label:'Status',enabled:true,text:'Preparing'};
    r.apply({...snapshot,controls:[control,status]});
    const oldInput=r.views.get('1').input;
    oldInput.focus();oldInput.setSelectionRange(2,5);oldInput.scrollTop=17;
    r.apply({...snapshot,generation:'2',controls:[control,{...status,text:'Ready'}]});
    await Promise.resolve();
    const nextInput=r.views.get('1').input;
    assert.notEqual(nextInput,oldInput);
    assert.equal(doc.activeElement,nextInput);
    assert.equal(nextInput.scrollTop,17);
    assert.deepEqual([nextInput.selectionStart,nextInput.selectionEnd],[2,5]);
    assert.equal(r.views.get('2').value.textContent,'Ready');
    r.destroy();
}
// Large local editor representations still obey the shared per-field byte
// limit; the generic renderer and frame encoder do not truncate them.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const escaped='\\x00'.repeat(1024*1024),limit=4*1024*1024;
    const large={...control,byteLimit:limit,text:''};
    r.apply({...snapshot,controls:[large]});const edit=r.views.get('1').input;
    edit.value=escaped;edit.dispatch('input');
    assert.equal(events.length,1);assert.equal(events[0].value,escaped);
    assert(encodeEvent(events[0]).length<maxFrame);
    r.apply({...snapshot,ack:'1',controls:[{...large,text:escaped}]});
    edit.value=escaped+'x';edit.dispatch('input');
    assert.equal(events.length,1,'Over-limit representation emitted an edit');
    assert.equal(edit.value,escaped,'Rejected edit replaced the accepted representation');
    assert.equal(validText(escaped,limit),true);
    assert.equal(validText(escaped,limit-1),false);
    r.destroy();
}
// Effective values belong only to disabled editor presentation. They neither
// replace saved text nor emit edits, and cannot be hidden by a pending edit.
{
    const events=[],r=new Renderer(doc.root,e=>events.push(e));
    const base={...control,multiline:false,text:'1500 Hz',displayText:'choice label',disabledText:'201.5 kHz'};
    r.apply({...snapshot,controls:[base]});const view=r.views.get('1'),edit=view.input;
    assert.equal(edit.value,'1500 Hz','Enabled editor used the disabled override');
    edit.value='pending edit';edit.dispatch('input');edit.dispatch('compositionstart');
    assert.equal(events.length,1);
    r.apply({...snapshot,controls:[{...base,enabled:false}]});
    assert.equal(edit.value,'201.5 kHz','Pending input hid disabled presentation');assert.equal(edit.disabled,true);
    edit.dispatch('compositionend');edit.dispatch('input');
    assert.equal(events.length,1,'Disabled presentation emitted an edit');
    r.apply({...snapshot,controls:[{...base,enabled:false,disabledText:'301.5 kHz'}]});
    assert.equal(edit.value,'301.5 kHz','Subsequent disabled value was ignored');assert.equal(base.text,'1500 Hz');
    r.apply({...snapshot,controls:[base]});
    assert.equal(edit.value,'1500 Hz','Enabled editor failed to restore base while an old edit remained unacknowledged');
    r.apply({...snapshot,ack:'1',controls:[{...base,enabled:false,disabledText:''}]});
    assert.equal(edit.value,'1500 Hz','Withdrawing disabled presentation failed to restore base');
    r.apply({...snapshot,ack:'1',controls:[base],layers:{...snapshot.layers,enableBackground:false}});
    assert.equal(edit.value,'201.5 kHz','Inherited disabled state did not use the presentation override');
    r.apply({...snapshot,ack:'1',controls:[base]});assert.equal(edit.value,'1500 Hz');
    assert.equal(events.length,1,'Applying or withdrawing presentation emitted input');r.destroy();
}
// Desktop coordinates and retained nodes are backend primitives. Repeated
// unchanged polls must not interrupt focus, open choices or repaint bitmaps.
let resized;const viewports=[],layoutEvents=[];
const layoutDoc={created:0,createElement(tag){this.created++;return new Node(this,tag);},defaultView:{navigator:{},ResizeObserver:class{constructor(callback){resized=callback;}observe(){}disconnect(){}}}};
layoutDoc.root=new Node(layoutDoc,'root');const layoutRenderer=new Renderer(layoutDoc.root,e=>layoutEvents.push(e),{resize:(...size)=>viewports.push(size)});
resized([{contentRect:{width:360,height:640}}]);resized([{contentRect:{width:360,height:640}}]);resized([{contentRect:{width:5000,height:10000}}]);
assert.deepEqual(viewports,[[360,640],[4096,4096]]);
const frameRect={x:16,y:114,w:800,h:128},widgetRect={...frameRect,w:777};
const geometry={frame:frameRect,widget:widgetRect,label:{x:16,y:98,w:800,h:16},suggestions:{x:793,y:114,w:23,h:128},caption:frameRect,hasLabel:true,hasSuggestions:true,hasCaption:false};
const laidOut={...control,geometry,fontSize:13,options:[{id:'one',label:'One',enabled:true}]};
const choice={...laidOut,id:'2',kind:'choice',selected:'one'};
const plotted={...laidOut,id:'3',kind:'bitmap',bitmap:{revision:'7',width:1,height:1,rgb:'AAAA',sampling:'continuous'}};
const documentControl={...control,id:'4',text:'Editing document'};
const menu={...laidOut,id:'5',kind:'menu',label:'Grouped actions',options:[{id:'50',label:'Action',enabled:true}]};
const layoutSnapshot={...snapshot,layout:{width:1030,height:968,page:{x:16,y:100,w:998,h:700}},tabs:[{id:'90',label:'Console',selected:true,frame:{x:16,y:60,w:100,h:28}}],controls:[laidOut,choice,plotted,menu],document:{kind:'column',children:[{kind:'control',control:documentControl}]}};
// A scrolling page keeps persistent controls outside the clipped viewport.
// Ordinary controls retain their identities and use page-relative positions.
{
    const scrollDoc={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{}}};
    scrollDoc.root=new Node(scrollDoc,'root');
    const events=[],r=new Renderer(scrollDoc.root,e=>events.push(e));
    const lowFrame={x:24,y:1100,w:600,h:128};
    const low={...laidOut,id:'11',geometry:{...geometry,frame:lowFrame,widget:lowFrame}};
    const fixed={...choice,id:'12',persistent:true};
    const scrolling={...layoutSnapshot,document:null,layout:{...layoutSnapshot.layout,scrollPage:'matrix-test-suite'},
        controls:[low,fixed]};
    r.apply(scrolling);
    const input=r.views.get('11').input,ordinary=r.views.get('11').node,persistent=r.views.get('12').node;
    assert.equal(ordinary.parentNode,r.scrollContent);
    assert.equal(ordinary.style.left,'8px');assert.equal(ordinary.style.top,'1000px');
    assert.equal(r.scrollPage.style.top,'100px');assert.equal(r.scrollContent.style.height,'1144px');
    assert.equal(persistent.parentNode,r.controls);assert.equal(persistent.style.left,'16px');
    r.scrollPage.scrollTop=700;input.focus();
    const detached=ordinary.detachments||0;
    for(let i=0;i<5;++i)r.apply(scrolling);
    assert.equal(r.scrollPage.scrollTop,700);assert.equal(scrollDoc.activeElement,input);
    assert.equal(ordinary.detachments||0,detached,'Polling detached a scrolling control');
    input.value='scrolled edit';input.dispatch('input');
    assert.equal(events.at(-1).target,'11');
    r.apply({...scrolling,layout:{...scrolling.layout,scrollPage:'another-page'}});
    assert.equal(r.scrollPage.scrollTop,0,'Navigation retained the previous page scroll');
    r.apply({...scrolling,layout:{...scrolling.layout,scrollPage:undefined}});
    assert.equal(ordinary.parentNode,r.controls);assert.equal(ordinary.style.top,'1100px');
    r.destroy();
}
layoutRenderer.apply(layoutSnapshot);
const editor=layoutRenderer.views.get('1'),documentEditor=layoutRenderer.views.get('4').input,tab=layoutRenderer.tabs.children[0],choiceOption=layoutRenderer.views.get('2').input.children[0],canvas=layoutRenderer.views.get('3').input;
assert.equal(editor.node.style.left,'16px');assert.equal(editor.input.style.width,'777px');assert.equal(editor.label.style.top,'-16px');assert.equal(layoutRenderer.background.style.width,'1030px');assert.equal(layoutRenderer.document.style.top,'100px');
assert.equal(editor.presets.attributes['aria-label'],'Generic extension presets');
for(let selection=0;selection<2;++selection) {
    editor.presets.value='one';editor.presets.dispatch('change');
    assert.equal(layoutEvents.at(-1).kind,eventKinds.preset);assert.equal(layoutEvents.at(-1).value,'one');
    assert.equal(editor.presets.value,'','The same preset must remain selectable after a custom edit');
}
documentEditor.focus();documentEditor.dispatch('compositionstart');documentEditor.value='継続';
const documentParent=documentEditor.parentNode.parentNode,created=layoutDoc.created,detachments=documentEditor.parentNode.detachments||0;
for(let poll=0;poll<25;poll++)layoutRenderer.apply(layoutSnapshot);
assert.equal(layoutDoc.created,created,'Idle polling allocated new DOM nodes');assert.equal(layoutRenderer.tabs.children[0],tab);assert.equal(layoutRenderer.views.get('2').input.children[0],choiceOption);assert.equal(canvas.paints,1,'Unchanged bitmap was repainted');
assert.equal(documentEditor.parentNode.parentNode,documentParent);assert.equal(documentEditor.parentNode.detachments||0,detachments,'Document input was detached during polling');assert.equal(layoutDoc.activeElement,documentEditor);assert.equal(documentEditor.value,'継続');
layoutRenderer.apply({...layoutSnapshot,controls:[laidOut,choice,{...plotted,bitmap:{...plotted.bitmap,revision:'8',rgb:'/wAA'}},menu]});assert.equal(canvas.paints,2,'Changed bitmap revision was suppressed');
const menuInput=layoutRenderer.views.get('5').input;menuInput.value='50';menuInput.dispatch('change');assert.equal(layoutEvents.at(-1).target,'50');assert.equal(layoutEvents.at(-1).kind,eventKinds.activate);
{
    const root=new Node(layoutDoc,'root');
    const originalRoot=layoutDoc.root;
    layoutDoc.root=root;
    const events=[],r=new Renderer(root,event=>events.push(event));
    const trackBox={x:612,y:20,w:16,h:160};
    const scroll={id:'6',kind:'scrollbar',label:'Waterfall history',enabled:true,click:true,
        geometry:{frame:trackBox,widget:trackBox},scroll:{position:0,maximum:0,page:20}};
    const state={...layoutSnapshot,ack:'0',controls:[scroll],document:null};
    r.apply(state);const view=r.views.get('6'),track=view.input;
    assert.equal(view.thumb.style.height,'100%','empty history did not show the scrollbar thumb');
    assert.equal(track.tabIndex,-1);
    assert.equal(track.style.height,'144px');
    assert.equal(view.scrollEnd.style.top,'144px','down arrow overlaps the usable track');
    const full={...scroll,scroll:{position:60,maximum:60,page:20}};
    r.apply({...state,controls:[full]});
    assert.equal(view.thumb.style.top,'75%','newest position is not at the bottom');
    assert.equal(track.attributes['aria-valuenow'],'60');
    assert.equal(track.tabIndex,0);
    track.getBoundingClientRect=()=>({top:20,height:144});
    track.setPointerCapture=id=>{track.captured=id;};
    track.dispatch('pointerdown',{button:0,pointerId:7,clientY:145});
    assert.equal(track.captured,7);
    assert.equal(events.at(-1).kind,eventKinds.scroll);
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[60,true]);
    track.dispatch('pointermove',{pointerId:7,clientY:91});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[30,true]);
    r.apply({...state,ack:'1',controls:[full]});
    assert.equal(track.attributes['aria-valuenow'],'30','unacknowledged drag was overwritten');
    track.dispatch('pointerup',{pointerId:7});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[30,false]);
    const released=events.length;
    track.dispatch('lostpointercapture',{pointerId:7});
    assert.equal(events.length,released,'pointer capture loss sent a second release');
    assert.equal(track.dispatch('keydown',{key:'PageUp'}).prevented,true);
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[10,false]);
    track.dispatch('keydown',{key:'End'});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[60,false]);
    track.dispatch('wheel',{deltaY:-2});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[59,false]);
    assert.equal(track.dispatch('wheel',{deltaY:-2,ctrlKey:true}).prevented,undefined);
    assert.equal(events.at(-1).amount,59,'Scrollbar captured browser zoom as ordinary scrolling');
    r.apply({...state,ack:events.at(-1).sequence,controls:[{...full,scroll:{...full.scroll,position:59},wheelStep:3}]});
    assert.equal(track.attributes['aria-valuenow'],'59');
    track.dispatch('wheel',{deltaY:-2});
    assert.equal(events.at(-1).amount,56,'Legacy wheel did not move three rows');
    track.dispatch('keydown',{key:'Home'});
    const tap={button:0,pointerId:8,clientY:132};
    track.dispatch('pointerdown',tap);
    track.dispatch('pointerup',tap);
    assert.equal(events.at(-1).kind,eventKinds.scroll,'trough press should only reposition the thumb');
    assert.ok(events.at(-1).amount>0&&events.at(-1).amount<60);
    view.scrollEnd.dispatch('click');
    assert.equal(events.at(-1).kind,eventKinds.click,'down arrow should follow the moving live edge');
    assert.equal(track.attributes['aria-valuenow'],'60');
    const followed=events.length;
    track.dispatch('pointermove',{...tap,clientY:80});
    track.dispatch('pointerup',tap);
    assert.equal(events.length,followed,'an arrow click reopened historical dragging');
    const horizontal={...scroll,horizontalScrollbar:true,
        geometry:{frame:{x:20,y:180,w:160,h:16},widget:{x:20,y:180,w:160,h:16}},
        scroll:{position:30,maximum:60,page:20}};
    r.apply({...state,ack:events.at(-1).sequence,controls:[horizontal]});
    assert.equal(track.attributes['aria-orientation'],'horizontal');
    assert.equal(track.style.width,'144px');
    assert.equal(view.scrollEnd.style.left,'144px');
    assert.equal(view.thumb.style.left,'37.5%');
    assert.equal(view.thumb.style.width,'25%');
    track.getBoundingClientRect=()=>({left:20,width:144,top:180,height:16});
    track.dispatch('pointerdown',{button:0,pointerId:9,clientX:92});
    track.dispatch('pointermove',{pointerId:9,clientX:146});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[60,true]);
    track.dispatch('pointerup',{pointerId:9});
    assert.deepEqual([events.at(-1).amount,events.at(-1).checked],[60,false]);
    track.dispatch('wheel',{deltaX:-2,deltaY:0});
    assert.equal(events.at(-1).amount,59);
    track.dispatch('keydown',{key:'ArrowLeft'});
    assert.equal(events.at(-1).amount,58);
    view.scrollEnd.dispatch('click');
    assert.equal(events.at(-1).kind,eventKinds.click,'right arrow should follow the live edge');
    r.apply({...state,ack:events.at(-1).sequence,controls:[full]});
    assert.equal(track.attributes['aria-orientation'],'vertical');
    assert.equal(view.thumb.style.height,'25%');
    assert.equal(view.thumb.style.left,'');
    layoutDoc.root=originalRoot;
}
layoutRenderer.destroy();
// C++ owns document flow; browser text metrics must never replace its margins,
// equal-height allocation or inherited clipping with CSS flex calculations.
const measuredEvents=[];
const geometryDoc={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{}},measureText(probe){return Number.parseInt(probe.style.width)<100?45:30;}};
geometryDoc.root=new Node(geometryDoc,'root');
const geometryRenderer=new Renderer(geometryDoc.root,event=>measuredEvents.push(event));
const box=(x,y,w,h,allocated=true)=>({frame:{x,y,w,h},content:{x:3,y:4,w:Math.max(0,w-6),h:Math.max(0,h-8)},allocated});
const paragraph={kind:'text',text:'Literal <text> that wraps',foreground:'rgb(144,192,184)',fontSize:12,bold:true,geometry:box(7,9,90,52),measure:{id:'300',width:84,height:-1}};
const action={kind:'action',id:'301',text:'Clipped action',available:false,enabled:false,geometry:box(110,70,80,30,false)};
const documentSnapshot={...snapshot,controls:[],layout:{width:1000,height:760,page:{x:16,y:100,w:968,h:500},documentPadding:{side:22,top:17,bottom:23}},document:{kind:'column',geometry:box(0,0,300,60),children:[paragraph,action]}};
geometryRenderer.apply(documentSnapshot);
const paragraphView=geometryRenderer.documentViews.get('root:0'),actionView=geometryRenderer.documentViews.get('action:301');
assert.equal(paragraphView.node.style.left,'7px');assert.equal(paragraphView.node.style.top,'9px');assert.equal(paragraphView.node.style.height,'52px');
assert.equal(paragraphView.content.style.left,'3px');assert.equal(paragraphView.content.style.width,'84px');assert.equal(paragraphView.content.textContent,paragraph.text);
assert.equal(paragraphView.content.style['--dp-document-ink'],paragraph.foreground);
assert.equal(geometryRenderer.document.style.padding,'17px 22px 23px');assert.equal(actionView.node.hidden,true);assert.equal(actionView.node.disabled,true);
assert.equal(measuredEvents.length,1);assert.equal(measuredEvents[0].kind,eventKinds.measure);assert.equal(measuredEvents[0].target,'0');assert.equal(measuredEvents[0].value,'300 45\n');
geometryRenderer.apply(documentSnapshot);assert.equal(measuredEvents.length,1,'Unchanged polling repeated browser measurements');
const resizedParagraph={...paragraph,foreground:undefined,geometry:box(17,19,206,37),measure:{id:'302',width:200,height:-1}};
geometryRenderer.apply({...documentSnapshot,document:{...documentSnapshot.document,children:[resizedParagraph,action]}});
assert.equal(paragraphView.node.style.left,'17px');assert.equal(paragraphView.node.style.width,'206px');assert.equal(measuredEvents.at(-1).value,'302 30\n');
assert.equal(geometryRenderer.documentViews.get('root:0'),paragraphView,'Resize discarded retained document content');
assert.equal(paragraphView.content.style['--dp-document-ink'],'','A reused label retained its old foreground');
geometryRenderer.apply({...documentSnapshot,document:{...documentSnapshot.document,geometry:box(0,0,300,40000),children:[{...resizedParagraph,geometry:box(7,20000,206,37)}]}});
assert.equal(geometryRenderer.documentViews.get('root').node.style.height,'40000px');assert.equal(paragraphView.node.style.top,'20000px','Tall document was incorrectly limited by desktop viewport bounds');
assert.throws(()=>geometryRenderer.apply({...documentSnapshot,document:{...documentSnapshot.document,geometry:box(0,0,300,16*1024*1024+1)}}),RangeError);
const clippedControl={...control,id:'303',geometry:{frame:{x:0,y:0,w:200,h:45},widget:{x:0,y:20,w:200,h:25},label:{x:0,y:0,w:200,h:20},hasLabel:true}};
const editorNode={kind:'control',geometry:box(0,0,200,45),control:clippedControl};
geometryRenderer.apply({...documentSnapshot,document:{...documentSnapshot.document,children:[editorNode]}});
const clippedEditor=geometryRenderer.views.get('303');clippedEditor.input.focus();clippedEditor.input.dispatch('compositionstart');
geometryRenderer.apply({...documentSnapshot,document:{...documentSnapshot.document,geometry:box(0,0,300,12),children:[{...editorNode,control:{...clippedControl,enabled:false}}]}});
assert.equal(clippedEditor.input.style.top,'20px');assert.equal(clippedEditor.input.disabled,true);assert.notEqual(geometryDoc.activeElement,clippedEditor.input);
const beforeClipped=measuredEvents.length;clippedEditor.input.dispatch('compositionend');clippedEditor.input.dispatch('input');assert.equal(measuredEvents.length,beforeClipped,'Clipped editor emitted a late input event');
geometryRenderer.destroy();
const batchScheduled=[],batchEvents=[];let measureCalls=0;
const batchDoc={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{},requestAnimationFrame:callback=>batchScheduled.push(callback)},measureText(){++measureCalls;return 30;}};
batchDoc.root=new Node(batchDoc,'root');const batchRenderer=new Renderer(batchDoc.root,event=>batchEvents.push(event));
const manyNodes=Array.from({length:1025},(_,index)=>({...paragraph,measure:{id:String(1000+index),width:90,height:-1}}));
const manySnapshot={...documentSnapshot,document:{...documentSnapshot.document,children:manyNodes}};
batchRenderer.apply(manySnapshot);assert.equal(measureCalls,512);assert.equal(batchEvents.length,1);assert.equal(batchScheduled.length,1);
batchScheduled.shift()();assert.equal(measureCalls,1024);assert.equal(batchScheduled.length,1);
batchScheduled.shift()();assert.equal(measureCalls,1025);assert.equal(batchScheduled.length,0);assert.deepEqual(batchEvents.map(event=>event.value.trim().split('\n').length),[512,512,1]);
batchRenderer.apply(manySnapshot);assert.equal(measureCalls,1025,'Acknowledgment polling repeated cached text measurement');
batchRenderer.measured.clear();batchDoc.measureText=()=>{++measureCalls;return 0;};batchRenderer.apply(manySnapshot);
while(batchScheduled.length)batchScheduled.shift()();assert.equal(measureCalls,2050,'Hidden text measurement did not stop after one bounded pass');
batchRenderer.destroy();
const slowScheduled=[],slowEvents=[];let slowTime=0,slowCalls=0;
const slowDoc={createElement(tag){return new Node(this,tag);},defaultView:{navigator:{},performance:{now:()=>slowTime},requestAnimationFrame:callback=>slowScheduled.push(callback)},measureText(){slowTime+=2;++slowCalls;return 30;}};
slowDoc.root=new Node(slowDoc,'root');const slowRenderer=new Renderer(slowDoc.root,event=>slowEvents.push(event));
slowRenderer.apply({...manySnapshot,document:{...manySnapshot.document,children:manyNodes.slice(0,5)}});
assert.equal(slowCalls,2,'Slow text measurement exceeded the frame time budget');
assert.equal(slowScheduled.length,1);slowScheduled.shift()();assert.equal(slowCalls,4);
slowScheduled.shift()();assert.equal(slowCalls,5);assert.equal(slowScheduled.length,0);
assert.deepEqual(slowEvents.map(event=>event.value.trim().split('\n').length),[2,2,1]);
slowRenderer.destroy();
const encoded=encodeEvent({version:1,generation:'18446744073709551615',sequence:'2',target:'3',kind:1,value:'literal',amount:-1});
assert.equal(new TextDecoder().decode(encoded.subarray(0,4)),'DPW1');assert.equal(new DataView(encoded.buffer).getUint32(4,true),2);
assert.equal(new DataView(encoded.buffer).getBigUint64(16,true),0xffffffffffffffffn);
assert.equal(encodeViewport(360,640).length,20);
assert.throws(()=>encodeAudio({kind:'capture',generation:'1',stream:'1',position:0,samples:new Float32Array(4097)}));
function output(type,payload){const frame=new Uint8Array(12+payload.length);frame.set([68,80,87,49]);const v=new DataView(frame.buffer);v.setUint32(4,type,true);v.setUint32(8,payload.length,true);frame.set(payload,12);return frame;}
const frame=output(101,new TextEncoder().encode(JSON.stringify(snapshot))),received=[];const decoder=new FrameDecoder(v=>received.push(v));
for(let i=0;i<frame.length;i+=7)decoder.push(frame.subarray(i,i+7));decoder.end();assert.equal(received[0].snapshot.title,'Fixture');
const bad=new Uint8Array(frame);new DataView(bad.buffer).setUint32(8,maxFrame+1,true);assert.throws(()=>decodeFrame(bad));
// Execute the actual AudioWorklet against deterministic render quanta, without
// a microphone. This verifies queue/gap/drain behavior, not device fidelity.
let Processor;const messages=[];const sandbox={AudioWorkletProcessor:class{constructor(){this.port={postMessage:m=>messages.push(m)};}},registerProcessor:(_,C)=>{Processor=C;},Float32Array,Math,Number,String,currentFrame:0,sampleRate:48000};
vm.createContext(sandbox);vm.runInContext(await readFile(new URL('../web/audio_worklet.js',import.meta.url),'utf8'),sandbox);
const proc=new Processor({processorOptions:{generation:'1'}});
proc.message({kind:'capture_start',generation:'1',stream:'7'});proc.process([[new Float32Array([.1,.2,.3])]],[[new Float32Array(3),new Float32Array(3)]]);
proc.message({kind:'capture_stop',generation:'1',stream:'7'});
assert.equal(messages.at(-1).kind,'capture');assert.equal(messages.at(-1).samples.length,3);
proc.message({kind:'capture_ack',generation:'1',frames:3});proc.message({kind:'capture_stop',generation:'1',stream:'7'});
proc.message({kind:'playback_start',generation:'1',stream:'2',channels:0,gain:1,presentationEpoch:0});
proc.message({kind:'playback_pcm',generation:'1',stream:'2',position:0,startFrame:2,samples:new Float32Array([.25,.5])});proc.message({kind:'playback_end',generation:'1',stream:'2',position:2});
const out=[new Float32Array(5),new Float32Array(5)];proc.process([], [out]);
assert.deepEqual([...out[0]],[0,0,.25,.5,0]);assert.deepEqual([...out[1]],[0,0,0,0,0]);assert.equal(messages.at(-1).kind,'playback_endpoint');assert.equal(messages.at(-1).frame,4);
const gap=new Processor({processorOptions:{generation:'2'}});gap.message({kind:'playback_start',generation:'2',stream:'1',channels:2,gain:1,startFrame:0});gap.message({kind:'playback_pcm',generation:'2',stream:'1',position:1,samples:new Float32Array([1])});assert.equal(messages.at(-1).kind,'playback_failed');
const starved=new Processor({processorOptions:{generation:'3'}});starved.message({kind:'playback_start',generation:'3',stream:'1',channels:2,gain:1});starved.process([],[[new Float32Array(128),new Float32Array(128)]]);assert.equal(messages.at(-1).kind,'playback_ready','readiness must not schedule output before first PCM');starved.message({kind:'playback_pcm',generation:'3',stream:'1',position:0,startFrame:0,samples:new Float32Array([.5])});starved.process([],[[new Float32Array(128),new Float32Array(128)]]);assert.equal(messages.at(-1).kind,'playback_failed');
console.log('Generic DOM/IME/withdrawal, binary framing and bounded PCM scheduling tests passed');
// Stable record DOM identity exposes every prefix without waiting for a byte.
const rowsDoc={...doc,root:null};rowsDoc.createElement=function(tag){return new Node(this,tag);};rowsDoc.root=new Node(rowsDoc,'root');
const recordEvents=[],rowWrites=[];
const rowsRenderer=new Renderer(rowsDoc.root,event=>recordEvents.push(event),{
    platformService:async request=>{rowWrites.push(request.value);return {value:''};}
});
const list={...control,id:'2',kind:'list',records:[{id:'pending-1',enabled:true,activatable:false,cells:[{text:'0',tone:0,bold:false}]}],selected:'pending-1'};
rowsRenderer.apply({...snapshot,controls:[list]});const retainedRow=rowsRenderer.views.get('2').rows.get('pending-1');
for(const prefix of ['00','001']){rowsRenderer.apply({...snapshot,controls:[{...list,records:[{...list.records[0],cells:[{text:prefix}]}]}]});assert.equal(rowsRenderer.views.get('2').rows.get('pending-1'),retainedRow);assert.equal(retainedRow.children[0].textContent,prefix);}
// The native projection supplies separate status and single-line content
// cells. Preserve literal punctuation and replace the old content on a
// permission change, even when the record identity remains the same.
const contentRecord=(content)=>({...list.records[0],cells:[
    {text:'Pending',tone:0},{text:content,tone:0},{text:'Status · waiting',tone:0}
]});
rowsRenderer.apply({...snapshot,controls:[{...list,records:[contentRecord('@command $x <tag>')]}]});
assert.equal(retainedRow.children[0].textContent,'Pending');
assert.equal(retainedRow.children[1].textContent,'@command $x <tag>');
assert.equal(retainedRow.children[2].textContent,'Status · waiting');
rowsRenderer.apply({...snapshot,controls:[{...list,records:[contentRecord('@command _x _tag_')]}]});
assert.equal(rowsRenderer.views.get('2').rows.get('pending-1'),retainedRow);
assert.equal(retainedRow.children[1].textContent,'@command _x _tag_');
assert.equal(retainedRow.children[2].textContent,'Status · waiting');
const eligibleList={...list,copyOnActivate:true,selected:'other',records:[
    {...contentRecord('First eligible message'),id:'pending-1',activatable:true},
    {...contentRecord('Previously selected message'),id:'other',activatable:true}
]};
rowsRenderer.apply({...snapshot,controls:[eligibleList]});
const messageRow=rowsRenderer.views.get('2').rows.get('pending-1');
messageRow.dispatch('click',{detail:1});
assert.equal(recordEvents.at(-1).kind,eventKinds.select,'A message click changed into activation');
assert.equal(recordEvents.at(-1).value,'pending-1');
messageRow.dispatch('click',{detail:2});
messageRow.dispatch('dblclick',{isTrusted:true});
assert.equal(recordEvents.at(-1).kind,eventKinds.record,'An eligible message double-click did not activate its own row');
assert.equal(recordEvents.at(-1).value,'pending-1','Double-click used the previous selection instead of its row');
const recordCount=recordEvents.filter(event=>event.kind===eventKinds.record).length;
const copySequence=recordEvents.at(-1).sequence;
const rowRequest={id:'8',kind:'clipboard',title:'Copy received text',value:'Full\nbody',copySequence};
rowsRenderer.apply({...snapshot,ack:copySequence,controls:[eligibleList],service:rowRequest});
await Promise.resolve();
assert.deepEqual(rowWrites,['Full\nbody'],'Double-click did not copy the full body directly');
rowsRenderer.apply({...snapshot,ack:copySequence,controls:[eligibleList],service:rowRequest});
assert.equal(rowWrites.length,1,'Replayed service repeated a clipboard write');
rowsRenderer.apply({...snapshot,controls:[{...eligibleList,activateOnSelect:true}]});
messageRow.dispatch('click',{detail:1});
const singleCount=recordEvents.filter(event=>event.kind===eventKinds.record).length;
rowsRenderer.views.get('2').rows.get('pending-1').dispatch('dblclick');
assert.equal(recordEvents.filter(event=>event.kind===eventKinds.record).length,singleCount,
    'Double-click duplicated the existing activate-on-select behavior');
assert.equal(singleCount,recordCount+1);
rowsRenderer.apply({...snapshot,controls:[{...eligibleList,activateOnSelect:false,records:[
    {...eligibleList.records[0],enabled:true,activatable:false},eligibleList.records[1]
]}]});
messageRow.dispatch('click',{detail:1});
messageRow.dispatch('dblclick');
assert.equal(recordEvents.filter(event=>event.kind===eventKinds.record).length,singleCount,
    'An incomplete message row was activated');
messageRow.dispatch('click',{detail:1});
rowsRenderer.apply({...snapshot,controls:[eligibleList]});
messageRow.dispatch('click',{detail:2});
messageRow.dispatch('dblclick',{isTrusted:true});
assert.equal(recordEvents.filter(event=>event.kind===eventKinds.record).length,singleCount,
    'A click on an incomplete row counted toward copying a completed one');
messageRow.dispatch('click',{detail:1});
messageRow.dispatch('dblclick',{isTrusted:true});
rowsRenderer.apply({...snapshot,ack:recordEvents.at(-1).sequence,controls:[eligibleList],service:{...rowRequest,id:'9'}});
assert.equal(rowWrites.length,1,'An unrelated request consumed the clipboard gesture');
rowsRenderer.apply({...snapshot,controls:[eligibleList]});
rowsRenderer.platformService=async()=>{throw new Error('Clipboard permission denied');};
messageRow.dispatch('click',{detail:1});
messageRow.dispatch('dblclick',{isTrusted:true});
const deniedSequence=recordEvents.at(-1).sequence;
rowsRenderer.apply({...snapshot,ack:deniedSequence,controls:[eligibleList],
    service:{...rowRequest,id:'10',copySequence:deniedSequence}});
await Promise.resolve();
assert.equal(rowsRenderer.status.textContent,'Clipboard permission denied');
assert.equal(rowsRenderer.services.children.find(node=>node.tagName==='textarea').value,'Full\nbody');
assert.equal(rowsRenderer.services.children.find(node=>node.textContent==='Copy').disabled,false);
rowsRenderer.apply({...snapshot,controls:[{...eligibleList,copyOnActivate:false}]});
messageRow.dispatch('click',{detail:1});
rowsRenderer.views.get('2').rows.get('pending-1').dispatch('dblclick');
assert.equal(recordEvents.filter(event=>event.kind===eventKinds.record).length,singleCount+2,
    'An unrelated record list gained double-click activation');
recordEvents.length=0;
const wideList={...list,records:[{...list.records[0],cells:[{text:'001'.repeat(200),x:194,y:14,w:-10,h:27,fontSize:15}]},{id:'other',enabled:true,cells:[{text:'other',x:11,y:4,w:76,h:18}]}]};
const listView=rowsRenderer.views.get('2');listView.input.scrollWidth=1200;
rowsRenderer.apply({...snapshot,controls:[wideList]});
assert.equal(retainedRow.children[0].style.minWidth,'max-content');assert.equal(retainedRow.children[0].style.marginRight,'10px');
for(const row of listView.rows.values())assert.equal(row.style.width,'1200px');
assert.equal(listView.rows.get('other').children[0].style.minWidth,'0','fixed columns must retain clipping');
const wrapped={...wideList,records:[{...wideList.records[0],cells:[{...wideList.records[0].cells[0],wrap:true}]}]};
rowsRenderer.apply({...snapshot,controls:[wrapped]});
const wrappedCell=retainedRow.children[0];
assert.equal(wrappedCell.style.whiteSpace,'pre-wrap');
assert.equal(wrappedCell.style.overflowWrap,'anywhere');
assert.equal(wrappedCell.style.minWidth,'0','wrapped text must not set a list minimum width');
rowsRenderer.apply({...snapshot,controls:[wideList]});assert.equal(listView.rows.get('pending-1'),retainedRow);
assert.equal(wrappedCell.style.whiteSpace,'','a reused unwrapped cell kept its old wrapping');
const hiddenWide={...wideList,records:[{...wideList.records[0],cells:[{...wideList.records[0].cells[0],text:'001'.repeat(220)}]}]};
listView.input.scrollWidth=1300;listView.input.scrollTop=45;
rowsRenderer.apply({...snapshot,controls:[wideList],layers:{...snapshot.layers,showBackground:false}});
rowsRenderer.apply({...snapshot,controls:[hiddenWide],layers:{...snapshot.layers,showBackground:false}});
assert.equal(retainedRow.style.width,'100%','hidden rows must defer extent measurement');
rowsRenderer.apply({...snapshot,controls:[hiddenWide],layers:{...snapshot.layers,showBackground:false}});
rowsRenderer.apply({...snapshot,controls:[hiddenWide]});assert.equal(retainedRow.style.width,'1300px','showing unchanged hidden content must measure its real extent');
assert.equal(listView.input.scrollTop,45,'hidden layout polls lost the saved scroll position');
const synchronized={...wideList,rowHeight:20,followTail:true,revealSelection:true,selected:'record-2',
    records:Array.from({length:10},(_,index)=>({id:`record-${index}`,enabled:true,cells:[{text:`round ${index}`}]}))};
listView.input.clientHeight=50;listView.input.scrollHeight=200;listView.input.scrollTop=30;
rowsRenderer.apply({...snapshot,controls:[synchronized]});
const focusedRecord=listView.rows.get('record-2');focusedRecord.focus();
assert.equal(listView.input.scrollTop,30,'An already visible selection moved the list');
const laterSelection={...synchronized,selected:'record-8'};
rowsRenderer.apply({...snapshot,controls:[laterSelection]});
assert.equal(listView.input.scrollTop,130,'A selection-only snapshot did not reveal the selected record');
assert.equal(listView.rows.get('record-8').attributes['aria-selected'],'true');
assert.equal(rowsDoc.activeElement,focusedRecord,'Revealing a record stole focus');
listView.input.scrollTop=140;
rowsRenderer.apply({...snapshot,controls:[laterSelection]});
assert.equal(listView.input.scrollTop,140,'A repeated selection interrupted operator scrolling');
const earlierSelection={...synchronized,selected:'record-1'};
rowsRenderer.apply({...snapshot,controls:[earlierSelection],layers:{...snapshot.layers,showBackground:false}});
rowsRenderer.apply({...snapshot,controls:[earlierSelection],layers:{...snapshot.layers,showBackground:false}});
rowsRenderer.apply({...snapshot,controls:[earlierSelection]});
assert.equal(listView.input.scrollTop,20,'A hidden selection was lost before the list could reveal it');
assert.deepEqual(recordEvents,[],'Programmatic reveal sent a record event');
rowsRenderer.apply({...snapshot,generation:'2',controls:[{...list,records:[]}]});rowsRenderer.apply({...snapshot,generation:'1',controls:[list]});assert.equal(rowsRenderer.views.get('2').rows.size,0,'old snapshots must not restore withdrawn rows');rowsRenderer.destroy();
// A suspended Wasm export must not be reentered by feed or timer callbacks.
let activeExports=0,tickCallback,mutationResult=-1,skipCompletion=false;const calls=[],workerMessages=[];
const fakeRuntime={HEAPU8:new Uint8Array(4096),_malloc:()=>64,_free:()=>{},_datapump_web_output_size:()=>0,
    _datapump_web_take_mutation_result:()=>{const result=mutationResult;mutationResult=-1;return result;},
    ccall:async name=>{assert.equal(activeExports,0,'Asyncify exports overlapped');activeExports++;calls.push(name);await new Promise(resolve=>setTimeout(resolve,2));activeExports--;if(!skipCompletion)mutationResult=0;return name==='datapump_web_tick'?undefined:0;}};
const workerContext={Uint8Array,Float32Array,Math,Number,String,Object,Promise,Error,URL:{createObjectURL:()=> 'blob:local',revokeObjectURL:()=>{}},Blob:class{},WebAssembly,
    setInterval:callback=>{tickCallback=callback;return 1;},clearInterval:()=>{},postMessage:m=>workerMessages.push(m),close:()=>{},
    importScripts:()=>{workerContext.createDataPump=async()=>fakeRuntime;}};
workerContext.self=workerContext;vm.createContext(workerContext);vm.runInContext(await readFile(new URL('../web/wasm_worker.js',import.meta.url),'utf8'),workerContext);
workerContext.onmessage({data:{type:'init',factorySource:'preloaded fixture',wasmBytes:new Uint8Array([0])}});
await new Promise(resolve=>setTimeout(resolve,10));assert(workerMessages.some(m=>m.type==='ready'));
workerContext.onmessage({data:{type:'feed',id:1,bytes:encodeViewport(320,640)}});
workerContext.onmessage({data:{type:'feed',id:2,bytes:encodeViewport(640,480)}});tickCallback();tickCallback();
await new Promise(resolve=>setTimeout(resolve,20));assert.deepEqual(calls,['datapump_web_create','datapump_web_feed','datapump_web_feed','datapump_web_tick']);
assert.equal(workerMessages.filter(m=>m.type==='accepted').length,2);assert.throws(()=>workerContext.fetch('https://invalid.test'));
assert(!workerMessages.some(m=>m.type==='error'),'A native completion must survive a lost JavaScript return');
skipCompletion=true;tickCallback();await new Promise(resolve=>setTimeout(resolve,10));
assert(workerMessages.some(m=>m.type==='error'&&m.message.includes('datapump_web_tick failed')),'A missing native completion must stop the worker');
// Parent-side checks authenticate the opaque frame by Window identity and nonce,
// and never escalate presentation frames into audio/file service authority.
const {createHostedFrontend}=await import('../web/hosted.mjs');
const channels=[],hostSent=[],hostServices=[],hostStatus=[],windowListeners={};
const hostWindow={navigator:{},setTimeout,clearTimeout,crypto:{getRandomValues:bytes=>{bytes.fill(7);return bytes;}},
    addEventListener:(type,fn)=>{windowListeners[type]=fn;},removeEventListener:(type,fn)=>{if(windowListeners[type]===fn)delete windowListeners[type];},
    MessageChannel:class{constructor(){this.port1={postMessage:m=>this.output.push(m),start:()=>{},close:()=>{}};this.port2={};this.output=[];channels.push(this);}}};
const hostedDoc={defaultView:hostWindow,createElement(tag){const n=new Node(this,tag);if(tag==='iframe')n.contentWindow={postMessage:(...args)=>{n.posted=args;}};return n;}};
hostedDoc.root=new Node(hostedDoc,'root');
const hosted=createHostedFrontend({container:hostedDoc.root,rendererSource:'fixture',protocolSource:'fixture',styleText:':root { color-scheme: light dark }',workletSource:'fixture',dark:true,send:async bytes=>hostSent.push(bytes),handleService:async request=>{hostServices.push(request);return {cancelled:true};},status:state=>hostStatus.push(state)});
assert(hosted.frame.srcdoc.includes('<html style="color-scheme: dark">'),'lab scheme must take precedence over the shared renderer stylesheet');
assert.equal(hosted.frame.attributes.sandbox,'allow-scripts');assert(hosted.frame.srcdoc.includes("connect-src 'none'"));assert(!hosted.frame.attributes.sandbox.includes('allow-same-origin'));
assert.equal(hosted.frame.style.height,'var(--datapump-viewport-height,100dvh)','hosted viewport must follow its containing browser/panel height');
assert.equal(hosted.frame.style.minHeight,'0','a fixed iframe minimum must not override the allocated viewport');
assert.equal(hosted.frame.style.display,'block');
const nonce=hosted.frame.srcdoc.match(/const nonce="([0-9a-f]+)"/)[1];
windowListeners.message({source:{},data:{type:'datapump-ready',nonce}});assert.equal(channels.length,0);
windowListeners.message({source:hosted.frame.contentWindow,data:{type:'datapump-ready',nonce}});assert.equal(channels.length,1);
await channels[0].port1.onmessage({data:{type:'bound'}});await hosted.ready;
await channels[0].port1.onmessage({data:{type:'input',bytes:encodeAudio({kind:'configure',generation:'1',rate:48000})}});assert.equal(hostSent.length,0);
await channels[0].port1.onmessage({data:{type:'input',bytes:encodeViewport(320,640)}});assert.equal(hostSent.length,1);
const serviceSnapshot={...snapshot,generation:'3',service:{id:'77',kind:'open_file',title:'Authorized file',value:'safe'}};
hosted.feed(output(101,new TextEncoder().encode(JSON.stringify(serviceSnapshot))));
await channels[0].port1.onmessage({data:{type:'service',id:1,request:{...serviceSnapshot.service,id:'78'},event:{version:1,generation:'3',sequence:'1',target:'78',kind:13}}});assert.equal(hostServices.length,0);
await channels[0].port1.onmessage({data:{type:'service',id:2,request:{...serviceSnapshot.service,value:'untrusted path'},event:{version:1,generation:'3',sequence:'2',target:'77',kind:13,value:'untrusted path'}}});assert.equal(hostServices.length,1);assert.equal(hostServices[0].event.value,'safe');hosted.dispose();
console.log('Record prefixes, serialized Asyncify dispatch and isolated-host authority checks passed');
// The standalone shell reserves real space for the audio toolbar; an embedded
// client only changes its own root. The same measured surface reaches C++.
const {boot:bootWasm}=await import('../web/wasm_client.mjs');
for(const embedding of ['standalone','body','panel']) {
    const standalone=embedding==='standalone';
    let sizeChanged,worker;const forwarded=[],blobs=new Map();
    const clientEnvironment={navigator:{},Blob,setTimeout:(callback,delay)=>delay===60000?0:setTimeout(callback,delay),clearTimeout,addEventListener(){},
        URL:{createObjectURL:blob=>{const url=`blob:fixture-${blobs.size}`;blobs.set(url,blob);return url;},revokeObjectURL(){}},
        ResizeObserver:class {constructor(callback){sizeChanged=callback;}observe(){}disconnect(){}},
        Worker:class {constructor(){worker=this;}postMessage(message){
            if(message.type==='init')queueMicrotask(()=>this.onmessage({data:{type:'ready'}}));
            if(message.type==='feed'){forwarded.push(message.bytes);queueMicrotask(()=>this.onmessage({data:{type:'accepted',id:message.id}}));}
        }terminate(){}}};
    const clientDocument={defaultView:clientEnvironment,createElement(tag){const n=new Node(this,tag);if(tag==='a')n.click=()=>{n.clicked=true;};return n;}};
    clientDocument.body=new Node(clientDocument,'body');clientDocument.root=clientDocument.body;
    const containingPanel=new Node(clientDocument,'section'),clientRoot=new Node(clientDocument,'main');
    if(embedding==='panel'){clientDocument.body.append(containingPanel);containingPanel.append(clientRoot);}else clientDocument.body.append(clientRoot);
    const client=await bootWasm({root:clientRoot,factorySource:'fixture',wasmBytes:new Uint8Array(),workletSource:'fixture',workerSource:'fixture',...(standalone?{standalone:true}:{})});
    assert(clientRoot.classList.contains('dp-client'));assert.equal(clientRoot.children[0].className,'dp-toolbar');
    assert.equal(clientDocument.body.classList.contains('dp-page'),standalone,'an embedded client must preserve the containing application layout');
    for(const [width,height] of [[1600,1200],[900,640],[1600,1200]])sizeChanged([{contentRect:{width,height}}]);
    assert.deepEqual(forwarded.map(bytes=>{const v=new DataView(bytes.buffer,bytes.byteOffset);return [v.getUint32(12,true),v.getUint32(16,true)];}),[[1600,1200],[900,640],[1600,1200]]);
    if(standalone) {
        const writer=(size,value)=>{const bytes=Buffer.alloc(size);if(size===8)bytes.writeBigUInt64LE(BigInt(value));else bytes.writeUInt32LE(value);return bytes;};
        const feed=(kind,...parts)=>worker.onmessage({data:{type:'bytes',bytes:output(kind,Buffer.concat(parts))}});
        const files=[['received.bin',['one']],['sender.key',['private','public']]];
        for(const [index,[name,contents]] of files.entries()) {
            const service={id:String(80+index),kind:'save_file',title:'Save fixture file',value:name};
            client.renderer.apply({...snapshot,service});
            client.renderer.services.children.find(item=>item.textContent==='Choose destination').dispatch('click');
            assert.equal(new DataView(forwarded.at(-1).buffer).getUint32(4,true),13);
            const id=writer(8,service.id);
            for(const [fileIndex,content] of contents.entries()) {
                const filename=Buffer.from(name+(fileIndex?'.pub':'')),data=Buffer.from(content);
                feed(105,id,writer(4,filename.length),filename,writer(8,data.length));
                feed(106,id,writer(8,0),writer(4,data.length),data);
            }
            assert.equal(clientRoot.children.filter(item=>item.tagName==='a'&&item.download.startsWith(name)).length,0);
            feed(107,id,writer(4,0));
            await new Promise(resolve=>setTimeout(resolve,0));
            const links=clientRoot.children.filter(item=>item.tagName==='a'&&item.download.startsWith(name));
            assert.deepEqual(links.map(item=>item.download),contents.length===2?[name,name+'.pub']:[name]);
            assert.deepEqual(await Promise.all(links.map(item=>blobs.get(item.href).text())),contents);
            assert(links[0].clicked&&(!links[1]||!links[1].clicked));
        }
    }
    await Promise.resolve();client.close();
}
console.log('Standalone and embedded viewport shell ownership and resize delivery passed');
const {BrowserAudio}=await import('../web/browser_audio.mjs');
const scheduled=[];const clockEnvironment={performance:{timeOrigin:1000000,now:()=>0},clearTimeout:()=>{}};
const browserAudio=new BrowserAudio(()=>{}, {environment:clockEnvironment});browserAudio.generation=1n;browserAudio.clockOffset=1;browserAudio.clockAt=1000;browserAudio.clockUncertainty=.005;
browserAudio.context={sampleRate:48000,currentTime:10,getOutputTimestamp:()=>({contextTime:9.9,performanceTime:0})};browserAudio.node={port:{postMessage:event=>scheduled.push(event)},disconnect:()=>{}};
browserAudio.accept({kind:2,generation:'1',stream:'1',rate:48000,gain:1,channels:0,presentationEpoch:0});
assert.equal(scheduled.length,1);assert.equal(scheduled[0].startFrame,undefined);
browserAudio.accept({kind:3,generation:'1',stream:'1',position:0,rate:48000,gain:1,channels:0,presentationEpoch:1001.5,samples:new Float32Array([.5])});
assert.equal(scheduled.length,2);assert(Math.abs(scheduled[1].startFrame-499200)<=1,'playback schedule ignored physical output/render-ahead offset');
console.log('Physical output timestamp mapping passed');

// A rejected older permission request must not close a newer audio context.
let rejectOldPermission;const contexts=[];let permissionCalls=0;
const tracks=[];
const audioEnvironment={...clockEnvironment,navigator:{mediaDevices:{getUserMedia:()=>++permissionCalls===1?new Promise((_,reject)=>{rejectOldPermission=reject;}):Promise.resolve({getTracks:()=>tracks,getAudioTracks:()=>tracks})}},
    AudioContext:class {constructor(){this.state='running';this.sampleRate=48000;this.audioWorklet={addModule:async()=>{}};contexts.push(this);}resume(){return Promise.resolve();}async close(){this.state='closed';}createMediaStreamSource(){return {connect(){},disconnect(){}};}},
    AudioWorkletNode:class {constructor(){this.port={postMessage(){}};}connect(){}disconnect(){}},
    URL:{createObjectURL:()=> 'blob:preloaded-worklet',revokeObjectURL(){}},Blob,
    setTimeout:()=>0};
const overlappingAudio=new BrowserAudio(async event=>{if(event.kind==='interrupted')overlappingAudio.accept({kind:6,generation:event.generation});}, {environment:audioEnvironment});
const oldEnable=overlappingAudio.enable('preloaded');const oldFailure=assert.rejects(oldEnable,/old permission denied/);
await overlappingAudio.enable('preloaded');rejectOldPermission(new Error('old permission denied'));await oldFailure;
assert.equal(overlappingAudio.context,contexts[1]);assert.equal(contexts[1].state,'running');
await overlappingAudio.stop();
console.log('Overlapping microphone permission lifecycle passed');

// Permission arriving after resume failure must release its microphone tracks.
let grantLate,trackStops=0;
const failedResumeEnvironment={...audioEnvironment,
    navigator:{mediaDevices:{getUserMedia:()=>new Promise(resolve=>{grantLate=resolve;})}},
    AudioContext:class extends audioEnvironment.AudioContext {resume(){return Promise.reject(new Error('resume failed'));}}};
const failedAudio=new BrowserAudio(async()=>{}, {environment:failedResumeEnvironment});
await assert.rejects(failedAudio.enable('preloaded'),/resume failed/);
grantLate({getTracks:()=>[{stop(){trackStops++;}}]});await Promise.resolve();await Promise.resolve();
assert.equal(trackStops,1);assert.equal(failedAudio.context,null);
console.log('Late microphone grant after failed resume is released');

const throwsOnNotify=new BrowserAudio(()=>{throw new Error('disconnected host');},{environment:audioEnvironment});
throwsOnNotify.context={state:'running',close:async()=>{}};
let cleaned=0;throwsOnNotify.stream={getTracks:()=>[{stop(){cleaned++;}}]};
await throwsOnNotify.stop();assert.equal(cleaned,1);assert.equal(throwsOnNotify.context,null);
console.log('Synchronous host notification failure does not prevent audio cleanup');

// Old cancellation is acknowledged only after close; a new configure waits for
// C++ to confirm that both capture and flushed playback have retired.
const finishCloses=[],lifecycleSent=[];
const restartEnvironment={...audioEnvironment,
    AudioContext:class extends audioEnvironment.AudioContext {close(){return new Promise(resolve=>{finishCloses.push(()=>{this.state='closed';resolve();});});}}};
const restarting=new BrowserAudio(async event=>{
    lifecycleSent.push(event);
    if(event.kind==='playback_cancelled')restarting.accept({kind:6,generation:event.generation});
},{environment:restartEnvironment});
await restarting.enable('preloaded');
const stoppedAudio=restarting.stop();const intermediateAudio=restarting.enable('preloaded');const reenabledAudio=restarting.enable('preloaded');
restarting.accept({kind:1,generation:'1',stream:'1'});
restarting.accept({kind:5,generation:'1',stream:'2'});
await Promise.resolve();await Promise.resolve();
assert.equal(lifecycleSent.filter(e=>e.kind==='playback_cancelled').length,0);
assert.equal(lifecycleSent.filter(e=>e.kind==='configure').length,1);
finishCloses[1]();await Promise.resolve();await Promise.resolve();
assert.equal(lifecycleSent.filter(e=>e.kind==='configure').length,1,'unconfigured replacement bypassed the old stop barrier');
finishCloses[0]();await stoppedAudio;await intermediateAudio;await reenabledAudio;
assert.equal(lifecycleSent.filter(e=>e.kind==='playback_cancelled').length,1);
assert.equal(lifecycleSent.filter(e=>e.kind==='configure').length,2);
const finalStop=restarting.stop();await Promise.resolve();finishCloses[2]();restarting.accept({kind:6,generation:'3'});await finalStop;
// More than eight overlapping attempts must retain a configured generation
// whose device close and C++ stop acknowledgment are still outstanding.
const manyCloses=[],manySent=[];
const manyEnvironment={...audioEnvironment,
    AudioContext:class extends audioEnvironment.AudioContext {close(){return new Promise(resolve=>manyCloses.push(()=>{this.state='closed';resolve();}));}}};
const many=new BrowserAudio(async event=>manySent.push(event),{environment:manyEnvironment});
await many.enable('preloaded');
const attempts=Array.from({length:10},()=>many.enable('preloaded'));
await Promise.resolve();await Promise.resolve();
assert(many.sessions.has('1'),'pending stop generation was evicted');
assert.equal(manySent.filter(e=>e.kind==='configure').length,1);
for(const close of manyCloses)close();
many.accept({kind:6,generation:'1'});
await Promise.all(attempts);
assert.equal(manySent.filter(e=>e.kind==='configure').length,2);
assert(many.sessions.size<=8,'retired history was not bounded');
const manyStop=many.stop();await Promise.resolve();manyCloses.at(-1)();many.accept({kind:6,generation:'11'});await manyStop;
// A timed-out host barrier remains failed, but a later real acknowledgment
// permits old, physically closed sessions to leave the bounded history.
const timeoutCallbacks=[],timeoutCloses=[];
const delayedEnvironment={...audioEnvironment,
    setTimeout:(fn,ms)=>{if(ms===4000)timeoutCallbacks.push(fn);return 0;},
    AudioContext:class extends audioEnvironment.AudioContext {close(){return new Promise(resolve=>timeoutCloses.push(()=>{this.state='closed';resolve();}));}}};
const delayed=new BrowserAudio(async()=>{},{environment:delayedEnvironment});
await delayed.enable('preloaded');const delayedStop=delayed.stop();
const stopRejected=assert.rejects(delayedStop,/stop acknowledgment timed out/);
await Promise.resolve();timeoutCloses[0]();timeoutCallbacks[0]();await stopRejected;
assert(delayed.sessions.has('1'),'timed-out generation was prematurely forgotten');
const later=Array.from({length:10},()=>delayed.enable('preloaded'));
await Promise.resolve();await Promise.resolve();
for(const close of timeoutCloses.slice(1))close();await Promise.all(later);
assert(delayed.sessions.has('1'),'unacknowledged generation was evicted');
delayed.accept({kind:6,generation:'1'});
assert(delayed.sessions.size<=8,'late stop acknowledgment leaked retired history');
const afterRecovery=delayed.enable('preloaded');await Promise.resolve();timeoutCloses.at(-1)();delayed.accept({kind:6,generation:'11'});await afterRecovery;
assert(!delayed.sessions.has('1'),'late host recovery never retired the old session');
const delayedFinal=delayed.stop();await Promise.resolve();timeoutCloses.at(-1)();delayed.accept({kind:6,generation:'12'});await delayedFinal;
// Empty playback has no PCM epoch, and therefore needs no scheduled sample.
const empty=new Processor({processorOptions:{generation:'9'}});
empty.message({kind:'playback_start',generation:'9',stream:'1',channels:0,gain:1});
empty.message({kind:'playback_end',generation:'9',stream:'1',position:0});
assert.equal(messages.at(-1).kind,'playback_endpoint');assert.equal(messages.at(-1).position,0);assert.equal(messages.at(-1).empty,true);assert.equal(empty.play,null);
console.log('Stop/flush/idle/re-enable ordering and empty output completion passed');
