#!/usr/bin/env node
// Compares what live general actors do while they wait to change their code with
// the shared rules, atto-common-source stdlib/core/deploy_upgrade.atto:
// upgrade_wait and upgrade_send (atto-spec chapter 27, rules 10 to 13 and 19).
// The rules are compiled by the same compiler. A difference that is not in
// `known` means that the runtime or the rules changed without the other.
//
//   node tests/general_actor_upgrade_rules_v1.mjs --compiler PATH --common PATH [--sanitize 1] [--carriers 1,2,8]
//   --common   checkout of atto-common-source
//   --only TEXT   only the situations with TEXT in their name
import assert from 'node:assert/strict';
import { readFileSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { change, image, option, program, root, run, Running, sanitize, work } from './general_actor_harness_v1.mjs';

const SWITCH = 0, WAIT = 1, STAY = 2, CANCEL = 3;
const ADMIT = 0, FULL = 1, CLOSED = 2;
const LIMIT = 300; // milliseconds, where the time is to run out
const LONG = 2500; // a receive that must not end before the runtime has decided

const common = resolve(option('common'));
const programs = join(root, 'tests/fixtures/general-actor-upgrade-v1');
const source = (name) => readFileSync(join(programs, `${name}.atto`), 'utf8');
const counter = change(source('v1'), ['ms: 300', `ms: ${LONG}`]);
const desk = change(source('desk-v1'), ['ms: 1500', `ms: ${LONG}`], ['ms: 400, text: "slow"', `ms: ${LONG}, text: "slow"`]);
const store = change(source('store-v1'), ['ms: 3000', `ms: ${LONG}`]);
const nextDesk = change(desk, ['desk1', 'desk2'], ['till1', 'till2']);

const pause = (ms) => new Promise((next) => setTimeout(next, ms));
const count = (app, line) => app.lines.filter((each) => each === line).length;
const queued = async (app, type, messages) => { while ((await app.actor(type)).queued < messages) await pause(5); };

// What the runtime decides for a published change, as an answer of upgrade_wait.
// `ended` tells whether the old work has ended by itself. A receive takes LONG,
// so the decision and that end are far apart, whichever comes first.
async function decision(app, type, next, ended) {
  const { id, generation } = await app.actor(type), from = performance.now();
  await app.done(`publish ${id} ${next} ${generation}`, `ok generation=${generation + 1}`);
  const actor = await app.adopted(type, generation + 1), took = performance.now() - from;
  // Output and answers come through two pipes.
  await pause(50);
  const late = new RegExp(`^actor ${type} changes its code late: receives cancelled=(\\d+) messages lost=(\\d+)$`, 'm').exec(app.errors);
  if (actor.failed !== undefined) {
    assert.equal(actor.failed, generation + 1);
    assert(!ended() && !late, 'the actor stayed for another reason');
    return { answer: STAY, took };
  }
  assert.equal(actor.image, next);
  if (late) return { answer: CANCEL, took, cancelled: Number(late[1]), lost: Number(late[2]) };
  return { answer: ended() ? WAIT : SWITCH, took };
}

// Situations of a waiting actor. Each makes `old` messages that only the old
// code reads and `running` suspended receives, and is run in time and, if it
// holds the actor up, out of time under both policies.
const situations = {
  'other state, idle': { program: 'store', type: 'Store', next: 'store2', old: 0, running: 0, lines: [] },
  'other state, one receive': { program: 'store', type: 'Store', next: 'store2', old: 0, running: 1, lines: ['long'], waits: 'v1 waits', ends: 'v1 wakes' },
  'other state, two receives': { program: 'store', type: 'Store', next: 'store2', old: 0, running: 2, lines: ['long', 'long'], waits: 'v1 waits', ends: 'v1 wakes' },
  'old mail, one message': { program: 'desk', type: 'Desk', next: 'deskNoOld', old: 1, running: 1, lines: ['long', 'gone', 'quiet'], waits: 'desk1 waits', ends: 'desk1 wakes', queued: 2 },
  'old mail, two messages': { program: 'desk', type: 'Desk', next: 'deskNoOld', old: 2, running: 1, lines: ['long', 'gone', 'quiet', 'bye'], waits: 'desk1 waits', ends: 'desk1 wakes', queued: 3 },
  'same state, idle': { program: 'counter', type: 'Counter', next: 'counter2', old: 0, running: 0, lines: [] },
  'same state, one receive': { program: 'counter', type: 'Counter', next: 'counter2', old: 0, running: 1, lines: ['slow'], waits: 'v1 waits', ends: 'v1 wakes' },
  'same state, two receives': { program: 'counter', type: 'Counter', next: 'counter2', old: 0, running: 2, lines: ['slow', 'slow'], waits: 'v1 waits', ends: 'v1 wakes' },
  'same state, one receive of a serial actor': { program: 'desk', type: 'Desk', next: 'desk2', old: 0, running: 1, lines: ['long'], waits: 'desk1 waits', ends: 'desk1 wakes' },
};
// Where this runtime does not do what the rules say. If the state fields are the
// same, it changes the code at once and does not wait for suspended receives.
// Rule 13 forbids what follows from it: see 'old and new code at the same time'.
// Remove an entry when the runtime follows the rule.
const known = new Map([
  ['same state, one receive', SWITCH],
  ['same state, two receives', SWITCH],
  ['same state, one receive of a serial actor', SWITCH],
]);

async function compare(name, { old, running, type, next, lines, waits, ends, queued: waiting }, late, cancel, rule, app, images) {
  const id = await app.load(images[next]);
  for (const line of lines) app.send(line);
  await app.until('the receives did not start', () => count(app, waits) === running);
  if (waiting) await queued(app, type, waiting);
  const seen = await decision(app, type, id, () => running > 0 && count(app, ends) > 0);
  const expected = rule.wait(old, running, late, cancel);
  if (known.has(name)) {
    assert.notEqual(known.get(name), expected, 'this is no difference');
    assert.equal(seen.answer, known.get(name), `the runtime answers ${seen.answer}. If it follows the rule now, remove "${name}" from known`);
  } else {
    assert.equal(seen.answer, expected, `the runtime answers ${seen.answer}, upgrade_wait answers ${expected}`);
    if (late && running) assert(seen.took >= LIMIT, `decided after ${seen.took} ms, before the limit`);
    // Receives are cancelled only if the state changes, so here none is.
    if (seen.answer === CANCEL) assert.deepEqual([seen.cancelled, seen.lost], [type === 'Store' ? running : 0, old]);
  }
  await app.finish();
}

// A message that is sent while the actor waits. The sender's code decides which
// type the message has, so the desk changes its code between the sends.
const sends = {
  async 'a send that both versions read, or only the old one'(app, images, rule) {
    const id = await app.load(images.deskNoOld), { id: to } = await app.actor('Desk');
    for (const line of ['long', 'gone']) app.send(line);
    await queued(app, 'Desk', 1);
    await app.done(`publish ${to} ${id} 1`, 'ok generation=2');
    app.send('quiet');
    app.send('late');
    const answer = await app.until('no answer to a send', () => app.lines.find((line) => line.startsWith('main ')));
    const { adopted, queued: waiting } = await app.actor('Desk');
    assert.equal(adopted, 1, 'the desk did not wait');
    assert.equal(rule.send(true, true), ADMIT);
    assert.equal(waiting, 2, 'the message that both versions read was not admitted');
    assert.equal(kind(answer), rule.send(true, false), answer);
    // An admitted message is handled.
    await app.line('desk2 quiet');
    await app.finish();
  },
  async 'a send that only the new version reads, or neither'(app, images, rule) {
    const { id: from } = await app.actor('Desk'), { id: to } = await app.actor('Till');
    const next = await app.load(images.tillField), other = await app.load(images.tillType);
    for (const line of ['slow sale', 'sale']) app.send(line);
    await queued(app, 'Till', 1);
    await app.done(`publish ${to} ${next} 1`, 'ok generation=2');
    const told = () => app.lines.filter((line) => /^desk\d (FULL|CLOSED): /.test(line));
    const cases = [[1, true, false], [next, false, true], [other, false, false]];
    let generation = 1;
    for (const [at, [code, oldReads, newReads]] of cases.entries()) {
      if (code !== 1) {
        await app.done(`publish ${from} ${code} ${generation}`, `ok generation=${++generation}`);
        await app.adopted('Desk', generation);
      }
      app.send('sale');
      await app.until('no answer to a send', () => told().length > at);
      assert.equal((await app.actor('Till')).adopted, 1, 'the till did not wait');
      assert.equal(kind(told()[at]), rule.send(oldReads, newReads), told()[at]);
    }
    await app.finish();
  },
};
const kind = (line) => line.includes(' FULL: ') ? FULL : line.includes(' CLOSED: ') ? CLOSED : assert.fail(line);

// What the entries of `known` lead to: a receive of the new code runs and ends
// while one of the old code is suspended, on the same actor.
async function overlap(app, images) {
  const id = await app.load(images.counter2), { id: actor } = await app.actor('Counter');
  app.send('slow'); await app.line('v1 waits');
  await app.done(`publish ${actor} ${id} 1`, 'ok generation=2');
  await app.adopted('Counter', 2);
  app.send('add'); await app.line('log1 v2 none 10');
  await app.line('v1 wakes');
  assert(app.lines.indexOf('log1 v2 none 10') < app.lines.indexOf('v1 wakes'),
    'the new code waited for the old receive. If the runtime follows rule 13 now, remove this and the entries of known');
  // A serial actor changes as early, but starts nothing before the receive ends.
  await app.finish();
}
async function serial(app, images) {
  const id = await app.load(images.desk2), { id: actor } = await app.actor('Desk');
  app.send('long'); await app.line('desk1 waits');
  await app.done(`publish ${actor} ${id} 1`, 'ok generation=2');
  await app.adopted('Desk', 2);
  app.send('add'); await app.line('desk2 add 7!');
  assert.deepEqual(app.lines.filter((line) => line.startsWith('desk')), ['desk1 waits', 'desk1 wakes', 'desk2 add 7!']);
  await app.finish();
}

try {
  const shared = readFileSync(join(common, 'stdlib/core/deploy_upgrade.atto'), 'utf8');
  const published = readFileSync(join(common, 'contracts/v1/hot-deploy/upgrade-wait-vectors-v1.txt'), 'utf8')
    .split('\n').filter((line) => line && !line.startsWith('#'));
  const rulesBinary = await program('rules', `${shared}\n${source('wait-rules')}`); // also compiles the runtime that the others share
  const { stdout } = await run(rulesBinary, ['--']);
  const rows = stdout.trimEnd().split('\n');
  assert.deepEqual(rows, published, 'the compiled rules differ from the published answers');
  const table = new Map(rows.map((row) => [row.slice(0, row.lastIndexOf(' ')), Number(row.slice(row.lastIndexOf(' ') + 1))]));
  const ask = (row) => table.get(row) ?? assert.fail(`no answer for: ${row}`);
  const rule = {
    wait: (old, running, late, cancel) => ask(`wait ${old} ${running} ${late ? 5 : 0} 5 ${Number(cancel)}`),
    send: (oldReads, newReads) => ask(`send ${Number(oldReads)} ${Number(newReads)}`),
  };

  const binaries = Object.fromEntries(await Promise.all(Object.entries({ counter, desk, store }).map(async ([name, text]) => [name, await program(name, text)])));
  const images = Object.fromEntries(await Promise.all(Object.entries({
    counter2: source('v2'), store2: source('store-v2'), desk2: nextDesk,
    deskNoOld: change(nextDesk, ['Old { text: String }, ', ''], ['      on Old { text } -> { stdio.println("desk2 old " + text); }\n', ''],
      ['desk.send(Step.Old { text: text })', 'desk.send(Step.Quiet)']),
    tillField: change(nextDesk, ['pub val int scale;', 'pub val int digits;'], ['cost.scale', 'cost.digits']),
    tillType: change(nextDesk, ['desk2', 'desk3'], ['pub val int scale;', 'pub val bool scale;'], ['to_string(mail.value.cost.scale)', '(mail.value.cost.scale ? "yes" : "no")'], ['new Money(5, 2)', 'new Money(5, true)']),
  }).map(async ([name, text]) => [name, await image(name, text)])));

  const drain = (ms, cancel) => ['--actor-drain-ms', String(ms), '--actor-drain-policy', cancel ? 'cancel' : 'roll-back'];
  const tests = [];
  for (const [name, situation] of Object.entries(situations))
    for (const late of situation.running && !known.has(name) ? [false, true] : [false])
      for (const cancel of [false, true])
        tests.push([`${name}, ${late ? 'late' : 'in time'}, ${cancel ? 'cancel' : 'roll back'}`, situation.program, drain(late ? LIMIT : 30000, cancel),
          (app) => compare(name, situation, late, cancel, rule, app, images)]);
  for (const [name, body] of Object.entries(sends)) tests.push([name, 'desk', [], (app) => body(app, images, rule)]);
  tests.push(['old and new code at the same time', 'counter', [], (app) => overlap(app, images)]);
  tests.push(['a serial actor starts nothing before the old receive ends', 'desk', [], (app) => serial(app, images)]);

  const carriers = option('carriers', '1,2,8').split(','), only = option('only', '');
  const cases = carriers.flatMap((threads) => tests.filter(([name]) => name.includes(only)).map((each) => [threads, ...each]));
  const total = cases.length, failures = [];
  assert(total, `no situation is called "${only}"`);
  await Promise.all(Array.from({ length: 16 }, async () => {
    for (let next; (next = cases.shift());) {
      const [threads, name, binary, options, body] = next, app = new Running(binaries[binary], threads, options);
      try {
        await app.line('ready');
        await body(app);
      } catch (error) {
        app.child.kill('SIGKILL');
        failures.push(`${name}, on ${threads} carriers: ${error.message}\n${app.lines.slice(-12).join('\n')}\n${app.errors}`);
      }
    }
  }));
  if (failures.length) throw new Error(`${failures.length} of ${total} differ\n\n${failures.join('\n')}`);
  console.log(`ATTO_GENERAL_ACTOR_UPGRADE_RULES_PASS rows=${rows.length} runs=${total} known_differences=${known.size} carriers=${carriers} sanitized=${sanitize}`);
} catch (error) {
  console.error(error.stderr?.toString() || error.stack);
  process.exitCode = 1;
} finally {
  if (option('keep')) console.error(`kept ${work}`);
  else rmSync(work, { recursive: true });
}
process.exit();
