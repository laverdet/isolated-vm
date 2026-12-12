'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { spawnSync } = require('child_process');

const root = path.resolve(__dirname, '..');
const files = process.argv.slice(2);
assert.ok(files.length, 'Pass exact test filenames');
const timeout = Number(process.env.TEST_TIMEOUT_MS || 30000);
assert.ok(Number.isSafeInteger(timeout) && timeout > 0, 'TEST_TIMEOUT_MS must be a positive integer');
for (const file of files) {
	assert.strictEqual(path.basename(file), file, 'Pass a filename within tests/');
	const target = path.join(root, 'tests', file);
	const args = /node-args: *([^\n]+)/.exec(fs.readFileSync(target, 'utf8'));
	const child = spawnSync(process.execPath, [ '--no-node-snapshot', ...(args ? args[1].trim().split(/\s+/) : []), target ], {
		cwd: root,
		env: { ...process.env, NODE_PATH: root },
		encoding: 'utf8',
		timeout,
	});
	assert.ifError(child.error);
	assert.strictEqual(child.status, 0, `${file}: ${child.signal || child.stderr}`);
	assert.strictEqual(child.stderr, '', file);
	assert.strictEqual(child.stdout, 'pass\n', `${file}: ${child.stdout}`);
	console.log(`${file}: pass`);
}
