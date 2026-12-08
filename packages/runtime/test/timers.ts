import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const install = 'import "@isolated-vm/runtime/html/install/timers";';

await test("setTimeout capability", async () => {
	await using vm = await TestAgent.create({ packages: import.meta, install });
	await vm.unsafeModule(async () => {
		const value = await new Promise(resolve => { setTimeout(resolve, 0, "hello"); });
		assert.equal(value, "hello");
	});
});

await test("immediate timer capability skips ahead in order", async () => {
	await using vm = await TestAgent.create({ packages: import.meta, install, immediateTimers: true });
	const start = performance.now();
	await vm.unsafeModule(async () => {
		const order: string[] = [];
		await new Promise(resolve => {
			setTimeout(() => { order.push("60m"); resolve(undefined); }, 60 * 60_000);
			setTimeout(() => {
				order.push("30m");
				// Due at 45m on the skipped clock, so it runs before 60m
				setTimeout(() => { order.push("45m"); }, 15 * 60_000);
			}, 30 * 60_000);
		});
		assert.deepEqual(order, [ "30m", "45m", "60m" ]);
	});
	assert.ok(performance.now() - start < 1000);
});

await test("timer ids are positive", async () => {
	await using vm = await TestAgent.create({ packages: import.meta, install });
	await vm.unsafeModule(() => {
		const id = setTimeout(() => {}, 0);
		assert.ok(Number(id) > 0);
		clearTimeout(id);
	});
});

await test("a throwing callback doesn't stop other timers", async () => {
	await using vm = await TestAgent.create({ packages: import.meta, install });
	await vm.unsafeModule(async () => {
		// The throw is reported, and both the rest of this pass and later passes still run
		await new Promise(resolve => {
			setTimeout(() => { throw new Error("reported"); }, 0);
			setTimeout(resolve, 0);
		});
		await new Promise(resolve => { setTimeout(resolve, 0); });
	});
});
