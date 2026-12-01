import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {once} from 'node:events';
import {resolve} from 'node:path';
import {WebSocket} from 'ws';

// The process boundary matters: a Lobby unit test alone cannot prove that
// malformed traffic leaves the public server running and serving other users.
test('public server survives malformed WS messages and supports asynchronous account routes',
  {skip:!process.env.RAGE_TEST_DISC,timeout:15000},async t=>{
    const server=spawn(process.execPath,[resolve(import.meta.dirname,'main.ts'),
      '--disc',process.env.RAGE_TEST_DISC!,'--host','127.0.0.1','--port','0','--db',':memory:'],
      {stdio:['ignore','pipe','pipe'],env:{...process.env,RAGE_ADMIN_PASSWORD:''}});
    let output='';server.stderr.on('data',b=>{output+=b;});
    const exited=once(server,'exit');
    t.after(async()=>{if(server.exitCode===null)server.kill();await exited;});
    const port=await new Promise<number>((resolvePort,reject)=>{
      server.stdout.on('data',b=>{
        output+=b;const match=output.match(/server on http:\/\/localhost:(\d+)\//);
        if(match)resolvePort(Number(match[1]));
      });
      server.once('error',reject);
      server.once('exit',code=>reject(new Error(`Server exited ${code}: ${output}`)));
    });
    const base=`http://127.0.0.1:${port}`;
    const post=(path:string,input:unknown,token?:string)=>fetch(base+path,{method:'POST',
      headers:{'content-type':'application/json',...(token?{authorization:'Bearer '+token}:{})},body:JSON.stringify(input)});
    const response=await post('/api/guest',{name:'Review'});assert.equal(response.status,201);
    const guest=await response.json() as {token:string;user:{id:number;name:string}};
    const ws=new WebSocket(`ws://127.0.0.1:${port}/ws?token=${guest.token}&client=native-v1`);
    t.after(()=>ws.terminate());
    // Attach before open so welcome/room messages cannot be missed.
    const messages:Record<string,unknown>[]=[];
    ws.on('message',data=>messages.push(JSON.parse(String(data))));
    ws.on('error',()=>{});
    await once(ws,'open');
    for(const value of ['null','false','[]','{}','{"t":null}','{'])ws.send(value);
    ws.send('{"t":"leaveRoom"}');
    for(let i=0;i<100&&messages.filter(m=>m.t==='error').length<6;i++)await new Promise(r=>setTimeout(r,10));
    assert.equal(messages.filter(m=>m.t==='error').length,6);
    assert.equal(ws.readyState,WebSocket.OPEN);
    assert.equal((await fetch(base+'/api/status')).status,200);
    assert.equal(server.exitCode,null,output);
    ws.send('{"t":"joinArcade"}');
    ws.send('{"t":"arcadeClassVote","classIndex":4}');
    ws.send('{"t":"arcadeVote","course":2}');
    for(let i=0;i<100&&!messages.some(m=>m.t==='arcadeState'&&m.nextClass===4&&m.nextCourse===2);i++)await new Promise(r=>setTimeout(r,10));
    assert(messages.some(m=>m.t==='arcadeState'&&m.nextClass===4&&m.nextCourse===2));
    assert.equal((await post('/api/login',{name:guest.user.name,password:''})).status,401);
    const claim=await post('/api/claim',{name:'Owner',password:'secret'},guest.token);assert.equal(claim.status,200);
    const owner=await claim.json() as {user:{id:number}};assert.equal(owner.user.id,guest.user.id);
    assert.equal((await post('/api/login',{name:'Owner',password:'secret'})).status,200);
    assert.equal((await post('/api/login',{name:'Owner',password:'wrong'})).status,401);
    assert.equal((await post('/api/register',{name:'Second',password:'secret'})).status,201);
    assert.equal((await post('/api/register',{name:'Second',password:'secret'})).status,409);
  });
