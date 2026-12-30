import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Agent } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("dispose while running", async () => {
	const result = async function() {
		await using vm = await TestAgent.create();
		// eslint-disable-next-line @typescript-eslint/return-await
		return vm.unsafeScript(() => { for (;;); });
	}();
	assert.strictEqual(await result, null);
});

await test("busy dispose", async () => {
	await using agent = await Agent.create();
	const [ dispose, realm ] = await Promise.all([ agent.disposeAsync(), agent.createRealm() ]);
	assert.strictEqual(dispose, undefined);
	assert.strictEqual(realm, null);
});

await test("runtime dispose", async () => {
	await using vm = await TestAgent.create();
	const result = await vm.unsafeScript(() => {
		const { resolve } = resolversFor("resumed");
		void async function() {
			await Promise.resolve();
			resolve("microtask");
		}();
		try {
			resolversFor("before").resolve();
			rt.agent.dispose();
			resolve("after");
		} catch {
			resolve("catch");
		} finally {
			resolve("finally");
		}
		return "returned";
	});
	assert.strictEqual(result, null);
	await vm.withPromise("before");
	assert.strictEqual(await vm.agent.createRealm(), null);
	await vm.agent.disposeAsync();
	assert.strictEqual(await Promise.race([ vm.withPromise("resumed"), Promise.resolve("pending") ]), "pending");
});
