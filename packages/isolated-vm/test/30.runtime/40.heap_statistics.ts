import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent, expect } from "@isolated-vm/experimental/test/fixtures";

await test("heap statistics", async () => {
	await using vm = await TestAgent.create();
	const statistics = expect(await vm.agent.getHeapStatistics());
	assert.ok(statistics.usedHeapSize > 0);
	const external = await vm.unsafeScript(() => {
		const before = rt.agent.getHeapStatistics().externalMemory;
		const buffer = new ArrayBuffer(1 << 20);
		return rt.agent.getHeapStatistics().externalMemory - before >= buffer.byteLength;
	});
	assert.ok(external);
});
