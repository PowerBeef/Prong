const L=require('./lib.cjs');(async()=>{const s=await L.serve(L.light()),b=await L.launch(),c=await b.newContext(L.phone.landscape),p=await c.newPage();
await p.goto('http://localhost:8123/');await p.tap('#play');await p.waitForFunction(()=>Player.running&&Player.stat,null,{timeout:60000});await p.waitForTimeout(1500);
await p.evaluate(()=>{const no=()=>{throw new DOMException('The I/O read operation failed.','NotReadableError')};Blob.prototype.stream=no;Blob.prototype.arrayBuffer=async()=>no()});
await p.evaluate(()=>leave());await p.waitForTimeout(500);console.log('message: "'+await p.textContent('#toast')+'"  button:',await p.textContent('#play'));await p.screenshot({path:L.out+'/repro.png'});process.exit(0)})().catch(e=>{console.log(String(e).slice(0,300));process.exit(1)})
