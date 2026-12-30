import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent, expectComplete, expectThrow, isBun, unsafeIIFEAsString } from "@isolated-vm/experimental/test/fixtures";

const illegalAccess = new Error("illegal access");

await test("script source origin", async () => {
	await using vm = await TestAgent.create();
	const script = expectComplete(await vm.agent.compileScript(
		unsafeIIFEAsString(() => {
			try {
				throw new Error();
			} catch (error: any) {
				// eslint-disable-next-line @typescript-eslint/no-unsafe-member-access
				return error.stack;
			}
		}),
		{
			origin: {
				name: "file:///test-script",
				location: { line: 100, column: 200 },
			},
		},
	));
	const result = expectComplete(await script.run(vm.realm));
	assert.ok(typeof result === "string");
	assert.ok(result.includes("file:///test-script:103"));
});

await test("script which throws", async () => {
	await using vm = await TestAgent.create();
	const origin = { name: "test:script" };
	const script = expectComplete(await vm.agent.compileScript("throw new Error('wow');", { origin }));
	const error = expectThrow(await script.run(vm.realm)) as Error;
	assert.equal(error.message, "wow");
	assert.ok(error.stack?.includes("test:script"));
});

await test("script from another agent throws", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const foreign = expectComplete(await other.agent.compileScript("1"));
	assert.throws(() => foreign.run(vm.realm), { message: "Object belongs to a different agent" });
});

await test("script with syntax error", async () => {
	await using vm = await TestAgent.create();
	const error = expectThrow(await vm.agent.compileScript("}"));
	// @ts-expect-error
	const message: unknown = error.message;
	assert.ok(typeof message === "string");
	assert.ok(message.includes("Unexpected token '}'"));
});

await test("script which returns a circular object", async () => {
	await using vm = await TestAgent.create();
	const result = await vm.unsafeScript(() => {
		const date = new Date();
		const object: Record<string, any> = {
			record: {},
			date1: date,
			date2: date,
		};
		object.object = object;
		return object;
	});
	assert.strictEqual(result.date1, result.date2);
	assert.strictEqual(result.object, result);
});

await test("script result should not invoke interceptors", async () => {
	await using vm = await TestAgent.create();
	await assert.rejects(vm.unsafeScript(() => {
		const object = Object.defineProperty({ name: "value" }, "name", {
			enumerable: true,
			get() { throw new Error("interceptor invoked"); },
		});
		return object;
	}), illegalAccess);
});

await test("script cached data", async () => {
	await using vm = await TestAgent.create();
	await using other = await TestAgent.create();
	const source = "function add(left, right) { return left + right; } add(40, 2);";
	const script = expectComplete(await vm.agent.compileScript(source));
	assert.equal(script.cachedDataRejected, undefined);

	// `add` is compiled when it is first invoked, so only the later cache includes it
	const eager = await script.createCachedData();
	assert.ok(eager instanceof Uint8Array);
	assert.ok(eager.byteLength > 0);
	assert.equal(expectComplete(await script.run(vm.realm)), 42);
	const cachedData = await script.createCachedData();
	assert.ok(cachedData instanceof Uint8Array);
	assert.ok(cachedData.byteLength > eager.byteLength);

	// Consume, from views of an `ArrayBuffer` and a `SharedArrayBuffer`, at an offset
	const shared = new Uint8Array(new SharedArrayBuffer(cachedData.byteLength + 16), 8, cachedData.byteLength);
	shared.set(cachedData);
	const offset = new Uint8Array(new ArrayBuffer(cachedData.byteLength + 16), 8, cachedData.byteLength);
	offset.set(cachedData);
	// nb: bun can't transfer `SharedArrayBuffer`
	for (const data of isBun ? [ eager, offset ] : [ eager, shared, offset ]) {
		await using other = await TestAgent.create();
		const consumed = expectComplete(await other.agent.compileScript(source, { cachedData: data }));
		assert.equal(consumed.cachedDataRejected, false);
		assert.equal(expectComplete(await consumed.run(other.realm)), 42);
	}

	// `add` arrives compiled, so it is in this script's cache before it has run
	const consumed = expectComplete(await other.agent.compileScript(source, { cachedData }));
	const again = await consumed.createCachedData();
	assert.ok(again instanceof Uint8Array);
	assert.ok(again.byteLength > eager.byteLength);
});

await test("script rejected cached data", async () => {
	await using vm = await TestAgent.create();
	const produced = expectComplete(await vm.agent.compileScript("1 + 1"));
	const mismatched = expectComplete(await vm.agent.compileScript("'a different source text'", {
		cachedData: await produced.createCachedData() ?? undefined,
	}));
	assert.equal(mismatched.cachedDataRejected, true);
	assert.equal(expectComplete(await mismatched.run(vm.realm)), "a different source text");

	const garbage = expectComplete(await vm.agent.compileScript("2 + 2", { cachedData: new Uint8Array(1024) }));
	assert.equal(garbage.cachedDataRejected, true);
	assert.equal(expectComplete(await garbage.run(vm.realm)), 4);

	const empty = expectComplete(await vm.agent.compileScript("3 + 3", { cachedData: new Uint8Array(0) }));
	assert.equal(empty.cachedDataRejected, undefined);
	assert.equal(expectComplete(await empty.run(vm.realm)), 6);

	// @ts-expect-error
	await assert.rejects(async () => vm.agent.compileScript("1", { cachedData: new Uint16Array(8) }), TypeError);
});
