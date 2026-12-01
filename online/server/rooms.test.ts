import {test} from 'node:test';
import assert from 'node:assert/strict';
import {Lobby} from './rooms.ts';
import {checkDuelCode} from './room-rules.ts';
import type {Client, Room} from './room.ts';
import type {Race} from './race.ts';
import type {Simulation} from './sim.ts';
import type {Store} from './db.ts';
import type {ServerMessage} from '../shared/protocol.ts';

test('duel codes accept only 12 base64url characters and preserve case',()=>{
  for(const bad of [null,undefined,12,{},'', 'short','AbCd_12-4567x','AbCd 123-4567','AbCd/123-4567','AbCd_123-45ą'])
    assert(checkDuelCode(bad));
  assert.equal(checkDuelCode('AbCd_12-4567'),null);
  assert.equal(checkDuelCode(' \nAbCd_12-4567\t'),null);
});

test('duel protocol validates format, availability and membership before moving a player',()=>{
  let nextId=0;
  const sim={courseAllowed:()=>true,maxHumans:()=>2,carModels:()=>1,classCar:()=>0,carAutomatic:()=>true} as unknown as Simulation;
  const store={createRoom:()=>++nextId} as unknown as Store;
  const lobby=new Lobby(sim,store);
  function player(id:number){
    const messages:ServerMessage[]=[];
    const client={user:{id,name:`Racer ${id}`},roomId:null,latencyMs:null,
      ws:{OPEN:1,readyState:1,send:(text:string)=>messages.push(JSON.parse(text))}} as unknown as Client;
    const request=(t:string,extra:Record<string,unknown>={})=>lobby.message(client,Buffer.from(JSON.stringify({t,...extra})),false);
    const error=()=>{const m=messages.at(-1);assert.equal(m?.t,'error');return (m as {message:string}).message;};
    return {client,messages,request,error};
  }
  const host=player(1),guest=player(2),third=player(3);
  host.request('createDuel');
  const state=host.messages.findLast(m=>m.t==='room');
  assert(state?.t==='room'&&state.room?.duel);
  const code=state.room.duel.token;
  assert.equal(checkDuelCode(code),null);
  third.request('createDuel');const priorRoom=third.client.roomId;
  for(const token of [null,'short','AbCd/123-4567']){
    third.request('joinDuel',{token});assert(third.error());assert.equal(third.client.roomId,priorRoom);
  }
  third.request('joinDuel',{token:'____________'});assert.match(third.error(),/invalid or no longer active/);
  guest.request('joinDuel',{token:` \n${code}\t`});assert.equal(guest.client.roomId,host.client.roomId);
  third.request('joinDuel',{token:code});assert.match(third.error(),/full/);assert.equal(third.client.roomId,priorRoom);
  // Existing members may rejoin idempotently, even when the room is full.
  guest.request('joinDuel',{token:code});assert.equal(guest.messages.at(-1)?.t,'room');
  const room=(lobby as unknown as {duels:Map<string,Room>}).duels.get(code)!;
  room.race={started:true} as Race;
  third.request('joinDuel',{token:code});assert.match(third.error(),/already started/);
  room.race=null;
  host.request('closeRoom',{roomId:host.client.roomId});
  third.request('joinDuel',{token:code});assert.match(third.error(),/invalid or no longer active/);
  assert.equal(third.client.roomId,priorRoom);
  third.request('leaveRoom');
});

test('malformed message envelopes never throw, in rooms or Online Arcade',()=>{
  const lobby=new Lobby({} as Simulation,{} as Store);
  const messages:ServerMessage[]=[];
  const client={user:{id:1,name:'Review'},roomId:null,ws:{OPEN:1,readyState:1,
    send:(text:string)=>messages.push(JSON.parse(text))}} as unknown as Client;
  for(const arcade of [false,true]){
    client.arcade=arcade;
    for(const text of ['null','false','0','"chat"','[]','{}','{"t":null}','{"t":1}','{']){
      assert.doesNotThrow(()=>lobby.message(client,Buffer.from(text),false));
      assert.equal(messages.at(-1)?.t,'error');
    }
  }
  client.arcade=false;
  lobby.message(client,Buffer.from('{"t":"leaveRoom"}'),false);
});

test('ordinary lobby invites admit a driver or spectator and expire with the room',()=>{
  let nextId=0;
  const sim={courseAllowed:()=>true,maxHumans:()=>2,carModels:()=>2,
    classCar:(cls:number,model:number)=>model===0?cls:cls===1 && model===1?2:-1,
    carModel:(variant:number)=>variant===2?1:0,
    carAutomatic:(variant:number)=>variant!==1,
    carAllowed:(cls:number,variant:number)=>variant===cls || (cls===1 && variant===2),
  } as unknown as Simulation;
  const lobby=new Lobby(sim,{createRoom:()=>++nextId} as unknown as Store);
  function player(id:number){
    const messages:ServerMessage[]=[];
    const client={user:{id,name:String(id)},roomId:null,ws:{OPEN:1,readyState:1,
      send:(text:string)=>messages.push(JSON.parse(text))}} as unknown as Client;
    const request=(message:unknown)=>lobby.message(client,Buffer.from(JSON.stringify(message)),false);
    return {client,messages,request};
  }
  const host=player(1),guest=player(2),viewer=player(3);
  host.request({t:'quickRoom'});
  const info=host.messages.findLast(m=>m.t==='room');
  assert(info?.t==='room' && info.room?.inviteCode);
  const code=info.room.inviteCode;
  assert.match(code,/^[A-Z2-9]{6}$/);
  guest.request({t:'quickRoom'});
  const previous=guest.client.roomId;
  for(const bad of [null,0,'BAD','AA0AA1','ABCDEFG']){
    guest.request({t:'joinByCode',code:bad});
    assert.equal(guest.messages.at(-1)?.t,'error');
    assert.equal(guest.client.roomId,previous);
  }
  guest.request({t:'joinByCode',code:code.toLowerCase()});
  assert.equal(guest.client.roomId,host.client.roomId);
  const joined=guest.messages.at(-1);
  assert(joined?.t==='room' && joined.room?.members.find(m=>m.userId===2)?.spectator===false);
  guest.request({t:'setCar',variant:0,manual:false,tire:4});
  const setup=host.messages.findLast(m=>m.t==='room');
  assert(setup?.t==='room' && setup.room?.members.find(m=>m.userId===2)?.tire===4);
  guest.request({t:'setCar',variant:0,manual:true});
  const legacy=host.messages.findLast(m=>m.t==='room');
  assert(legacy?.t==='room' && legacy.room?.members.find(m=>m.userId===2)?.tire===4);
  for(const tire of [-1,5,1.5,null,'2']){
    guest.request({t:'setCar',variant:0,manual:false,tire});
    assert.equal(guest.messages.at(-1)?.t,'error');
  }
  const rules=info.room.settings;
  host.request({t:'updateRoom',settings:{...rules,classIndex:1}});
  const upgraded=host.messages.findLast(m=>m.t==='room');
  assert(upgraded?.t==='room' && upgraded.room);
  assert(upgraded.room.members.every(m=>m.variant===1 && m.manual && m.ready===m.host));
  assert.equal(upgraded.room.members.find(m=>m.userId===2)?.tire,4);
  guest.request({t:'setCar',variant:2,manual:false,tire:2});
  host.request({t:'updateRoom',settings:rules});
  const downgraded=host.messages.findLast(m=>m.t==='room');
  assert(downgraded?.t==='room' && downgraded.room);
  const replacement=downgraded.room.members.find(m=>m.userId===2);
  assert(replacement && replacement.variant===0 && !replacement.manual && replacement.tire===2);
  viewer.request({t:'joinByCode',code});
  const state=viewer.messages.at(-1);
  assert(state?.t==='room' && state.room?.members.find(m=>m.userId===3)?.spectator);
  host.request({t:'closeRoom',roomId:host.client.roomId});
  guest.request({t:'joinByCode',code});
  assert.equal(guest.messages.at(-1)?.t,'error');
  assert.equal(guest.client.roomId,null);
});
