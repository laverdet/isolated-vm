import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Script } from "@isolated-vm/experimental";
import { TestAgent, expectComplete, expectThrow } from "@isolated-vm/experimental/test/fixtures";

await test("script compiles and runs", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		const script = rt.agent.compileScript("40 + 2");
		assert.ok(script instanceof rt.Script);
		assert.equal(script.run(), 42);
		assert.equal(script.run(), 42);
	});
});

await test("script runs in the current realm", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		rt.agent.compileScript("globalThis.scriptRan = true").run();
		assert.equal((globalThis as Record<string, unknown>).scriptRan, true);
	});
});

await test("script source origin", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		const script = rt.agent.compileScript("new Error().stack", {
			origin: {
				name: "file:///agent-script",
				location: { line: 100, column: 200 },
			},
		});
		const stack = script.run();
		assert.ok(typeof stack === "string");
		assert.ok(stack.includes("file:///agent-script:101"));
	});
});

await test("script with syntax error", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		assert.throws(() => rt.agent.compileScript("}"), SyntaxError);
	});
});

await test("script which throws", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		assert.throws(() => rt.agent.compileScript("throw new Error('wow')").run(), { message: "wow" });
	});
});

await test("script transfers as host script", async () => {
	await using vm = await TestAgent.create();
	const fn = await vm.defineFunction(() => rt.agent.compileScript("40 + 2"));
	const script = expectComplete(await fn.invoke([])) as unknown as Script;
	assert.ok(script instanceof Script);
	assert.equal(expectComplete(await script.run(vm.realm)), 42);
});

await test("host script hydrates as agent script", async () => {
	await using vm = await TestAgent.create();
	const script = expectComplete(await vm.agent.compileScript("40 + 2"));
	const run = await vm.defineFunction((script: unknown) => script instanceof rt.Script ? script.run() : null);
	assert.equal(expectComplete(await run.invoke([ script ])), 42);
	// A round trip arrives as a host script of the same source
	const identity = await vm.defineFunction((value: unknown) => value);
	const again = expectComplete(await identity.invoke([ script ])) as Script;
	assert.ok(again instanceof Script);
	assert.equal(expectComplete(await again.run(vm.realm)), 42);
});

await test("script does not enter another agent", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const script = expectComplete(await vm.agent.compileScript("40 + 2"));
	const check = await other.defineFunction((script: unknown) => script instanceof rt.Script);
	const error = expectThrow(await check.invoke([ script ]));
	assert.ok(error instanceof Error);
	assert.equal(error.name, "Error");
});

await test("script cached data", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const source = "function add(left, right) { return left + right; } add(40, 2);";
	const produce = await vm.defineFunction((source: string) => {
		const script = rt.agent.compileScript(source);
		assert.equal(script.cachedDataRejected, undefined);
		script.run();
		return script.createCachedData();
	});
	const cachedData = expectComplete(await produce.invoke([ source ]));
	assert.ok(cachedData instanceof Uint8Array);

	const consume = await other.defineFunction((source: string, cachedData: Uint8Array | undefined) => {
		const script = rt.agent.compileScript(source, { cachedData });
		return [ script.cachedDataRejected, script.run() ];
	});
	assert.deepEqual(expectComplete(await consume.invoke([ source, cachedData ])), [ false, 42 ]);
	assert.deepEqual(expectComplete(await consume.invoke([ "'different'", cachedData ])), [ true, "different" ]);
});
