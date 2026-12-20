import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Capability } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

await test("promise reaction inherits the timeout of the task which enqueued it", async () => {
	await using vm = await TestAgent.create();
	// The script which attaches the reaction runs under a budget
	await vm.unsafeScript({ timeout: 50 }, () => {
		void promiseFor("trigger").then(() => { for (;;); });
	});
	// The host resumes the isolate without a timeout, but the reaction still runs under the budget
	// of the script which enqueued it. The termination happens inside the microtask checkpoint, after
	// `resolve()` itself returned, so the host task sees a normal completion.
	const start = performance.now();
	await vm.withResolvers("trigger").resolve();
	assert.ok(performance.now() - start < 1000);
	// The realm is still usable afterwards
	assert.strictEqual(await vm.unsafeScript(() => "ok"), "ok");
});

await test("zone budget terminates and is shared by clones", async () => {
	await using vm = await TestAgent.create();
	// A zone created by the runtime applies its own budget
	assert.strictEqual(await vm.unsafeScript(() => new rt.Zone({ timeout: 20 }).run(() => { for (;;); })), null);
	// A clone spends the same budget, which is paused while neither zone is current
	await vm.unsafeScript(() => {
		const busy = (ms: number) => { const end = Date.now() + ms; while (Date.now() < end); };
		const zone = new rt.Zone({ timeout: 1000 });
		const clone = zone.clone();
		clone.run(() => { busy(50); });
		assert.deepEqual(
			[ Number(zone.timeout) < 960, Number(clone.timeout) < 960, new rt.Zone().timeout ],
			[ true, true, undefined ]);
	});
});

await test("enqueued microtask spends the budget of the zone which enqueued it", async () => {
	await using vm = await TestAgent.create();
	const start = performance.now();
	await vm.unsafeScript(() => {
		new rt.Zone({ timeout: 20 }).run(() => { rt.agent.enqueueMicrotask(() => { for (;;); }); });
	});
	assert.ok(performance.now() - start < 1000);
});

await test("budget can be replaced or adjusted while live", async () => {
	await using vm = await TestAgent.create();
	// Extending the budget from inside the zone outlives the original deadline
	assert.deepEqual(await vm.unsafeScript(() => {
		const busy = (ms: number) => { const end = Date.now() + ms; while (Date.now() < end); };
		const start = rt.steadyClockTime();
		const zone = new rt.Zone({ timeout: 20 });
		zone.run(() => { rt.Zone.current?.applyTimeout(1000); busy(50); });
		const adjusted = new rt.Zone({ timeout: 20 });
		adjusted.run(() => { rt.Zone.current?.adjustTimeout(1000); busy(50); });
		const [ replaced, extended ] = [ Number(zone.timeout), Number(adjusted.timeout) ];
		const elapsed = rt.steadyClockTime() - start;
		return [
			replaced >= 1000 - elapsed && replaced <= 1000,
			extended >= 1020 - elapsed && extended <= 1020,
			new rt.Zone().applyTimeout(1),
		];
	}), [ true, true, false ]);
	// A paused budget is not spent, so the arithmetic is exact. Adjusting it below zero expires it,
	// which terminates the next run. A failed assertion would be a throw completion rather than the
	// termination's `null`.
	assert.strictEqual(await vm.unsafeScript(() => {
		const zone = new rt.Zone({ timeout: 1000 });
		assert.deepEqual([ zone.adjustTimeout(500), zone.timeout, zone.applyTimeout(100), zone.timeout ], [ true, 1500, true, 100 ]);
		assert.deepEqual([ zone.adjustTimeout(-200), zone.timeout, zone.applyTimeout(1000) ], [ true, 0, false ]);
		return zone.run(() => { for (;;); });
	}), null);
});

await test("timeout paused during sync capability inside a reaction", async () => {
	const wait = () => new Promise<void>(resolve => { setTimeout(resolve, 100); });
	await using vm = await TestAgent.create({ capabilities: { wait: { default: Capability.sync(wait) } } });
	// The continuation after `await` is a reaction under the module's budget
	const evaluated = vm.unsafeModule({ prelude: 'import wait from "test:wait";', timeout: 50 }, async () => {
		await promiseFor("resume");
		void wait();
		return true;
	});
	await vm.withResolvers("resume").resolve();
	assert.strictEqual(await evaluated, true);
});
