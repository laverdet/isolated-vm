'use strict';
const ivm = require('isolated-vm');
const assert = require('assert');
const { once } = require('events');
const { Worker, isMainThread, parentPort } = require('worker_threads');
const { moduleBytes, runCases } = require('./lib/wasm-async');

async function run(mode) {
	if (mode === 'worker' || mode === 'worker-timeout') {
		const worker = new Worker(__filename, { argv: [ mode === 'worker' ? 'no-keepalive' : 'timeout-exit' ] });
		const messages = [];
		worker.on('message', value => messages.push(value));
		const [ code ] = await once(worker, 'exit');
		assert.strictEqual(code, 0);
		assert.deepStrictEqual(messages, [ 'pass' ]);
		return;
	}
	if (mode === 'disposed-with-pending-host-promise') {
		globalThis.neverSettles = new Promise(() => {});
		const isolate = new ivm.Isolate({ memoryLimit: 32 });
		try {
			const context = isolate.createContextSync();
			context.global.setSync('hang', new ivm.Reference(() => globalThis.neverSettles));
			const value = await context.eval(`(async () => {
				const pending = hang.apply(undefined, [], { result: { promise: true } });
				pending.catch(() => {});
				return 42;
			})()`, { promise: true, timeout: 60000 });
			assert.strictEqual(value, 42);
		} finally {
			isolate.dispose();
		}
		return;
	}
	if (mode === 'gc-cached-runner') {
		globalThis.heldIsolate = new ivm.Isolate({ memoryLimit: 32 });
		globalThis.heldContext = heldIsolate.createContextSync();
		heldIsolate.compileScriptSync(`
			let list = [];
			for (let ii = 0; ii < 20000; ++ii) list.push({});
			list = undefined;
			new Uint8Array(8 * 1024 * 1024);
		`).runSync(heldContext, { timeout: 60000 });
		assert.strictEqual(heldContext.evalSync('6 * 7', { timeout: 5000 }), 42);
		return;
	}
	if (mode === 'unbounded-promise-exit' || mode === 'completed-background-exit') {
		globalThis.heldIsolate = new ivm.Isolate;
		globalThis.heldContext = heldIsolate.createContextSync();
		const code = mode === 'unbounded-promise-exit'
			? 'globalThis.saved = new Promise(() => {}); saved;'
			: 'globalThis.saved = WebAssembly.compile(new Uint8Array([0,97,115,109,1,0,0,0])).then(() => new Promise(() => {})); saved;';
		globalThis.heldPromise = heldContext.evalSync(code, { promise: true });
		heldPromise.catch(() => {});
		console.log('pass');
		return new Promise(() => {});
	}
	const isolate = new ivm.Isolate({ memoryLimit: 64 });
	try {
		const context = isolate.createContextSync();
		context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes()).copyInto());
		if (mode === 'no-keepalive') {
			assert.strictEqual(await context.evalSync('WebAssembly.compile(bytes).then(() => 42)', { promise: true }), 42);
		} else if (mode === 'dispose' || mode === 'dispose-deadline') {
			const pending = context.evalSync('WebAssembly.compile(bytes).then(() => 42)', { promise: true, timeout: mode === 'dispose' ? 2000 : 1 });
			const rejected = assert.rejects(pending, /abandoned|disposed|timed out/);
			isolate.dispose();
			await rejected;
		} else if (mode === 'timeout-exit') {
			await assert.rejects(context.eval('WebAssembly.compile(bytes).then(() => { while (true) {} })', { promise: true, timeout: 100 }), /Script execution timed out/);
		} else if (mode === 'ignored-timeout') {
			context.evalSync('WebAssembly.compile(bytes).then(() => { while (true) {} }); undefined;', { timeout: 100 });
			await new Promise(resolve => setTimeout(resolve, 250));
			assert.strictEqual(await context.eval('6 * 7'), 42);
		} else if (mode === 'dispose-idle-promise') {
			const pending = context.evalSync('new Promise(() => {})', { promise: true, timeout: 60000 });
			const rejected = assert.rejects(pending, /abandoned|disposed/);
			isolate.dispose();
			await rejected;
		} else if (mode === 'expired-side-effects' || mode === 'expired-start') {
			if (mode === 'expired-start') context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes(4096, true)).copyInto());
			const code = mode === 'expired-start' ? 'WebAssembly.instantiate(bytes)' : 'WebAssembly.compile(bytes).then(() => { globalThis.expiredRan = true; })';
			const pending = context.evalSync(code, { promise: true, timeout: 30 });
			const rejected = assert.rejects(pending, /Script execution timed out/);
			const until = Date.now() + 100;
			while (Date.now() < until) {}
			await rejected;
			await new Promise(resolve => setTimeout(resolve, 50));
			assert.notStrictEqual(await context.eval('globalThis.expiredRan'), true);
		} else if (mode === 'pending-probe') {
			const fs = require('fs');
			const path = require('path');
			const probe = path.resolve(__dirname, '../build/Release/wasm_async_probe.node');
			if (!fs.existsSync(probe) && process.env.npm_config_ivm_build_tests !== '1') {
				return;
			}
			context.global.setSync('native', new ivm.NativeModule(probe).createSync(context).derefInto());
			const pending = context.evalSync('WebAssembly.compile(bytes).then(() => 42)', { promise: true, timeout: 30 });
			const rejected = assert.rejects(pending, /Script execution timed out/);
			const until = Date.now() + 100;
			while (Date.now() < until) {}
			await rejected;
			await new Promise(resolve => setTimeout(resolve, 50));
			assert.strictEqual(await context.eval('native.pending()'), false);
		} else if (mode === 'expired-compilation') {
			context.global.setSync('bytes', new ivm.ExternalCopy(moduleBytes(32768)).copyInto());
			for (let index = 0; index < 20; ++index) {
				const pending = context.eval('WebAssembly.compile(bytes).then(() => { globalThis.unexpected = true; })', { promise: true, timeout: 1 });
				await pending.catch(error => assert.match(error.message, /Script execution timed out/));
			}
			assert.strictEqual(await context.eval('6 * 7'), 42);
		} else if (mode === 'repeat-timeout') {
			for (let index = 0; index < 20; ++index) {
				await assert.rejects(context.eval('WebAssembly.compile(bytes).then(() => { while (true) {} })', { promise: true, timeout: 20 }), /Script execution timed out/);
				assert.strictEqual(await context.eval('6 * 7'), 42);
			}
		} else if (mode === 'late-host-result') {
			await context.evalClosure('globalThis.sleep = () => $0.applySync(undefined, [], { result: { promise: true } });', [ () => new Promise(resolve => setTimeout(resolve, 150)) ], { arguments: { reference: true } });
			await assert.rejects(context.eval('WebAssembly.compile(bytes).then(() => sleep()).then(() => { globalThis.late = true; })', { promise: true, timeout: 50 }), /Script execution timed out/);
			await new Promise(resolve => setTimeout(resolve, 250));
			assert.notStrictEqual(await context.eval('globalThis.late'), true);
		} else if (mode === 'overlap') {
			const slow = context.eval('WebAssembly.compile(bytes).then(() => { const until = Date.now() + 500; while (Date.now() < until) {} })', { promise: true, timeout: 100 });
			const rejected = assert.rejects(slow, /Script execution timed out/);
			const good = context.eval('WebAssembly.compile(bytes).then(() => 42)', { promise: true, timeout: 2000 });
			await rejected;
			assert.strictEqual(await good, 42);
		} else {
			throw new Error(`Unknown case: ${mode}`);
		}
	} finally {
		if (!isolate.isDisposed) isolate.dispose();
	}
	const sibling = new ivm.Isolate;
	try {
		assert.strictEqual(await sibling.createContext().then(context => context.eval('6 * 7')), 42);
	} finally {
		sibling.dispose();
	}
}

if (!process.argv[2]) {
	runCases(__filename, [ 'disposed-with-pending-host-promise', 'gc-cached-runner', 'unbounded-promise-exit', 'completed-background-exit', 'no-keepalive', 'dispose', 'dispose-deadline', 'timeout-exit', 'ignored-timeout', 'dispose-idle-promise', 'expired-side-effects', 'expired-start', 'pending-probe', 'expired-compilation', 'repeat-timeout', 'late-host-result', 'overlap', 'worker', 'worker-timeout' ]);
} else {
	run(process.argv[2]).then(() => {
		if (isMainThread) console.log('pass');
		else parentPort.postMessage('pass');
	}).catch(error => {
		console.error(error);
		process.exitCode = 1;
	});
}
