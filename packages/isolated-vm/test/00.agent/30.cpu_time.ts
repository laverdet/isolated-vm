import * as assert from "node:assert/strict";
import { test } from "node:test";
import { setTimeout } from "node:timers/promises";
import { Capability } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const spinMs = 50;

await test("foreground cpu time counts a busy script, inside and out", async () => {
	await using vm = await TestAgent.create();
	const { agent } = vm;
	const before = agent.foregroundTime;
	const wallBefore = performance.now();
	const inner = await vm.unsafeScript(spinMs => {
		const start = rt.agent.foregroundTime;
		// Spin on CPU time rather than wall time, since a loaded machine may deschedule the thread
		while (rt.agent.foregroundTime - start < spinMs);
		return { start, end: rt.agent.foregroundTime };
	}, spinMs);
	const wall = performance.now() - wallBefore;
	const after = agent.foregroundTime;
	// CPU time can't exceed wall time, give or take a Windows thread time tick of ~16ms
	assert.ok(after - before >= spinMs);
	assert.ok(after - before <= wall + 20);
	// The runtime reads the same figure
	assert.ok(inner.start >= before);
	assert.ok(inner.end - inner.start >= spinMs);
	assert.ok(inner.end <= after);
});

await test("foreground cpu time is read live while a script runs", async () => {
	await using vm = await TestAgent.create();
	// Disposal terminates the script well before its timeout
	void vm.unsafeScript({ timeout: 10_000 }, () => { for (;;); });
	const first = vm.agent.foregroundTime;
	while (vm.agent.foregroundTime === first) {
		await setTimeout(10);
	}
});

await test("waiting on the host is not cpu time", async () => {
	const waitMs = 100;
	const wait = () => new Promise<void>(resolve => { globalThis.setTimeout(resolve, waitMs); });
	await using vm = await TestAgent.create({ capabilities: { wait: { default: Capability.sync(wait) } } });
	await vm.unsafeModule('import wait from "test:wait";', () => { Object.assign(globalThis, { wait }); });
	const before = vm.agent.foregroundTime;
	await vm.unsafeScript(() => { void wait(); });
	// The blocked thread's time is not counted, so this is far short of `waitMs`
	assert.ok(vm.agent.foregroundTime - before < waitMs / 2);
});

await test("background cpu time counts v8's worker threads", async () => {
	await using vm = await TestAgent.create();
	const before = vm.agent.backgroundTime;
	// Garbage for the concurrent collector, and a hot function for the concurrent compiler, until a
	// worker thread has been charged. The timeout bounds a failure.
	const inner = await vm.unsafeScript({ timeout: 10_000 }, () => {
		const hot = (count: number) => {
			let total = 0;
			for (let ii = 0; ii < count; ++ii) {
				total += ii % 7;
			}
			return total;
		};
		const start = rt.agent.backgroundTime;
		let keep: unknown[] = [];
		while (rt.agent.backgroundTime === start) {
			keep = [];
			for (let ii = 0; ii < 20000; ++ii) {
				keep.push({ ii, text: "x".repeat(32), pair: [ ii, ii + 1 ] });
			}
			hot(100000);
		}
		return { start, end: rt.agent.backgroundTime };
	});
	const after = vm.agent.backgroundTime;
	assert.ok(inner !== null);
	assert.ok(inner.start >= before);
	assert.ok(inner.end > inner.start);
	assert.ok(inner.end <= after);
});

await test("cpu time outlives the agent", async () => {
	const vm = await TestAgent.create();
	await vm.unsafeScript(spinMs => {
		const wall = rt.steadyClockTime();
		while (rt.steadyClockTime() - wall < spinMs);
	}, spinMs);
	const foreground = vm.agent.foregroundTime;
	const background = vm.agent.backgroundTime;
	await vm[Symbol.asyncDispose]();
	assert.ok(vm.agent.foregroundTime >= foreground);
	assert.ok(vm.agent.backgroundTime >= background);
	assert.ok(Number.isFinite(vm.agent.foregroundTime));
});
