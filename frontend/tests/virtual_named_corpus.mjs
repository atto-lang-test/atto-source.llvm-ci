// node tests/virtual_named_corpus.mjs <path-to-named-overloads-v1.json>
// atto-lang/atto-platform-conformance@22344e72f28f5d0d0d4ca05d33184eaa4bb5f328
// Optionally set ATTO_STRUCT_CC=gcc for native execution and call-order traces.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { lstatSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, join } from 'node:path';
import { runInNewContext } from 'node:vm';

const file = process.argv[2];
assert.ok(file && process.argv.length === 3 && lstatSync(file).isFile(), 'expected named-overloads-v1.json');
const raw = readFileSync(file);
assert.equal(createHash('sha256').update(raw).digest('hex'),
    '6c4fb9f00e52b7322347efbadab8e489c51938b5957e0065bffa341a137def38');
const {cases, profile} = JSON.parse(raw);
assert.equal(profile, 'struct-named-overloads-v1');
assert.equal(cases.length, 46);
assert.equal(new Set(cases.map(t => t.id)).size, 46);
const attoc = process.env.ATTOC || './target/debug/attoc';
const cc = process.env.ATTO_STRUCT_CC;
const reasons = new Map([
    ['argument type', ['E_TYPE', /argument type mismatch/]],
    ['missing argument', ['E_ARITY', /missing argument/]],
    ['duplicate argument', ['E_DUPLICATE', /duplicate argument/]],
    ['unknown label', ['E_ARGUMENT_LABEL', /unknown label/]],
    ['positional after named', ['E_SYNTAX', /positional after named/]],
    ['ambiguous overload', ['E_AMBIGUOUS', /ambiguous/]],
    ['inconsistent labels', ['E_ARGUMENT_LABEL', /inconsistent labels/]],
]);

function run(program, args, status = 0) {
    const r = spawnSync(program, args, {encoding:'utf8', timeout:30000, killSignal:'SIGKILL'});
    assert.ifError(r.error);
    assert.equal(r.signal, null, r.stderr);
    assert.equal(r.status, status, args.join(' ') + ': ' + r.stderr);
    assert.equal(r.stdout, '');
    return r.stderr.trimEnd();
}

const work = mkdtempSync(join(tmpdir(), 'atto-named-'));
function wasm({id, source, expect, result, reason}) {
    assert.match(id, /^[a-z-]+$/);
    const input = join(work, id + '.atto');
    const output = join(work, id + '.wasm');
    writeFileSync(input, source, {flag:'wx'});
    const stderr = run(attoc, [input, '-o', output], expect === 'reject' ? 1 : 0);
    if (expect === 'reject') {
        assert.throws(() => lstatSync(output), {code:'ENOENT'}, id);
        assert.ok(stderr.startsWith(input + ':'), stderr);
        const d = stderr.slice(input.length + 1).match(/^\d+:\d+: (E_[A-Z_]+): (.+)$/);
        const [code, message] = reasons.get(reason);
        assert.equal(d?.[1], code, id + ': ' + stderr);
        assert.match(d[2], message, id);
        return;
    }
    const module = new WebAssembly.Module(readFileSync(output));
    assert.deepEqual(WebAssembly.Module.imports(module), [], id);
    const {main, panic_code} = new WebAssembly.Instance(module).exports;
    const execute = () => runInNewContext('main()', {main}, {timeout:5000});
    if (expect === 'overflow') {
        assert.throws(execute, e => e.name === 'RuntimeError', id);
        assert.equal(panic_code.value, 1, id);
    } else {
        assert.equal(expect, 'return');
        assert.equal(execute(), BigInt(result), id);
        assert.equal(panic_code.value, 0, id);
    }
    return input;
}

// With instrumentation, the compiler records entry into each arithmetic
// helper. Distinct add/sub marker expressions expose duplicate, elided or
// reordered evaluations even when a callee ignores its second parameter.
function native(input, expected, trace = false) {
    const source = input + '.c';
    run(attoc, ['--emit=struct-native-c', input, '-o', source]);
    const harness = input + '-host.c';
    writeFileSync(harness, `#include <stdlib.h>
#include "${basename(input)}.c"
_Noreturn void atto_panic(int32_t code) { (void)code; abort(); }
static unsigned calls = 0;
${trace ? `__attribute__((no_instrument_function))
void __cyg_profile_func_enter(void *f, void *caller) {
    (void)caller;
    if (f == (void*)add64 || f == (void*)sub64) {
        if (calls >= 2 || f != (calls ? (void*)sub64 : (void*)add64)) abort();
        ++calls;
    }
}
__attribute__((no_instrument_function))
void __cyg_profile_func_exit(void *f, void *caller) { (void)f; (void)caller; }` : ''}
int main(void) { return atto_guest_main() == ${expected}LL && calls == ${trace ? 2 : 0} ? 0 : 1; }
`, {flag:'wx'});
    for (const opt of trace ? ['-O0','-O2'] : ['-O2']) {
        const binary = input + opt;
        run(cc, ['-std=gnu11', opt, ...(trace ? ['-finstrument-functions','-fno-inline'] : []),
            harness, '-o', binary]);
        run(binary, []);
    }
}

try {
    let returned = 0, rejected = 0;
    for (const test of cases) {
        const input = wasm(test);
        if (test.expect === 'reject') rejected++;
        else {
            returned++;
            if (cc) native(input, test.result);
        }
    }
    assert.deepEqual([returned, rejected], [26,20]);
    for (const method of [false, true]) {
        const base = method ? 'method' : 'ctor';
        const make = first => {
            const args = 'y: ' + first + ', x: 43 - 1';
            const body = method
                ? 'constructor() { self.n = 0; } mtd pick(int x, int y): int { return x; }'
                : 'constructor(int x, int y) { self.n = x; }';
            const call = method ? 'A::make(); return a.pick(' + args + ')' : 'A::make(' + args + '); return a.n';
            return 'define struct A { int n; } with { ' + body + ' } fnc main(): int { const A a = ' + call + '; }';
        };
        wasm({id:base+'-unused-trap', source:make('9223372036854775807 + 1'), expect:'overflow'});
        const input = wasm({id:base+'-order', source:make('4 + 9'), expect:'return', result:42});
        if (cc) native(input, 42, true);
    }
    console.log('PASS named construction: 26 Wasm results, 20 diagnostic checks, 4 evaluation probes');
    if (cc) console.log('PASS 26 native results and 4 lexical order traces');
} finally {
    rmSync(work, {recursive:true, force:true});
}
