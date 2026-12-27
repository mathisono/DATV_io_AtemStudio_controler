// Inserted in the offline preview only. The embedded page reads /api/desk.
window.receiverSimulation=(()=>{
  let s,queue,prior,seen,lostAt,returnAt,offset,rxStarted;
  function reset(){
    queue=[];prior=[];seen=rxStarted=false;lostAt=returnAt=null;offset=0;
    const inputs=Array.from({length:6},(_,i)=>({enabled:true,source:i+1,activeHigh:false,known:true,gpio:i+4}));
    s={mode:'auto',csrfToken:'offline',inputs,events:[],
      config:{receiverDesk:true,deskRevision:'M',atemIp:'192.0.2.10',inputs},
      ptt:{armed:false,applied:false,released:true,fault:false},
      atem:{connected:true,transport:'Ethernet',program:3010,preview:3,keys:{live:true,ready:true,generation:1,air:[false,false,false,false],fill:[3,null,1,null]},dsk:[{onAir:false}]},
      desk:{in8Known:true,in8Closed:true,modeOrigin:'Boot',modeRevision:1,autoPending:false,phase:'paused',order:[],blockedBy:'',key1Ready:true,key3Ready:true,pc2TCP:true,pc2KeyReady:true}};
    toggle(3);toggle(4);toggle(2);
  }
  function read(){
    const now=performance.now()+offset, newest=queue[queue.length-1];
    const {ptt:p,atem:a,desk:d}=s;
    d.order=queue.slice();d.returnMs=d.txMs=0;d.rxStarted=!!rxStarted;
    s.inputs.forEach((input,i)=>input.locked=queue.includes(i+1));
    let preview=0,mask=0;
    if(s.mode==='manual'){
      seen=false;prior=[];lostAt=returnAt=null;queue=queue.filter(x=>x!==2);d.phase='paused';
    }else{
      const continued=prior.some(id=>queue.includes(id));
      if(!continued&&!([1,3].includes(queue[0])&&queue[0]===rxStarted)){
        if(prior.length)lostAt=now;
        prior=[];returnAt=null;
        a.program=3010;
        d.txMs=seen?Math.max(0,120000-(now-lostAt)):0;
        if(seen&&!d.txMs)p.armed=false;
        d.phase=queue.length?'waiting':seen&&!d.txMs?'expired':'idle';
      }else{
        seen=true;lostAt=null;
        if(queue.length>1){
          returnAt=null;
          d.phase='multi';a.program=7;preview=queue.includes(1)&&queue.includes(3)?1:newest;mask=queue.includes(3)?1:queue.includes(1)?4:0;
        }else{
          if(newest===3&&prior.length>1)returnAt=now;
          if(newest!==3)returnAt=null;
          d.returnMs=returnAt===null?0:Math.max(0,60000-(now-returnAt));
          if(d.returnMs){
            d.phase='countdown';a.program=7;preview=3;mask=9;
          }else{
            d.phase='single';a.program=newest;returnAt=null;
          }
        }
        prior=queue.slice();
      }
      if(preview)a.preview=preview;
      a.keys.air=[1,2,4,8].map(bit=>!!(mask&bit));
      a.dsk[0].onAir=d.phase==='single';
    }
    Object.assign(d,{session:!!prior.length,targetProgram:a.program,targetPreview:preview,targetKeys:mask,targetDsk:a.dsk[0].onAir});
    Object.assign(p,{ready:s.mode==='manual',released:!p.armed,applied:p.armed&&!!(d.session||d.txMs)});
    return s;
  }
  function toggle(id){
    read();
    if(queue.includes(id)){
      queue=queue.filter(x=>x!==id);
      if(rxStarted===id)rxStarted=false;
    }else{
      if(id===2 && !prior.length)return;
      if([1,3].includes(id)&&!queue.length)rxStarted=id;
      queue.push(id);
    }
    read();
  }
  reset();
  function select(m,origin){
    if(m==='manual')s.ptt.armed=false;
    s.mode=m; s.desk.modeOrigin=origin; s.desk.modeRevision++; read();
  }
  return {reset,toggle,button(){s.desk.in8Closed=!s.desk.in8Closed;select(s.desk.in8Closed?'auto':'manual','IN8');},clear(){queue=[];rxStarted=false;read();},skip(t){offset+=t;read();},
    api(path,b){
      if(path==='ptt'){s.ptt.armed=b.action==='arm';select(s.ptt.armed?'auto':'manual','Web');}
      if(path==='action'&&b.op==='fill'&&s.mode==='manual'&&s.atem.keys.air[b.target-1]===false){
        if(b.target===3){s.atem.keys.fill[2]=1;s.desk.key3Ready=true;return read();}
        s.atem.keys.fill[0]=3;s.desk.key1Ready=true;
      }
      if(path==='mode')select(b.mode,'Web');
      if(path==='config'){s.config=b;s.inputs=b.inputs;rxStarted=queue.length===1&&[1,3].includes(queue[0])?queue[0]:false;}
      return read();
    }};
})();
