import {readFileSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
import {dirname,join} from 'node:path';
const [frontend,manager,helper,store,manifest,digest] = process.argv.slice(2);
const host = new URL('./native-host.node.mjs',pathToFileURL(frontend));
const {compileNativeNodeMain} = await import(host);
const source = readFileSync(join(dirname(manifest),'main.atto'),'utf8');
const guest = compileNativeNodeMain(source,{
  mode:'project',profile:'regular',package:'archive',symbol:'roundtrip_blocking',
  signature:'i64,i64->i64',manager,helper,store,manifest,digest,timeoutMs:15000
});
console.log(String(await guest.main()));
