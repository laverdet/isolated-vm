/* eslint-disable @typescript-eslint/only-throw-error */
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("thrown symbol", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(
		vm.unsafeScript(() => { throw Symbol("boom"); }),
		{ message: "boom" });
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("thrown object with throwing message accessor", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(
		vm.unsafeScript(() => { throw { get message() { throw 1; } }; }),
		{ message: "" });
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("thrown error with hostile accessors", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(
		vm.unsafeScript(() => {
			const error = new Error("boom");
			Object.defineProperty(error, "message", { get() { throw 2; } });
			Object.defineProperty(error, "stack", { get() { for (;;); } });
			throw error;
		}),
		{ message: "" });
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("thrown object with toString that loops", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(
		vm.unsafeScript(() => {
			throw Object.create(null, { toString: { value: () => { for (;;); } } });
		}),
		{ message: "" });
	assert.strictEqual(await vm.unsafeScript(() => 1), 1);
});

await test("thrown primitive", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(vm.unsafeScript(() => { throw 123; }), { message: "123" });
});
