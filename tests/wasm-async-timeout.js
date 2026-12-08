'use strict';
const ivm = require('isolated-vm');
const assert = require('assert');
const { moduleBytes, runCases } = require('./lib/wasm-async');

async function run(mode) {
	const isolate = new ivm.Isolate({ memoryLimit: 64 });
	try {
		const context = isolate.createContextSync();
		context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes()).copyInto());
		const busy = 'const until = Date.now() + 500; while (Date.now() < until) {}';
		if (mode === 'compile-reaction' || mode === 'sync-entry') {
			const code = `WebAssembly.compile(bytes).then(() => { ${busy} return 42; })`;
			const pending = mode === 'sync-entry'
				? context.evalSync(code, { promise: true, timeout: 100 })
				: context.eval(code, { promise: true, timeout: 100 });
			await assert.rejects(pending, /Script execution timed out/);
		} else if (mode === 'original-budget') {
			await assert.rejects(context.eval(`
				let result = WebAssembly.compile(bytes);
				for (let index = 0; index < 30; ++index) {
					result = result.then(() => {
						const until = Date.now() + 20;
						while (Date.now() < until) {}
					});
				}
				result;
			`, { promise: true, timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'start-function') {
			context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes(4096, true)).copyInto());
			await assert.rejects(context.eval('WebAssembly.instantiate(bytes)', { promise: true, timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'reuse-settled') {
			context.evalSync('globalThis.saved = Promise.resolve(1); undefined;', { timeout: 30 });
			await new Promise(resolve => setTimeout(resolve, 80));
			assert.strictEqual(await context.eval('saved.then(() => 42)', { promise: true }), 42);
		} else if (mode === 'existing-reaction' || mode === 'existing-budget') {
			context.evalSync(`
				globalThis.saved = new Promise(resolve => globalThis.finish = resolve);
				globalThis.result = saved.then(() => { ${busy} return 42; });
				undefined;
			`, mode === 'existing-budget' ? { timeout: 2000 } : {});
			await assert.rejects(context.eval('WebAssembly.compile(bytes).then(() => finish()); result;', { promise: true, timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'late-next-call') {
			context.evalSync('globalThis.saved = new Promise(resolve => globalThis.finish = resolve); undefined;');
			context.evalSync(`saved.then(() => { ${busy} }); undefined;`, { timeout: 100 });
			await new Promise(resolve => setTimeout(resolve, 150));
			await assert.rejects(context.eval('finish(); 42;', { timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'callback-success' || mode === 'callback-failure') {
			context.global.setSync('host', new ivm.Callback(() => {
				if (mode === 'callback-failure') throw new Error('host failure');
				return 1;
			}, { async: true }));
			await assert.rejects(context.eval(`WebAssembly.compile(bytes).then(() => host()).then(() => { ${busy} }, () => { ${busy} })`, { promise: true, timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'host-continuation') {
			await context.evalClosure('globalThis.sleep = () => $0.applySync(undefined, [], { result: { promise: true } });', [ () => new Promise(resolve => setTimeout(resolve, 20)) ], { arguments: { reference: true } });
			const started = Date.now();
			await assert.rejects(context.eval(`WebAssembly.compile(bytes).then(() => sleep()).then(() => { const until = Date.now() + 2000; while (Date.now() < until) {} globalThis.overran = true; })`, { promise: true, timeout: 100 }), /Script execution timed out/);
			assert.ok(Date.now() - started < 1500, 'Host continuation ran beyond its deadline');
			assert.notStrictEqual(await context.eval('globalThis.overran'), true);
		} else if (mode === 'script-timeout' || mode === 'reference-timeout' || mode === 'closure-timeout') {
			const code = `WebAssembly.compile(bytes).then(() => { ${busy} })`;
			const pending = mode === 'script-timeout'
				? isolate.compileScriptSync(code).run(context, { promise: true, timeout: 100 })
				: mode === 'closure-timeout'
					? context.evalClosure(`return ${code}`, [], { result: { promise: true }, timeout: 100 })
					: context.evalSync(`() => ${code}`, { reference: true }).apply(undefined, [], { result: { promise: true }, timeout: 100 });
			await assert.rejects(pending, /Script execution timed out/);
		} else if (mode === 'idle-promise') {
			await assert.rejects(context.eval('new Promise(() => {})', { promise: true, timeout: 100 }), /Script execution timed out/);
		} else {
			throw new Error(`Unknown case: ${mode}`);
		}
		assert.strictEqual(await context.eval('6 * 7'), 42);
	} finally {
		if (!isolate.isDisposed) isolate.dispose();
	}
}

if (!process.argv[2]) {
	runCases(__filename, [ 'compile-reaction', 'sync-entry', 'original-budget', 'start-function', 'reuse-settled', 'existing-reaction', 'existing-budget', 'late-next-call', 'host-continuation', 'callback-success', 'callback-failure', 'script-timeout', 'reference-timeout', 'closure-timeout', 'idle-promise' ]);
} else {
	run(process.argv[2]).then(() => console.log('pass')).catch(error => {
		console.error(error);
		process.exitCode = 1;
	});
}
