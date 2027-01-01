#!/usr/bin/env node
// Measures how long a live general actor keeps a message waiting while it gets new code.
//
//   node tests/general_actor_upgrade_pause_v1.mjs --compiler PATH [--emit MODE] [--rounds 300]
//
// Each round asks the operator for something and sends the actor one message right behind it. Times run from that
// moment to the line that the actor prints, so they include two pipes and this program. The first row has the same
// round with a question that changes nothing; what the other rows add to it is the pause. This is a measurement and
// not a test: it only fails if an upgrade or a message does.
import assert from 'node:assert/strict';
import { readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { change, image, option, program, root, Running, work } from './general_actor_harness_v1.mjs';

const rounds = Number(option('rounds', '300'));
assert(rounds >= 10, '--rounds needs at least 10');
const read = (name) => readFileSync(join(root, 'tests/fixtures/general-actor-upgrade-v1', `${name}.atto`), 'utf8');
// The title makes the state large and is not printed. Every label message doubles it.
const store = change(read('store-v1'), ['set s.title <- text;', 'set s.title <- s.title + s.title;'],
  ['    val title = self.handle_state(critical-read |s| -> s.title);\n', ''], ['"v1 " + title + " "', '"v1 "']);
const sameState = change(store, ['"v1 "', '"v2 "']);
// The block copies the title and makes the other fields anew.
const otherState = change(read('store-v2'),
  ['    val label = self.handle_state(critical-read |s| -> s.label);\n', ''], ['"v2 " + label + " "', '"v2 "']);

const [binary, same, other] = await Promise.all([program('pause', store), image('same', sameState), image('other', otherState)]);
const cases = [
  ['no upgrade', undefined, 0],
  ['new code, same state', same, 0],
  ['migration, 4 bytes of text', other, 0],
  ['migration, 1 MiB of text', other, 18],
  ['migration, 8 MiB of text', other, 21],
];
const at = (sorted, share) => sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * share))];
let usual;
console.log(`${'microseconds'.padEnd(30)}${['median', 'p99', 'max', 'added (median)'].map((title) => title.padStart(16)).join('')}`);
for (const [name, next, doublings] of cases) {
  const app = new Running(binary, '2');
  await app.line('ready');
  const answer = async (line) => {
    const before = app.lines.length;
    app.send(line);
    return app.until('no answer', () => app.lines.slice(before).find((text) => /^v[12] /.test(text)));
  };
  for (let i = 0; i < doublings; ++i) await answer('double');
  const id = next && await app.load(next), { id: actor } = await app.actor('Store');
  const times = [];
  for (let round = 0; round < rounds + 20; ++round) {
    const began = process.hrtime.bigint();
    const asked = app.ask(next ? `publish ${actor} ${round % 2 ? 1 : id} ${round + 1}` : 'images');
    const line = await answer('show');
    const took = Number(process.hrtime.bigint() - began) / 1000;
    assert.match((await asked).at(-1), /^ok/);
    if (next) {
      // The message may have been first. It then waited for nothing and does not count.
      const { adopted, failed } = await app.adopted('Store', round + 2);
      assert(adopted && !failed);
      if (line.startsWith(round % 2 ? 'v2' : 'v1')) continue;
    }
    if (round >= 20) times.push(took);
  }
  await app.finish();
  assert(times.length > rounds / 4, `${name}: only ${times.length} messages met the upgrade`);
  times.sort((a, b) => a - b);
  usual ??= at(times, 0.5);
  const row = [at(times, 0.5), at(times, 0.99), times.at(-1), at(times, 0.5) - usual];
  console.log(name.padEnd(30) + row.map((value) => value.toFixed(0).padStart(16)).join('') + `   ${times.length} rounds`);
}
rmSync(work, { recursive: true });
