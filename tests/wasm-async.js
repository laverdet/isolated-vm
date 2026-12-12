'use strict';
const ivm = require('isolated-vm');
const assert = require('assert');
const { moduleBytes, runCases } = require('./lib/wasm-async');

async function run(mode) {
	const isolate = new ivm.Isolate({ memoryLimit: 64 });
	try {
		const context = isolate.createContextSync();
		context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes()).copyInto());
		const watchdog = setTimeout(() => {
			throw new Error(`Async Wasm ${mode} did not finish`);
		}, 3000);
		try {
			if (mode === 'compile') {
				assert.strictEqual(await context.eval('WebAssembly.compile(bytes).then(value => value instanceof WebAssembly.Module)', { promise: true, timeout: 2000 }), true);
			} else if (mode === 'instantiate') {
				assert.strictEqual(await context.eval('WebAssembly.instantiate(bytes).then(value => value.instance instanceof WebAssembly.Instance)', { promise: true, timeout: 2000 }), true);
			} else if (mode === 'invalid') {
				await assert.rejects(context.eval('WebAssembly.compile(new Uint8Array([1]))', { promise: true, timeout: 2000 }), { name: 'CompileError' });
			} else if (mode === 'sync-entry') {
				assert.strictEqual(await context.evalSync('WebAssembly.compile(bytes).then(() => 42)', { promise: true, timeout: 2000 }), 42);
				} else if (mode === 'script' || mode === 'script-sync') {
					const script = isolate.compileScriptSync('WebAssembly.compile(bytes).then(() => 42)');
					assert.strictEqual(await (mode === 'script' ? script.run(context, { promise: true, timeout: 2000 }) : script.runSync(context, { promise: true, timeout: 2000 })), 42);
				} else if (mode === 'closure') {
					assert.strictEqual(await context.evalClosure('return WebAssembly.compile(bytes).then(() => 42)', [], { result: { promise: true }, timeout: 2000 }), 42);
				} else if (mode === 'reference') {
					const fn = context.evalSync('() => WebAssembly.compile(bytes).then(() => 42)', { reference: true });
					assert.strictEqual(await fn.apply(undefined, [], { result: { promise: true }, timeout: 2000 }), 42);
				} else if (mode === 'ignored-result') {
				await new Promise(resolve => {
					context.global.setSync('done', new ivm.Callback(resolve, { ignored: true }));
					context.evalSync('WebAssembly.compile(bytes).then(() => done()); undefined;', { timeout: 2000 });
				});
			} else {
				throw new Error(`Unknown case: ${mode}`);
			}
			assert.strictEqual(await context.eval('6 * 7'), 42);
		} finally {
			clearTimeout(watchdog);
		}
	} finally {
		if (!isolate.isDisposed) isolate.dispose();
	}
}

if (!process.argv[2]) {
	runCases(__filename, [ 'compile', 'instantiate', 'invalid', 'sync-entry', 'script', 'script-sync', 'closure', 'reference', 'ignored-result' ]);
} else {
	run(process.argv[2]).then(() => console.log('pass')).catch(error => {
		console.error(error);
		process.exitCode = 1;
	});
}
