'use strict';
const assert = require('assert');
const { spawnSync } = require('child_process');

function moduleBytes(count = 4096, start = false) {
	function leb(value) {
		const bytes = [];
		do {
			const byte = value & 127;
			value >>>= 7;
			bytes.push(byte | (value ? 128 : 0));
		} while (value);
		return bytes;
	}
	const section = (id, bytes) => [ id, ...leb(bytes.length), ...bytes ];
	const code = [ ...leb(count) ];
	for (let index = 0; index < count; ++index) {
		code.push(...(start && index === 0 ? [ 7,0,3,64,12,0,11,11 ] : [ 2,0,11 ]));
	}
	return new Uint8Array([
		0,97,115,109,1,0,0,0,
		...section(1, [ 1,96,0,0 ]),
		...section(3, [ ...leb(count), ...new Array(count).fill(0) ]),
		...(start ? section(8, [ 0 ]) : []),
		...section(10, code),
	]);
}

function runCases(filename, cases) {
	for (const name of cases) {
		const child = spawnSync(process.execPath, [ '--no-node-snapshot', filename, name ], {
			encoding: 'utf8', timeout: 10000,
		});
		assert.ifError(child.error);
		assert.strictEqual(child.status, 0, `${name}: ${child.stderr}`);
		assert.strictEqual(child.stderr, '', name);
		assert.strictEqual(child.stdout, 'pass\n', name);
	}
	console.log('pass');
}

module.exports = { moduleBytes, runCases };
