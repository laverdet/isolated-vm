import type { Module } from "@isolated-vm/experimental";
import * as assert from "node:assert/strict";
import { mock, test } from "node:test";
import { AbstractModule, Capability } from "@isolated-vm/experimental";
import { TestAgent, expectComplete, expectThrow } from "@isolated-vm/experimental/test/fixtures";

await test("module linker", async () => {
	await using vm = await TestAgent.create();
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
	await using vm = await TestAgent.create();
	const left = expectComplete(await vm.agent.compileModule('import "right";'));
	await left.link(vm.realm, async () => expectComplete(await vm.agent.compileModule("export {};")));
});

await test("synthetic module capability", async () => {
	const capability = mock.fn<(...args: unknown[]) => void>();
	await using vm = await TestAgent.create({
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
	await using vm = await TestAgent.create({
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

await test("throw from linker", async () => {
	await using vm = await TestAgent.create();
	const left = expectComplete(await vm.agent.compileModule('import "right";'));
	await assert.rejects(left.link(vm.realm, () => {
		throw new Error("linker error");
	}));
});

await test("throw from evaluation", async () => {
	await using vm = await TestAgent.create();
	const origin = { name: "test:module" };
	const module = expectComplete(await vm.agent.compileModule('throw new Error("wow");', { origin }));
	await module.link(vm.realm, vm.linker);
	const error = expectThrow(await module.evaluate(vm.realm)) as Error;
	assert.equal(error.message, "wow");
	assert.ok(error.stack?.includes("test:module"));
});

await test("missing imports", async () => {
	await using vm = await TestAgent.create();
	const left = expectComplete(await vm.agent.compileModule('import { nothing } from "right";'));
	const right = expectComplete(await vm.agent.compileModule("export {};"));
	await assert.rejects(left.link(vm.realm, () => right));
});

await test("module from another agent rejects", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const foreign = expectComplete(await other.agent.compileModule("export {};"));
	const message = "Object belongs to a different agent";
	await assert.rejects(foreign.link(vm.realm, vm.linker), { message });
	assert.throws(() => foreign.evaluate(vm.realm), { message });
	const left = expectComplete(await vm.agent.compileModule('import "right";'));
	await assert.rejects(left.link(vm.realm, () => foreign), { message });
});

await test("onEvaluated with synchronous module", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule("export {};"));
	await module.link(vm.realm, vm.linker);
	const onEvaluated = mock.fn<(error: unknown) => void>();
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), true);
	assert.deepEqual(onEvaluated.mock.calls.map(call => call.arguments), [ [ null ] ]);
});

await test("onEvaluated with synchronous throw", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule('throw new Error("wow");'));
	await module.link(vm.realm, vm.linker);
	const onEvaluated = mock.fn<(error: unknown) => void>();
	const error = expectThrow(await module.evaluate(vm.realm, { onEvaluated })) as Error;
	assert.equal(error.message, "wow");
	assert.equal(onEvaluated.mock.callCount(), 1);
	assert.equal((onEvaluated.mock.calls[0]?.arguments[0] as Error).message, "wow");
});

await test("onEvaluated with top-level await", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule(`
		globalThis.result = "pending";
		await promiseFor("resume");
		globalThis.result = "settled";`));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	// The synchronous portion completes normally while the module is suspended
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	assert.equal(await vm.copy("result"), "pending");
	await vm.withResolvers("resume").resolve();
	assert.equal(await evaluated, null);
	assert.equal(await vm.copy("result"), "settled");
});

await test("onEvaluated with rejected top-level await", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule('await promiseFor("resume");'));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	await vm.withResolvers("resume").reject("later");
	const error = await evaluated as Error;
	assert.equal(error.message, "later");
});

await test("onEvaluated with settled top-level await", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule('await undefined; throw new Error("settled");'));
	await module.link(vm.realm, vm.linker);
	const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
	// The graph settles in a microtask, so the throw is reported by `onEvaluated` alone
	assert.equal(expectComplete(await module.evaluate(vm.realm, { onEvaluated })), undefined);
	const error = await evaluated as Error;
	assert.equal(error.message, "settled");
});

await test("top-level await without onEvaluated", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule("await new Promise(() => {});"));
	await module.link(vm.realm, vm.linker);
	assert.equal(expectComplete(await module.evaluate(vm.realm)), undefined);
});

await test("onEvaluated is abandoned with the agent", async () => {
	const vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule("await new Promise(() => {});"));
	await module.link(vm.realm, vm.linker);
	const onEvaluated = mock.fn<(error: unknown) => void>();
	expectComplete(await module.evaluate(vm.realm, { onEvaluated }));
	await vm.agent.disposeAsync();
	assert.equal(onEvaluated.mock.callCount(), 0);
});

await test("module transfers as agent module", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule("export const value = 42;"));
	const check = await vm.defineFunction((module: unknown) => module instanceof rt.Module);
	assert.equal(expectComplete(await check.invoke([ module ])), true);
});

await test("agent module transfers back as host module", async () => {
	await using vm = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule(
		'import "plain"; import "right" with { type: "json" };',
		{ origin: { name: "left" } },
	));
	const identity = await vm.defineFunction((value: unknown) => value);
	const again = expectComplete(await identity.invoke([ module ])) as Module;
	assert.ok(again instanceof AbstractModule);
	assert.equal(again.specifier, "left");
	assert.deepEqual(again.requests, [
		{ specifier: "plain", attributes: undefined },
		{ specifier: "right", attributes: { type: "json" } },
	]);
});

await test("module does not enter another agent", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const module = expectComplete(await vm.agent.compileModule("export {};"));
	const check = await other.defineFunction((module: unknown) => module instanceof rt.Module);
	const error = expectThrow(await check.invoke([ module ]));
	assert.ok(error instanceof Error);
});

await test("module cached data", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const source = `
		import { right } from "right";
		function greet(name) { return right() + " " + name; }
		globalThis.result = greet("world");`;
	const rightSource = 'export function right() { return "hello"; }';
	const module = expectComplete(await vm.agent.compileModule(source));
	assert.equal(module.cachedDataRejected, undefined);

	// `greet` is compiled when it is first invoked, so only the cache from after evaluation includes
	// it. A module can be serialized in any state.
	const eager = await module.createCachedData();
	assert.ok(eager instanceof Uint8Array);
	assert.ok(eager.byteLength > 0);
	const right = expectComplete(await vm.agent.compileModule(rightSource));
	await module.link(vm.realm, () => right);
	assert.equal((await module.createCachedData())?.byteLength, eager.byteLength);
	await module.evaluate(vm.realm);
	const cachedData = await module.createCachedData();
	assert.ok(cachedData instanceof Uint8Array);
	assert.ok(cachedData.byteLength > eager.byteLength);

	const consumed = expectComplete(await other.agent.compileModule(source, { cachedData }));
	assert.equal(consumed.cachedDataRejected, false);
	assert.deepEqual(consumed.requests, [ { specifier: "right", attributes: undefined } ]);
	const otherRight = expectComplete(await other.agent.compileModule(rightSource));
	await consumed.link(other.realm, () => otherRight);
	await consumed.evaluate(other.realm);
	assert.equal(await other.copy("result"), "hello world");

	const mismatched = expectComplete(await other.agent.compileModule("export {};", { cachedData }));
	assert.equal(mismatched.cachedDataRejected, true);
});

await test("module cached data from unusual modules", async () => {
	await using vm = await TestAgent.create();
	// Evaluation threw
	const errored = expectComplete(await vm.agent.compileModule("function fail() { throw new Error('wow'); } fail();"));
	await errored.link(vm.realm, () => undefined);
	expectThrow(await errored.evaluate(vm.realm));
	assert.ok(await errored.createCachedData() instanceof Uint8Array);
	// Synthetic modules have no code
	const runtime = await vm.agent.instantiateRuntime();
	assert.ok(runtime !== null);
	await assert.rejects(async () => runtime.createCachedData(), TypeError);
});
