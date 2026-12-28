(async()=>{const S=window.cinema,out=[],wait=ms=>new Promise(r=>setTimeout(r,ms)),$=q=>document.querySelector(q),$$=q=>[...document.querySelectorAll(q)];
const ok=(n,v)=>out.push((v?'ok ':'FAIL ')+n);const until=async(f,t=25000)=>{const e=performance.now()+t;while(performance.now()<e){if(f())return true;await wait(80)}return false};
const baked=()=>until(()=>$('#busy').textContent==='');const click=t=>{const b=$$('button').find(b=>b.textContent===t);if(!b)throw Error('no button '+t);b.click()};
const choose=(sel,v)=>{sel.value=v;sel.dispatchEvent(new Event('change'))};
for(const t of ['lake','lanterns','village','torii','empty']){const f=S.file;choose($('#template'),t);await until(()=>S.file===t+'.json',4000);await wait(200);const t0=performance.now();ok('template '+t+' '+(await baked())+' '+(performance.now()-t0|0)+' ms '+S.pack?.kb+' KB '+S.check?.fps.toFixed(1)+'/'+S.check?.lowest.toFixed(1)+' fps, problems: '+$$('#problems li').map(l=>l.textContent).join('|'),S.file===t+'.json')}
// add everything that can be added
const add=$('#addbar').children;for(const k of ['hill','island','lake','flat','mountains','river']){choose($('#addbar').children[0],k)}
for(const k of ['torii','pagoda','stone_lantern','farmhouse','arched_bridge','boat','lantern_boat','floating_lantern'])choose($('#addbar').children[1],k);$('#addbar').children[2].click();
S.doc.items.forEach((o,i)=>{o.x=95+i*8;o.z=110+(i%3)*14});
ok('features',S.doc.terrain.features.length===6);ok('items',S.doc.items.length===9);
click('Effects');for(const k of ['petals','maple_leaves','snow','fireflies','fireworks','fish'])choose($('#fields select'),k);ok('effects',S.doc.effects.length===6);
click('Camera');choose($('#fields select'),'path');ok('path',S.doc.camera.points.length===4);click('+ point');ok('point',S.doc.camera.points.length===5);choose($('#fields select'),'glide');ok('glide',S.doc.camera.kind==='glide');choose($('#fields select'),'orbit');
click('Trees');for(const k of ['cherry','maple','willow','bush','bare','pine','cedar'])choose($$('#fields select').find(s=>s.options[0].textContent==='+ kind of tree'),k);click('+ wood');ok('trees',Object.keys(S.doc.trees).length===8);
click('Light & sky');const s=$$('#fields input[type=range]')[0];const before=S.doc.look.sunAz;s.value=77;s.dispatchEvent(new Event('input'));ok('slider',S.doc.look.sunAz===77);
ok('bake all '+(await baked())+' '+$$('#problems li').map(l=>l.textContent).join('|'),!$$('#problems li.error').length);
$('#undo').click();ok('undo',S.doc.look.sunAz===before);$('#redo').click();ok('redo',S.doc.look.sunAz===77);
click('JSON');ok('json round trip',JSON.stringify(JSON.parse($('textarea').value))===JSON.stringify(S.doc));
// models
$('[data-page=model]').click();for(const t of ['+ box','+ cylinder','+ cone','+ sphere','+ gable roof','+ hip roof','+ wedge'])click(t);const m=Object.keys(S.doc.models)[0];ok('parts',S.doc.models[m].parts.length===7);
choose($$('#partfields select')[1],'xz');ok('count '+$('#modelcount').textContent,/\d+ tri/.test($('#modelcount').textContent));
const dt=new DataTransfer();dt.items.add(new File(['v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv .5 .5 1\nusemtl a\nf 1 2 3 4\nf 1 5 2\nf 2 5 3\nf 3 5 4\nf 4 5 1\n'],'gem.obj'));dt.items.add(new File(['newmtl a\nKd .8 .1 .1\n'],'gem.mtl'));$('#objfile').files=dt.files;$('#objfile').dispatchEvent(new Event('change'));await wait(400);const im=S.doc.models[m].parts[7];ok('obj '+im?.tris.length/3+' '+im?.colors[0],im?.tris.length===18);
click('Place in scene');ok('placed',S.doc.items.at(-1).model===m);ok('bake own model '+(await baked())+' '+S.pack.mesh_tris+' tris '+$$('#problems li').map(l=>l.textContent).join('|'),!$$('#problems li.error').length);
S.doc.items.push({model:'nothing'});click('JSON');$('textarea').value=JSON.stringify(S.doc);click('Apply');await until(()=>$('#problems li.error'));ok('error shown: '+$('#problems li.error')?.textContent,!!$('#problems li.error'));$('#undo').click();
choose($('#lang'),'ja');ok('japanese '+$('#board').textContent,$('#board').textContent==='実機に入れる…');choose($('#lang'),'en');await baked();return out.join('\n')})()
