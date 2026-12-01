// Serve only the viewer, its local Three.js modules and selected local track models.
import http from 'node:http';
import fs from 'node:fs';
import { readdir, stat } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.dirname(fileURLToPath(import.meta.url));
const model = process.argv[2] && path.resolve(process.argv[2]);
const tracks=new Map();
const directory=model && (await stat(model)).isDirectory();
if(directory) {
  for(const file of await readdir(model)) {
    const match=/^track-(\d+)\.glb$/.exec(file);
    if(match) tracks.set(Number(match[1]),path.join(model,file));
  }
} else if(model && path.extname(model).toLowerCase()!=='.glb') throw Error('Expected GLB or directory');
const server = http.createServer(async (req,res) => {
  const url = new URL(req.url,'http://localhost').pathname;
  const pages = {'/':'index.html','/viewer.js':'viewer.js'};
  let file = Object.hasOwn(pages,url) ? path.join(root,pages[url]) : null;
  if(url==='/tracks.json') {
    res.writeHead(200,{'Content-Type':'application/json'}).end(JSON.stringify([...tracks.keys()].sort((a,b)=>a-b)));
    return;
  }
  if(url==='/track.glb' && !directory) file=model;
  const selected=/^\/tracks\/(\d+)\.glb$/.exec(url);
  if(selected) file=tracks.get(Number(selected[1]));
  if (/^\/three\/(build|examples\/jsm)\/(?:[\w-]+\/)*[\w.-]+\.js$/.test(url))
    file = path.join(root,'node_modules',url);
  if (!file || !['GET','HEAD'].includes(req.method)) {res.writeHead(404).end();return;}
  try {
    const info=await stat(file);
    const types={'.js':'text/javascript','.html':'text/html; charset=utf-8','.glb':'model/gltf-binary'};
    res.writeHead(200,{'Content-Type':types[path.extname(file)],'Content-Length':info.size,'Cache-Control':'no-cache'});
    if(req.method==='HEAD') res.end();
    else fs.createReadStream(file).on('error',()=>res.destroy()).pipe(res);
  } catch {res.writeHead(404).end();}
});
server.listen(Number(process.env.PORT || 0),'127.0.0.1',()=>console.log('http://127.0.0.1:'+server.address().port+'/'));
