import { equal, throws } from "node:assert/strict";
import { test } from "node:test";
import { Agent, Capability } from "@isolated-vm/experimental";
import { TestAgent, clearUncaughtExceptionListeners, expect, expectComplete, isBun } from "@isolated-vm/experimental/test/fixtures";

const supportsUncaughtTest = { skip: isBun && "nodejs-specific" };

await test("sync capability resolves", async () => {
	const add = (left: unknown, right: unknown) => Promise.resolve(Number(left) + Number(right));
	await using vm = await TestAgent.create({ capabilities: { add: { default: Capability.sync(add) } } });
	await vm.unsafeModule('import add from "test:add";', () => {
		assert.equal(add(1, 2), 3);
	});
});

await test("sync capability rejects", async () => {
	const fail = () => Promise.reject(new Error("nope"));
	// eslint-disable-next-line @typescript-eslint/prefer-promise-reject-errors
	const uninspectable = () => Promise.reject(Symbol("reason"));
	await using vm = await TestAgent.create({
		capabilities: {
			fail: { default: Capability.sync(fail) },
			uninspectable: { default: Capability.sync(uninspectable) },
		},
	});
	await vm.unsafeModule('import fail from "test:fail"; import uninspectable from "test:uninspectable";', () => {
		assert.throws(fail, { message: "nope" });
		assert.throws(uninspectable, Error);
	});
});

await test("sync capability throws", async () => {
	const fail = () => { throw new Error("nope"); };
	await using vm = await TestAgent.create({ capabilities: { fail: { default: Capability.sync(fail) } } });
	await vm.unsafeModule('import fail from "test:fail";', () => {
		assert.throws(fail, { message: "nope" });
	});
});

await test("async capability resolves", async () => {
	const add = (left: number, right: number) => Promise.resolve(left + right);
	const plain = () => "plain";
	await using vm = await TestAgent.create({
		capabilities: {
			add: { default: Capability.async(add) },
			plain: { default: Capability.async(plain) },
		},
	});
	await vm.unsafeModule('import add from "test:add"; import plain from "test:plain";', async () => {
		const promise = add(1, 2);
		assert.ok(promise instanceof Promise);
		// eslint-disable-next-line @typescript-eslint/await-thenable
		assert.deepEqual([ await promise, await plain() ], [ 3, "plain" ]);
	});
});

await test("async capability rejects", async () => {
	const fail = () => Promise.reject(new Error("nope"));
	const failSync = () => { throw new Error("thrown"); };
	await using vm = await TestAgent.create({
		capabilities: {
			fail: { default: Capability.async(fail) },
			failSync: { default: Capability.async(failSync) },
		},
	});
	await vm.unsafeModule('import fail from "test:fail"; import failSync from "test:failSync";', async () => {
		await assert.rejects(fail(), { message: "nope" });
		await assert.rejects(failSync(), { message: "thrown" });
	});
});

await test("abandoned async capability resolves null", async () => {
	const abandoned = () => new Promise(() => void setTimeout(() => global.gc?.(), 10));
	await using vm = await TestAgent.create({ capabilities: { abandoned: { default: Capability.async(abandoned) } } });
	await vm.unsafeModule('import abandoned from "test:abandoned";', async () => {
		assert.equal(await abandoned(), null);
	});
});

await test("async capability settles after dispose", async () => {
	const gate = Promise.withResolvers<string>();
	const called = Promise.withResolvers<null>();
	const wait = () => {
		called.resolve(null);
		return gate.promise;
	};
	const capability = { default: Capability.async(wait) };
	const vm = await TestAgent.create({ capabilities: { wait: capability } });
	const module = expectComplete(await vm.agent.compileModule('import wait from "test:wait"; void wait();'));
	await module.link(vm.realm, vm.linker);
	expectComplete(await module.evaluate(vm.realm));
	await called.promise;
	await vm[Symbol.asyncDispose]();
	// The settlement is scheduled on an agent which is gone
	gate.resolve("late");
	await new Promise(resolve => { setTimeout(resolve, 10); });
});

await test("void capability throws as uncaught exception", supportsUncaughtTest, async () => {
	using restore = clearUncaughtExceptionListeners();
	const uncaught = new Promise<string>(resolve => {
		process.once("uncaughtException", error => {
			gc?.();
			resolve(error.message);
		});
	});
	const fail = () => { throw new Error("nope"); };
	await using vm = await TestAgent.create({ capabilities: { fail: { default: Capability.void(fail) } } });
	for (let ii = 0; ii < 100; ++ii) await vm.get("Object");
	await vm.unsafeModule('import fail from "test:fail";', () => { fail(); });
	equal(await uncaught, "nope");
});

await test("abandoned sync capability resolves null", async () => {
	const abandoned = () => new Promise(() => void setTimeout(() => global.gc?.(), 10));
	await using vm = await TestAgent.create({ capabilities: { abandoned: { default: Capability.sync(abandoned) } } });
	await vm.unsafeModule('import abandoned from "test:abandoned";', () => {
		assert.equal(abandoned(), null);
	});
});

await test("capabilities are used once", async () => {
	await using agent = await Agent.create();
	const once = Capability.sync(() => {});
	const capability = new Capability({ default: once });
	throws(() => new Capability({ default: once }), { message: "Capability function was already used" });
	expect(await agent.createRealm({ capabilities: { "test:once": capability } }));
	throws(() => agent.createRealm({ capabilities: { "test:twice": capability } }), { message: "Capability was already used" });
	// @ts-expect-error
	throws(() => Capability({}), { message: "Class constructor cannot be invoked without 'new'" });
});

await test("realm modules", async () => {
	await using agent = await Agent.create();
	const realm = expect(await agent.createRealm({
		capabilities: { "test:module": new Capability({ default: Capability.void(() => {}) }) },
	}));
	const modules = realm.acquireModules();
	equal(modules.length, 1);
	equal(modules[0]?.[0], "test:module");
	equal(expect(await agent.createRealm()).acquireModules().length, 0);
});

await test("suspended tasks run concurrently", async () => {
	const gates = [ 0, 1, 2 ].map(() => Promise.withResolvers<number>());
	const suspensions = [ 0, 1, 2 ].map(() => Promise.withResolvers<null>());
	const wait = (index: number) => {
		suspensions[index]?.resolve(null);
		return gates[index]?.promise;
	};
	await using vm = await TestAgent.create({ capabilities: { wait: { default: Capability.sync(wait) } } });
	const prelude = 'import wait from "test:wait";';
	const bump = () => {
		const global = globalThis as unknown as { marker?: number };
		global.marker = (global.marker ?? 0) + 1;
	};
	// Two modules suspend at once, then a script runs on a third thread while both are waiting
	const first = vm.unsafeModule(prelude, () => {
		assert.deepEqual([ wait(0), wait(2) ], [ 10, 30 ]);
		return (globalThis as unknown as { marker: number }).marker;
	});
	const second = vm.unsafeModule(prelude, () => { assert.equal(wait(1), 20); });
	await Promise.all([ suspensions[0]?.promise, suspensions[1]?.promise ]);
	await vm.unsafeScript(bump);
	gates[1]?.resolve(20);
	await second;
	gates[0]?.resolve(10);
	await suspensions[2]?.promise;
	await vm.unsafeScript(bump);
	gates[2]?.resolve(30);
	// Both scripts ran before the first module resumed
	equal(await first, 2);
});

await test("dispose while suspended", async () => {
	const forever = () => new Promise(() => void vm.agent.disposeAsync());
	const vm = await TestAgent.create({ capabilities: { forever: { default: Capability.sync(forever) } } });
	const module = expectComplete(await vm.agent.compileModule('import forever from "test:forever"; forever();'));
	await module.link(vm.realm, vm.linker);
	// The evaluation settles even though the agent is gone before `forever()` could return
	await module.evaluate(vm.realm);
});
