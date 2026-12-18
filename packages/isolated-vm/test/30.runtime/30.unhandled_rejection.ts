import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const install = `
	globalThis.rejections = [];
	rt.realm.unhandledPromiseRejectionHandler = (reason, promise) => { rejections.push([ reason, promise ]); };`;

declare const rejections: [ unknown, Promise<unknown> ][];
declare let unhandled: Promise<unknown>;
declare let count: number;

await test("only rejections still unhandled at the end of the task are reported", async () => {
	await using vm = await TestAgent.create({ install });
	await vm.unsafeScript(() => {
		unhandled = Promise.reject(new Error("unhandled"));
		// Handled later in the same task
		Promise.reject(new Error("handled")).catch(() => {});
		// Handled by a microtask before the checkpoint completes
		const late = Promise.reject(new Error("late"));
		void Promise.resolve().then(() => late.catch(() => {}));
		assert.equal(rejections.length, 0);
	});
	await vm.unsafeScript(() => {
		assert.equal(rejections.length, 1);
		const [ reason, promise ] = rejections[0]!;
		assert.equal((reason as Error).message, "unhandled");
		assert.equal(promise, unhandled);
		// Handling it after it was reported does nothing
		promise.catch(() => {});
	});
	await vm.unsafeScript(() => {
		assert.equal(rejections.length, 1);
	});
});

await test("rejection handler throws are ignored", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		count = 0;
		rt.realm.unhandledPromiseRejectionHandler = () => {
			++count;
			throw new Error("handler");
		};
		void Promise.reject(new Error("first"));
		void Promise.reject(new Error("second"));
	});
	await vm.unsafeScript(() => {
		assert.equal(count, 2);
	});
});
