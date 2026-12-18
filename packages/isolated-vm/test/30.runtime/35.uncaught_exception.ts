import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const install = `
	globalThis.errors = [];
	rt.realm.uncaughtExceptionHandler = error => { errors.push(error); };`;

declare const errors: unknown[];
declare let count: number;

await test("throw from an enqueued microtask is reported", async () => {
	await using vm = await TestAgent.create({ install });
	await vm.unsafeScript(() => {
		rt.agent.enqueueMicrotask(() => { throw new Error("first"); });
		rt.agent.enqueueMicrotask(() => { errors.push("second"); });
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
		rt.realm.uncaughtExceptionHandler = () => {
			++count;
			throw new Error("handler");
		};
		rt.agent.enqueueMicrotask(() => { throw new Error("first"); });
		rt.agent.enqueueMicrotask(() => { throw new Error("second"); });
	});
	await vm.unsafeScript(() => {
		assert.equal(count, 2);
	});
});

await test("uncaught exception handler is readable and clearable", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		assert.equal(rt.realm.uncaughtExceptionHandler, undefined);
		const handler = () => {};
		rt.realm.uncaughtExceptionHandler = handler;
		assert.equal(rt.realm.uncaughtExceptionHandler, handler);
		rt.realm.uncaughtExceptionHandler = undefined;
		assert.equal(rt.realm.uncaughtExceptionHandler, undefined);
		assert.throws(() => { rt.realm.uncaughtExceptionHandler = 1 as never; }, TypeError);
	});
});

await test("throw from an enqueued microtask without a handler is dropped", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		rt.agent.enqueueMicrotask(() => { throw new Error("dropped"); });
	});
	assert.equal(await vm.unsafeScript(() => "ok"), "ok");
});
