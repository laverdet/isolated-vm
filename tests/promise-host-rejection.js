// node-args: --unhandled-rejections=strict
'use strict';
// Transferring an already-rejected promise out of the nodejs isolate must tell nodejs's rejection
// tracker that the rejection was handled. Otherwise strict mode kills the process even though the
// sandbox caught the error.
const ivm = require('isolated-vm');
const assert = require('assert');
const { spawnSync } = require('child_process');

(async function() {
	const isolate = new ivm.Isolate;
	const context = await isolate.createContext();
	const alreadyHandled = Promise.reject(new Error('already handled'));
	alreadyHandled.catch(() => {});
	const cases = [
		[ () => Promise.reject(new Error('immediate rejection')), 'immediate rejection' ],
		[ async () => { throw new Error('async rejection'); }, 'async rejection' ],
		[ () => Promise.reject('primitive rejection'), 'primitive rejection' ],
		[ () => alreadyHandled, 'already handled' ],
		[ () => new Promise((resolve, reject) => setImmediate(() => reject(new Error('delayed rejection')))), 'delayed rejection' ],
		[ () => { throw new Error('synchronous throw'); }, 'synchronous throw' ],
	];
	for (const method of [ 'apply', 'applySync' ]) {
		for (const [ callback, expected ] of cases) {
			const reference = new ivm.Reference(callback);
			const result = await context.evalClosure(`
				return (async () => {
					try {
						await $0.${method}(undefined, [], { result: { promise: true, copy: true } });
						return 'unexpected success';
					} catch (error) {
						return error instanceof Error ? error.message : error;
					}
				})();
			`, [ reference ], { result: { promise: true, copy: true } });
			assert.strictEqual(result, expected, `${method}: ${expected}`);
			// Give nodejs's rejection tracker a tick to notice anything we failed to mark as handled
			await new Promise(resolve => setImmediate(resolve));
			reference.release();
		}
	}
	isolate.dispose();

	// Unrelated host rejections must remain fatal
	const unhandled = spawnSync(process.execPath, [
		'--no-node-snapshot', '--unhandled-rejections=strict', '-e',
		"require('isolated-vm'); Promise.reject(new Error('unrelated host rejection'));",
	], { encoding: 'utf8' });
	assert.ifError(unhandled.error);
	assert.strictEqual(unhandled.status, 1);
	assert.match(unhandled.stderr, /unrelated host rejection/);

	console.log('pass');
})().catch(error => {
	console.error(error);
	process.exitCode = 1;
});
