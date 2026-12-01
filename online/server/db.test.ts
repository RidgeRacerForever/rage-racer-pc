import {test} from 'node:test';
import assert from 'node:assert/strict';
import {Store} from './db.ts';

// SQLite stays synchronous; expensive password derivation must yield to race timers.
test('account hashing yields and preserves password and session behavior',async()=>{
  const store=new Store(':memory:');
  let finished=false;
  const creation=store.createUser('Racer','correct').then(user=>{finished=true;return user;});
  await new Promise<void>(resolve=>setImmediate(resolve));
  assert.equal(finished,false,'password derivation must not block the event loop');
  const user=await creation;assert(user);
  assert.equal(await store.createUser('racer','other'),null);
  assert.equal(await store.verifyUser('Racer','wrong'),null);
  assert.equal((await store.verifyUser('racer','correct'))?.id,user.id);
  assert.equal(store.sessionUser(store.createSession(user.id))?.id,user.id);
  await store.ensureUser('Racer','replacement',true);
  assert.equal(await store.verifyUser('Racer','correct'),null);
  assert.equal((await store.verifyUser('Racer','replacement'))?.admin,true);
});

test('guests cannot log in with a password; claiming preserves their identity and session',async()=>{
  const store=new Store(':memory:');
  const guest=store.createGuest('Guest');
  assert(guest.guest);
  const token=store.createSession(guest.id);
  assert.equal(await store.verifyUser(guest.name,''),null);
  assert.equal(await store.verifyUser(guest.name,'anything'),null);
  const claimed=await store.claimGuest(guest.id,'Owner','secret');
  assert(claimed&&claimed!=='taken');assert.equal(claimed.id,guest.id);assert.equal(claimed.guest,false);
  assert.equal(store.sessionUser(token)?.guest,false);
  assert.equal((await store.verifyUser('Owner','secret'))?.id,guest.id);
  assert.equal(await store.claimGuest(guest.id,'Other','other'),null);
  const next=store.createGuest('Next');
  assert.equal(await store.claimGuest(next.id,'Owner','secret'),'taken');
  assert.equal(store.sessionUser(store.createSession(next.id))?.guest,true);
});
