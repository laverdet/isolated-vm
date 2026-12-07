import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Worker, isMainThread, parentPort } from "node:worker_threads";
import { Agent } from "@isolated-vm/experimental";
import { expectComplete } from "@isolated-vm/experimental/utility/completion";

if (isMainThread) {
	const runWorker = (mode: string) => new Promise<number>((resolve, reject) => {
		const worker = new Worker(new URL(import.meta.url), { argv: [ mode ] });
		worker.on("message", () => void worker.terminate());
		worker.on("error", reject);
		worker.on("exit", resolve);
	});

	await test("terminate worker with a running agent", async () => {
		assert.strictEqual(await runWorker("running"), 1);
	});

	await test("exit worker with an idle agent", async () => {
		assert.strictEqual(await runWorker("idle"), 0);
	});
} else {
	const agent = await Agent.create();
	const realm = await agent.createRealm();
	if (process.argv[2] === "running") {
		// Tell the parent to terminate this worker while the agent is busy
		const script = expectComplete(await agent.compileScript("for(;;);"));
		parentPort!.postMessage("running");
		await script.run(realm);
	} else {
		const script = expectComplete(await agent.compileScript("1"));
		await script.run(realm);
	}
}
