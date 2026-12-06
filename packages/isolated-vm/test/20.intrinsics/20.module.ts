import type { Reference } from "@isolated-vm/experimental";
import * as assert from "node:assert/strict";
import { mock, test } from "node:test";
import { Capability } from "@isolated-vm/experimental";
import { expectComplete, expectThrow, makeTestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("module linker", async () => {
	await using vm = await makeTestAgent();
	const left = expectComplete(await vm.agent.compileModule(`
		import { right } from "right";
		globalThis.result = right();`));
	const right = expectComplete(await vm.agent.compileModule('export function right() { return "hello"; }'));
	await left.link(vm.realm, specifier => {
		assert.equal(specifier, "right");
		return right;
	});
	await left.evaluate(vm.realm);
	assert.equal(await vm.copy("result"), "hello");
});

await test("nested compilation in module linker", async () => {
	await using vm = await makeTestAgent();
	const left = expectComplete(await vm.agent.compileModule('import "right";'));
	await left.link(vm.realm, async () => expectComplete(await vm.agent.compileModule("export {};")));
});

await test("synthetic module capability", async () => {
	const capability = mock.fn<(...args: unknown[]) => void>();
	await using vm = await makeTestAgent({
		capabilities: { capability: { default: Capability.void(capability) } },
	});
	await vm.unsafeModule('import capability from "test:capability";', () => { capability("hello", "world"); });
	assert.deepEqual(capability.mock.calls.map(call => call.arguments), [ [ "hello", "world" ] ]);
});

await test("synthetic module with circular reference", async () => {
	const capability = (value1: unknown) => {
		// @ts-expect-error
		assert.strictEqual(value1.date1, value1.date2);
		// @ts-expect-error
		assert.strictEqual(value1.object, value1);
	};
	await using vm = await makeTestAgent({
		capabilities: { capability: { default: Capability.void(capability) } },
	});
	await vm.unsafeModule('import capability from "test:capability";', () => {
		const date = new Date();
		const object: Record<string, unknown> = {
			record: {},
			date1: date,
			date2: date,
		};
		object.object = object;
		capability(object);
	});
});

await test("synthetic module with data templates", async () => {
	const string = "string";
	await using vm = await makeTestAgent({
		capabilities: { capability: { string } },
	});
	await vm.unsafeModule('import { string } from "test:capability";', () => { assert.equal(string, "string"); });
});

await test("throw from linker", async () => {
	await using vm = await makeTestAgent();
	const left = expectComplete(await vm.agent.compileModule('import "right";'));
	await assert.rejects(left.link(vm.realm, () => {
		throw new Error("linker error");
	}));
});

await test("throw from evaluation", async () => {
	await using vm = await makeTestAgent();
	const origin = { name: "test:module" };
	const module = expectComplete(await vm.agent.compileModule('throw new Error("wow");', { origin }));
	await module.link(vm.realm, vm.linker);
	const error = expectThrow(await module.evaluate(vm.realm)) as Error;
	assert.equal(error.message, "wow");
	assert.ok(error.stack?.includes("test:module"));
});

await test("missing imports", async () => {
	await using vm = await makeTestAgent();
	const left = expectComplete(await vm.agent.compileModule('import { nothing } from "right";'));
	const right = expectComplete(await vm.agent.compileModule("export {};"));
	await assert.rejects(left.link(vm.realm, () => right));
});

await test("onEvaluated with synchronous module", async () => {
	await using vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule("export {};"));
	await module.link(vm.realm, vm.linker);
	const onEvaluated = mock.fn<(error: unknown) => void>();
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), true);
	assert.deepEqual(onEvaluated.mock.calls.map(call => call.arguments), [ [ null ] ]);
});

await test("onEvaluated with top-level await", async () => {
	await using vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule(`
		const { promise, resolve } = Promise.withResolvers();
		globalThis.resolve = resolve;
		globalThis.result = "pending";
		await promise;
		globalThis.result = "settled";`));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	// The synchronous portion completes normally while the module is suspended
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	assert.equal(await vm.copy("result"), "pending");
	const resolve = await vm.get("resolve") as Reference<() => void>;
	expectComplete(await resolve.invoke([]));
	assert.equal(await evaluated, null);
	assert.equal(await vm.copy("result"), "settled");
});

await test("onEvaluated with rejected top-level await", async () => {
	await using vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule(`
		const { promise, reject } = Promise.withResolvers();
		globalThis.reject = () => reject(new Error("later"));
		await promise;`));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	const reject = await vm.get("reject") as Reference<() => void>;
	expectComplete(await reject.invoke([]));
	const error = await evaluated as Error;
	assert.equal(error.message, "later");
});

await test("onEvaluated with settled top-level await", async () => {
	await using vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule('await undefined; throw new Error("settled");'));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	// The graph settles in a microtask, so the throw is reported by `onEvaluated` alone
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	const error = await evaluated as Error;
	assert.equal(error.message, "settled");
});

await test("top-level await without onEvaluated", async () => {
	await using vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule("await new Promise(() => {});"));
	await module.link(vm.realm, vm.linker);
	assert.equal(expectComplete(await module.evaluate(vm.realm)), undefined);
});

await test("onEvaluated is abandoned with the agent", async () => {
	const vm = await makeTestAgent();
	const module = expectComplete(await vm.agent.compileModule("await new Promise(() => {});"));
	await module.link(vm.realm, vm.linker);
	const onEvaluated = mock.fn<(error: unknown) => void>();
	expectComplete(await module.evaluate(vm.realm, { onEvaluated }));
	await vm.agent.disposeAsync();
	assert.equal(onEvaluated.mock.callCount(), 0);
});
