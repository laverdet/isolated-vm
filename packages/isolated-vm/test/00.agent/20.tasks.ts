import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("v8 delayed task", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		const result = Atomics.waitAsync(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 10);
		assert.ok(result.async);
		void async function() {
			resolversFor("waited").resolve(await result.value);
		}();
	});
	assert.equal(await vm.withPromise("waited"), "timed-out");
});

await test("v8 immediate task", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		const int32 = new Int32Array(new SharedArrayBuffer(4));
		const result = Atomics.waitAsync(int32, 0, 0);
		assert.ok(result.async);
		void async function() {
			resolversFor("waited").resolve(await result.value);
		}();
		assert.equal(Atomics.notify(int32, 0), 1);
	});
	assert.equal(await vm.withPromise("waited"), "ok");
});
