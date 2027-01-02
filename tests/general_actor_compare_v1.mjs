#!/usr/bin/env node
// Compares new versions of an actor with the running one on live messages
// (atto-spec, proposals/actor-version-comparison-v1.md). Takes the options of
// general_actor_upgrade_v1.mjs.
import assert from 'node:assert/strict';
import { readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { change, image, option, program, root, Running, sanitize, work } from './general_actor_harness_v1.mjs';

const bank = readFileSync(join(root, 'tests/fixtures/general-actor-compare-v1/bank-v1.atto'), 'utf8');
const add = 'set s.total <- s.total + by; set s.orders <- s.orders + 1;';
const says = 'log.send(title + " " + to_string(total));';
// The total in cents, and a new field.
const cents = change(bank, ['    let int total = 0;', '    let String note = "new";\n    let int cents = 0;'],
  [add, 'set s.cents <- s.cents + by * 100; set s.orders <- s.orders + 1;'], ['|s| -> s.total', '|s| -> Integer.div_trunc(s.cents, 100)'],
  ['  init(', `  upgrade from (ActorRef<Log> log, int total, int orders, String title) as |old, s| -> {
    s.cents = old.total * 100 + Integer.div_trunc(0, old.total - 42);
  }
  init(`]);
const sources = {
  same: change(bank, [add, 'set s.orders <- 1 + s.orders; set s.total <- by + s.total;']),
  // Another state after an add of 40, which no message shows.
  miscounts: change(bank, [add, 'set s.total <- s.total + by; set s.orders <- s.orders + 1 + Integer.div_trunc(by, 40);']),
  says: change(bank, [says, 'log.send(title + ": " + to_string(total));']),
  saysTwice: change(bank, [says, `${says}\n    ${says}`]),
  fails: change(bank, [add, `${add} if by == 40 do panic! new Error("too much"); fi`]),
  repaired: change(bank, ['on Refuse -> { panic! new Error("refused"); }', 'on Refuse -> { }']),
  // Its upgrade fails for a total of 42.
  cents,
  centsWrong: change(cents, ['s.cents + by * 100', 's.cents + by * 10']),
};
const counts = { compared: 0, same: 0, state: 0, messages: 0, failed: 0, repaired: 0, left_out: 0 };
async function comparison(app) {
  const line = (await app.ask('comparisons')).find((each) => each.startsWith('comparison '));
  return line && Object.fromEntries(line.split(' ').slice(1, -1).map((field) => field.split('=')).map(([key, value]) => [key, key === 'first_state' ? value : Number(value)]));
}
// The counts once so many receives were compared.
async function compared(app, number, expected) {
  let now;
  for (const limit = Date.now() + 30000; (now = await comparison(app)).compared < number;) assert(Date.now() < limit, JSON.stringify(now));
  const { candidate, wanted, first_state, ...rest } = now;
  assert.deepEqual(rest, { ...counts, compared: number, ...expected });
  return { candidate, wanted, first_state };
}
async function start(app, source, wanted = 100, every = 1) {
  const id = await app.load(source);
  await app.done(`compare ${id} ${wanted} ${every} Bank`, 'ok');
  return id;
}
// What the program itself wrote after "ready".
const wrote = (app) => app.lines.slice(app.lines.indexOf('ready') + 1);
async function tell(app, answer, ...lines) { for (const line of lines) app.send(line); await app.line(answer); }

const scenarios = {
  async 'the same behavior'(app, images) {
    await start(app, images.same);
    await tell(app, 'hello 42', 'add', 'add', 'add40', 'hello');
    await compared(app, 4, { same: 4 });
    await app.finish();
    assert.deepEqual(wrote(app), ['none 1', 'none 2', 'none 42', 'hello 42']);
    assert.equal(app.errors, '');
  },
  // The difference is counted once: the next comparison starts from the running state again.
  async 'another state'(app, images) {
    await start(app, images.miscounts);
    await tell(app, 'none 42', 'add', 'add40', 'add');
    const { first_state } = await compared(app, 3, { same: 2, state: 1 });
    assert.equal(first_state, 'orders');
    await app.finish();
  },
  async 'another message'(app, images) {
    await start(app, images.says);
    await tell(app, 'none 2', 'add', 'add');
    await compared(app, 2, { messages: 2 });
    await start(app, images.saysTwice); // replaces the other one
    await tell(app, 'none 3', 'add');
    await compared(app, 1, { messages: 1 });
    await app.finish();
    assert.deepEqual(wrote(app), ['none 1', 'none 2', 'none 3']);
  },
  async 'only the new version fails'(app, images) {
    await start(app, images.fails);
    await tell(app, 'none 42', 'add', 'add40', 'add');
    await compared(app, 3, { same: 2, failed: 1 });
    await app.finish();
    assert.equal(app.errors, ''); // the failure of a hidden copy is nobody's
  },
  async 'only the running version fails'(app, images) {
    await start(app, images.repaired);
    await tell(app, 'none 2', 'add', 'refuse', 'add');
    await compared(app, 3, { same: 2, repaired: 1 });
    await start(app, images.same);
    await tell(app, 'none 3', 'refuse', 'add');
    await compared(app, 2, { same: 2 }); // both fail
    await app.finish();
    assert.equal(app.errors.split('restarted').length, 3, app.errors);
  },
  async 'another layout of the state'(app, images) {
    await start(app, images.cents);
    await tell(app, 'none 2', 'add', 'add');
    await compared(app, 2, { same: 2 });
    await tell(app, 'none 42', 'add40'); // its state after that cannot be upgraded
    await compared(app, 3, { same: 2, failed: 1 });
    await tell(app, 'none 43', 'add'); // nor the one before this
    await compared(app, 4, { same: 2, failed: 2 });
    await start(app, images.centsWrong);
    await tell(app, 'hello 44', 'add', 'hello');
    await compared(app, 2, { messages: 1, same: 1 });
    await app.finish();
    assert.equal(app.errors, '');
  },
  // A receive that waits is left out, and so is one that runs while it waits.
  async 'a receive that waits'(app, images) {
    await start(app, images.same, 2);
    await tell(app, 'none 1', 'pause', 'add');
    await app.until('the bank still waits', () => wrote(app).length === 2);
    await tell(app, 'none 3', 'add', 'add');
    const { wanted } = await compared(app, 2, { same: 2, left_out: 1 });
    assert.equal(wanted, 2);
    await app.finish();
    assert.deepEqual(wrote(app), ['none 1', 'none 1', 'none 2', 'none 3']);
  },
  async 'one in three, and then no more'(app, images) {
    const id = await start(app, images.same, 2, 3);
    for (let at = 1; at <= 12; ++at) await tell(app, `none ${at}`, 'add');
    await compared(app, 2, { same: 2 });
    assert.equal(await app.leases(id), 0); // a comparison that is over holds nothing
    await app.done(`unload ${id}`, 'ok');
    await compared(app, 2, { same: 2 });
    await app.done('compare-stop Bank', 'ok');
    assert.equal(await comparison(app), undefined);
    await app.done('compare-stop Bank', 'error 7 INVALID_ARGUMENT');
    await app.finish();
  },
  async 'an upgrade ends the comparisons of that actor'(app, images) {
    const id = await start(app, images.miscounts), { id: store } = await app.actor('Bank');
    await tell(app, 'none 1', 'add');
    await compared(app, 1, { same: 1 });
    await app.done(`publish ${store} ${id} 1`, 'ok generation=2');
    await app.adopted('Bank', 2);
    await tell(app, 'none 41', 'add40');
    await compared(app, 1, { same: 1 });
    await app.finish();
  },
  async 'stopped and started while messages arrive'(app, images) {
    const ids = [await app.load(images.same), await app.load(images.cents)];
    for (let at = 1; at <= 2000; ++at) {
      app.send('add');
      if (at > 200) await app.line(`none ${at - 200}`); // its mailbox has room for 512
      if (at % 20 === 0) await app.done(at % 60 ? `compare ${ids[at % 40 / 20]} 1000 1 Bank` : 'compare-stop Bank', 'ok');
    }
    await app.line('none 2000');
    await app.finish();
    assert.deepEqual(wrote(app), Array.from({ length: 2000 }, (_, at) => `none ${at + 1}`));
    assert.equal(app.errors, '');
  },
  async 'refused requests'(app, images) {
    const id = await app.load(images.same);
    for (const request of [`compare ${id} 0 1 Bank`, `compare ${id} 1 0 Bank`, `compare ${id + 9} 1 1 Bank`, `compare ${id} 1 1 Nobody`])
      await app.done(request, 'error 7 INVALID_ARGUMENT');
    await app.finish();
  },
};

try {
  const binary = await program('bank', bank), images = {};
  await Promise.all(Object.entries(sources).map(async ([name, source]) => { images[name] = await image(name, source); }));
  const carriers = option('carriers', '1,4').split(','), only = option('only', '');
  const cases = carriers.flatMap((lanes) => Object.keys(scenarios).filter((name) => name.includes(only)).map((name) => [name, lanes]));
  const total = cases.length, failures = [];
  await Promise.all(Array.from({ length: 4 }, async () => {
    for (let each; (each = cases.shift());) {
      const [name, lanes] = each, app = new Running(binary, lanes);
      try {
        await app.line('ready');
        await scenarios[name](app, images);
      } catch (error) {
        app.child.kill('SIGKILL');
        failures.push(`${name} on ${lanes} carriers: ${error.message}\n${app.lines.slice(-12).join('\n')}\n${app.errors}`);
      }
    }
  }));
  if (failures.length || !total) throw new Error(`${failures.length} of ${total} runs failed\n\n${failures.join('\n\n')}`);
  console.log(`ATTO_GENERAL_ACTOR_COMPARE_PASS runs=${total} carriers=${carriers} sanitized=${sanitize}`);
} catch (error) {
  console.error(error.stderr?.toString() || error.stack);
  process.exitCode = 1;
} finally {
  rmSync(work, { recursive: true });
}
process.exit();
