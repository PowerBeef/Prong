const L=require('./lib.cjs');(async()=>{const s=await L.serve(L.light()),b=await L.launch(),c=await b.newContext(L.phone.landscape),p=await c.newPage();
await p.goto('http://localhost:8123/');
// what the game that came with Prong before has left behind goes away
await p.evaluate(async()=>{await Store.put('states','demo:auto',{data:new Uint8Array(9)});await Store.put('kv','code:demo',{core:'old',data:new Uint8Array(9)})});await p.reload();
await p.waitForFunction(async()=>!(await Store.keys('states')).includes('demo:auto')&&!(await Store.get('kv','code:demo')),null,{timeout:20000});console.log('nothing is left of the old built-in game');
await p.tap('#play');await p.waitForFunction(()=>Player.running&&Player.stat,null,{timeout:60000});await p.waitForTimeout(1500);
await p.evaluate(()=>{const no=()=>{throw new DOMException('The I/O read operation failed.','NotReadableError')};Blob.prototype.stream=no;Blob.prototype.arrayBuffer=async()=>no()});
await p.evaluate(()=>leave());await p.waitForTimeout(500);console.log('message: "'+await p.textContent('#toast')+'"  button:',await p.textContent('#play'));await p.screenshot({path:L.out+'/repro.png'});process.exit(0)})().catch(e=>{console.log(String(e).slice(0,300));process.exit(1)})
