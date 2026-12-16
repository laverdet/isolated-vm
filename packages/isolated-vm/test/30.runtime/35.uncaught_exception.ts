import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const install = `
	globalThis.errors = [];
	rt.setUncaughtExceptionHandler(error => { errors.push(error); });`;

declare const errors: unknown[];
declare let count: number;

await test("throw from an enqueued microtask is reported", async () => {
	await using vm = await TestAgent.create({ install });
	await vm.unsafeScript(() => {
		rt.enqueueMicrotask(() => { throw new Error("first"); });
		rt.enqueueMicrotask(() => { errors.push("second"); });
		assert.equal(errors.length, 0);
	});
	await vm.unsafeScript(() => {
		assert.deepEqual(errors.map(error => error instanceof Error ? error.message : error), [ "first", "second" ]);
	});
});

await test("uncaught exception handler throws are ignored", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		count = 0;
		rt.setUncaughtExceptionHandler(() => {
			++count;
			throw new Error("handler");
		});
		rt.enqueueMicrotask(() => { throw new Error("first"); });
		rt.enqueueMicrotask(() => { throw new Error("second"); });
	});
	await vm.unsafeScript(() => {
		assert.equal(count, 2);
	});
});

await test("throw from an enqueued microtask without a handler is dropped", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		rt.enqueueMicrotask(() => { throw new Error("dropped"); });
	});
	assert.equal(await vm.unsafeScript(() => "ok"), "ok");
});
