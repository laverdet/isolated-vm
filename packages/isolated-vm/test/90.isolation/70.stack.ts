import * as assert from "node:assert/strict";
import { test } from "node:test";
import { makeTestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("deep recursion throws", async () => {
	await using vm = await makeTestAgent();
	assert.strictEqual(await vm.unsafeScript(() => {
		const recurse = (depth: number): number => recurse(depth + 1) + 1;
		try {
			return recurse(0);
		} catch (error) {
			return error instanceof RangeError ? "RangeError" : "other";
		}
	}), "RangeError");
});
