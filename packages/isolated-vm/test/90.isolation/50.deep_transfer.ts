import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// Transfers recurse on the native stack, so nesting is bounded by the stack and not by a crash
const depth = 100000;

await test("deeply nested transfer in", async () => {
	await using vm = await TestAgent.create();
	const fn = await vm.defineFunction((value: unknown) => typeof value);
	let nested: unknown = 1;
	for (let ii = 0; ii < depth; ++ii) nested = [ nested ];
	// Arguments are transferred synchronously, so this throws before a promise exists
	await assert.rejects(async () => fn.invoke([ nested ]), RangeError);
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("deeply nested transfer out", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(vm.unsafeScript((depth: number) => {
		let nested: unknown = 1;
		for (let ii = 0; ii < depth; ++ii) nested = { nested };
		return nested;
	}, depth), RangeError);
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("moderately nested transfer", async () => {
	await using vm = await TestAgent.create();
	const fn = await vm.defineFunction((value: unknown) => JSON.stringify(value).length);
	let nested: unknown = 1;
	for (let ii = 0; ii < 100; ++ii) nested = [ nested ];
	assert.strictEqual((await fn.invoke([ nested ]))?.complete, true);
});
