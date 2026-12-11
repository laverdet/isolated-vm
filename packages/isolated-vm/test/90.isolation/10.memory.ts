import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Agent, Realm } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("memory limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 128 << 20 });
	assert.strictEqual(await vm.unsafeScript(() => {
		const x: string[] = [];
		for (;;) {
			let a = "a";
			for (; a.length < 2 ** 28;) a += a;
			x.push(a);
		}
	}), null);
});

await test("array spread", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 128 << 20 });
	assert.strictEqual(await vm.unsafeScript(() => [ ...".".repeat(5e7) ].length), null);
});

await test("realm limits", async () => {
	await using agent = await Agent.create({ memoryLimitBytes: 32 << 20 });
	const realms: Realm[] = [];
	while (true) {
		const realm = await agent.createRealm();
		if (realm === null) {
			break;
		} else {
			realms.push(realm);
		}
	}
	assert.ok(realms.length > 0);
});

await test("array buffer over limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 128 << 20 });
	// Refused with a RangeError instead of terminating the isolate
	assert.strictEqual(await vm.unsafeScript(() => {
		assert.throws(() => new ArrayBuffer(192 << 20), RangeError);
		return true;
	}), true);
	// Retained buffers add up to the limit. 7 fit, with 16mb to spare for the heap.
	assert.strictEqual(await vm.unsafeScript(() => {
		const buffers: ArrayBuffer[] = [];
		assert.throws(() => {
			for (;;) buffers.push(new ArrayBuffer(16 << 20));
		}, RangeError);
		return buffers.length;
	}), 7);
});

await test("array buffer garbage", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 32 << 20 });
	// Buffers which are dropped are collected to make room for new ones. v8 may keep a couple of
	// recent ones alive for a while, so these are small relative to the limit.
	assert.strictEqual(await vm.unsafeScript(() => {
		let sum = 0;
		for (let ii = 0; ii < 256; ++ii) {
			const array = new Uint8Array(4 << 20);
			array[ii] = 1;
			sum += array[ii]!;
		}
		return sum;
	}), 256);
});

await test("external string over limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 64 << 20 });
	const fn = await vm.defineFunction((string: string) => string.length);
	// The transfer terminates the agent, which the invocation reports
	assert.strictEqual(await fn.invoke([ "a".repeat(96 << 20) ]), null);
	assert.strictEqual(await vm.agent.createRealm(), null);
});

await test("source over limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 8 << 20 });
	// The source is transferred into the agent before it is compiled
	assert.strictEqual(await vm.agent.compileScript("~".repeat(16 << 20)), null);
	await using vm2 = await TestAgent.create({ memoryLimitBytes: 8 << 20 });
	assert.strictEqual(await vm2.agent.compileModule("~".repeat(16 << 20)), null);
});

await test("object graph over limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 8 << 20 });
	const fn = await vm.defineFunction((value: unknown[]) => value.length);
	const value = Array.from({ length: 4e5 }, (_, ii) => ({ ii }));
	assert.strictEqual(await fn.invoke([ value ]), null);
	assert.strictEqual(await vm.agent.createRealm(), null);
});

await test("string over limit", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 32 << 20 });
	// The decoded string is reserved on the heap up front, which terminates the agent when it
	// exceeds the limit
	assert.strictEqual(await vm.unsafeScript(() => {
		const bytes = new Uint8Array(24 << 20);
		const reader = new rt.StringReader("utf-8", false, false);
		return reader.read(bytes, true)?.length;
	}), null);
});

await test("reference set releases the value it replaces", async () => {
	await using vm = await TestAgent.create({ memoryLimitBytes: 32 << 20 });
	// Large strings are externalized. So, many small strings are used instead.
	const chunks = 700;
	const chunk = 1000;
	const make = (prefix: string) => Array.from({ length: chunks }, (_, jj) =>
		Array.from({ length: chunk }, (_, ii) => `${prefix}${jj * chunk + ii}`.padStart(12, "-")));
	await vm.set("value", make("a"));
	// Spray the stack, which contains orphaned local references to the previous value
	await vm.unsafeScript(() => {
		const recurse = (depth: number): number => depth === 0 ? 0 : recurse(depth - 1) + 1;
		return recurse(500);
	});
	// Check transfer
	await vm.set("value", make("b"));
	assert.strictEqual(
		await vm.unsafeScript(() => {
			const value = (globalThis as { value?: string[][] }).value?.flat();
			return value?.length === 7e5 && value[0] === "----------b0" && value.at(-1) === "-----b699999";
		}),
		true);
});
