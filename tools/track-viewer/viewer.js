import * as T from 'three';
import {OrbitControls} from 'three/addons/controls/OrbitControls.js';
import {GLTFLoader} from 'three/addons/loaders/GLTFLoader.js';

const el=id=>document.getElementById(id);
const canvas=document.querySelector('canvas');
const renderer=new T.WebGLRenderer({canvas,antialias:true});
renderer.setPixelRatio(Math.min(devicePixelRatio,2));
const scene=new T.Scene();
scene.background=new T.Color(0x263947);
scene.add(new T.HemisphereLight(0xfffbf0,0xc0d1dc,2.4));
const sun=new T.DirectionalLight(0xfff1dd,1.4);
sun.position.set(-300,600,400);
scene.add(sun);
const camera=new T.PerspectiveCamera(48,1,.15,12000);
const orbit=new OrbitControls(camera,canvas);
orbit.maxPolarAngle=Math.PI*.94;
let model,points=[],distances=[],focusMode='overview',revision=0;
let highlights=false;
const roadMat=new T.MeshBasicMaterial({color:0x36edb2,side:T.DoubleSide});
const otherMat=new T.MeshBasicMaterial({color:0x364754,side:T.DoubleSide});
const box=new T.Box3(),ray=new T.Raycaster(),mouse=new T.Vector2();
function draw(){renderer.render(scene,camera);}
orbit.addEventListener('change',draw);
orbit.addEventListener('start',()=>{focusMode='free';});
new ResizeObserver(()=>{
  const {width,height}=canvas.getBoundingClientRect();
  renderer.setSize(width,height,false);camera.aspect=width/Math.max(1,height);camera.updateProjectionMatrix();
  if(model && focusMode==='overview') overview();else draw();
}).observe(el('stage'));
function overview(){
  if(!model)return;
  focusMode='overview';
  box.setFromObject(model);
  const sphere=box.getBoundingSphere(new T.Sphere());
  const tangent=Math.tan(camera.fov*Math.PI/360);
  orbit.target.copy(sphere.center);
  const back=new T.Vector3(.16,1,.43).normalize();
  const right=new T.Vector3().crossVectors(camera.up,back).normalize();
  const up=new T.Vector3().crossVectors(back,right);
  let r=1;
  const v=new T.Vector3();
  model.traverse(obj=>{
    if(!obj.isMesh)return;
    const position=obj.geometry.attributes.position;
    for(let i=0;i<position.count;i++){
      v.fromBufferAttribute(position,i).applyMatrix4(obj.matrixWorld).sub(sphere.center);
      r=Math.max(r,v.dot(back)+Math.max(Math.abs(v.dot(right))/(tangent*camera.aspect),Math.abs(v.dot(up))/tangent));
    }
  });
  r*=1.08;
  camera.position.copy(sphere.center).addScaledVector(back,r);
  camera.far=Math.max(1000,r*4);camera.updateProjectionMatrix();
  orbit.update(); draw();
}
function routeView(){
  if(!points.length)return;
  focusMode='station';
  const distance=distances.at(-1)*Number(el('travel').value)/1000;
  let i=distances.findIndex((x,j)=>j>0&&x>=distance)-1;
  if(i<0)i=points.length-1;
  const a=points[i],b=points[(i+1)%points.length];
  const t=(distance-distances[i])/Math.max(.0001,distances[i+1]-distances[i]);
  const position=new T.Vector3().lerpVectors(a,b,t);
  const direction=new T.Vector3().subVectors(b,a).normalize();
  orbit.target.copy(position).addScaledVector(direction,15);
  camera.position.copy(position).addScaledVector(direction,-18);
  camera.position.y+=9; orbit.update(); draw();
  el('station').textContent=Math.round(distance).toLocaleString()+' m';
}
function changeSurface(){
  model?.traverse(mesh=>{
    if(mesh.isMesh)mesh.material=highlights?(mesh.userData.surface==='road'?roadMat:otherMat):mesh.userData.visual;
  });
  el('surface').setAttribute('aria-pressed',highlights);draw();
}
function dispose(root){
  const textures=new Set(),mats=new Set(),geos=new Set();
  root.traverse(obj=>{if(obj.isMesh){
    geos.add(obj.geometry);const mat=obj.userData.visual||obj.material;
    mats.add(mat);for(const value of Object.values(mat))if(value?.isTexture)textures.add(value);
  }});
  geos.forEach(g=>g.dispose());mats.forEach(m=>m.dispose());
  textures.forEach(t=>{t.dispose();t.source.data?.close?.();});
}
async function load(read){
  const ticket=++revision;
  el('status').textContent='Loading…';
  let incoming;
  try{
    const bytes=await read();
    // This viewer accepts self-contained track files only.
    if(bytes.byteLength<20 || new DataView(bytes).getUint32(0,true)!==0x46546c67) throw Error('Expected a GLB track');
    const manager=new T.LoadingManager();
    manager.setURLModifier(url=>{if(!url.startsWith('blob:')&&!url.startsWith('data:'))throw Error('External asset in track');return url;});
    const gltf=await new GLTFLoader(manager).parseAsync(bytes,'');
    incoming=gltf.scene;
    const meta=incoming.userData.rrTrack;
    if(meta?.version!==1)throw Error('Missing rrTrack v1 scene');
    const path=meta.inspectionPath??[];
    if(!Array.isArray(path)||!path.every(p=>Array.isArray(p)&&p.length===3&&p.every(Number.isFinite)))throw Error('Invalid inspection path');
    let road=0,total=0;
    incoming.traverse(mesh=>{if(mesh.isMesh){
      mesh.userData.visual=mesh.material;
      mesh.userData.surface=mesh.material.userData.rrSurface||'scenery';
      const n=(mesh.geometry.index?.count??mesh.geometry.attributes.position.count)/3;
      total+=n;if(mesh.userData.surface==='road')road+=n;
    }});
    if(!road)throw Error('Track has no road faces');
    if(ticket!==revision){dispose(incoming);return;}
    if(model){scene.remove(model);dispose(model);}
    model=incoming;scene.add(model);incoming=null;
    points=path.map(p=>new T.Vector3(...p));
    distances=[0];points.forEach((p,i)=>distances.push(distances[i]+p.distanceTo(points[(i+1)%points.length])));
    el('title').textContent=gltf.parser.json.scenes[gltf.parser.json.scene??0].name||meta.id;
    el('travel').disabled=el('start').disabled=points.length<2;
    el('station').textContent='';el('travel').value=0;el('pick').hidden=true;
    el('status').textContent=total.toLocaleString()+' triangles · '+road.toLocaleString()+' road';
    el('overview').disabled=el('surface').disabled=false;
    changeSurface();overview();
  } catch(error){if(incoming)dispose(incoming);if(ticket===revision)el('status').textContent=error.message;}
}
el('overview').onclick=overview;
el('surface').onclick=()=>{highlights=!highlights;changeSurface();};
el('start').onclick=()=>{el('travel').value=0;routeView();};
el('travel').oninput=routeView;
el('file').onchange=e=>{const file=e.target.files[0];if(file)load(()=>file.arrayBuffer());};
let down;
canvas.addEventListener('pointerdown',e=>{down=[e.clientX,e.clientY];});
canvas.addEventListener('click',e=>{
  if(!model||!down||Math.hypot(e.clientX-down[0],e.clientY-down[1])>4)return;
  const rect=canvas.getBoundingClientRect();
  mouse.set((e.clientX-rect.left)/rect.width*2-1,1-(e.clientY-rect.top)/rect.height*2);
  ray.setFromCamera(mouse,camera);
  const hit=ray.intersectObject(model)[0],out=el('pick');
  out.hidden=!hit;
  if(hit)out.textContent=hit.object.userData.surface+' · X '+hit.point.x.toFixed(1)+' · Y '+hit.point.y.toFixed(1)+' · Z '+hit.point.z.toFixed(1)+' m';
});
for(const id of ['overview','start','surface','travel'])el(id).disabled=true;
function loadURL(url) {
  load(async()=>{const res=await fetch(url);if(!res.ok)throw Error('Open a track GLB');return res.arrayBuffer();});
}
const courses=el('courses');
const banks=await fetch('/tracks.json').then(r=>r.json()).catch(()=>[]);
if(banks.length){
  const names=['Mythical Coast','Over Pass City','Lakeside Gate','The Extreme Oval'];
  for(const bank of banks){
    courses.add(new Option(names[((bank-88)/2)%4]+' · Class '+(1+Math.floor((bank-88)/8)),bank));
  }
  courses.hidden=false;
  courses.onchange=()=>loadURL('/tracks/'+courses.value+'.glb');
  courses.onchange();
} else loadURL('/track.glb');
