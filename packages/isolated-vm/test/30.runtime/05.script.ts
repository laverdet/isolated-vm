import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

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
