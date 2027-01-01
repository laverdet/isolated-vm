import type { CompilerAgent, Module, Realm } from "@isolated-vm/experimental";
import type { Loader } from "@isolated-vm/experimental/utility/linker";
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Agent, Capability, expect, expectComplete } from "@isolated-vm/experimental";
import { makeCachedLoader, makeCompositeLinker } from "@isolated-vm/experimental/utility/linker";

/** Module sources shared between tests. A source only one test uses is declared in that test. */
const sources: Record<string, string> = {
	"snapshot:counter": `
		export let count = 0;
		export const increment = () => ++count;
		export const state = { history: [ "evaluated" ] };
		globalThis.evaluations = (globalThis.evaluations ?? 0) + 1;
		increment();`,
	"snapshot:async": 'await undefined; globalThis.asyncResult = "settled";',
	"snapshot:runtime": `
		import { clockTime, Zone } from "isolated-vm:runtime";
		export { Zone };
		export const started = clockTime();
		export const now = () => clockTime();`,
	"snapshot:lazy": `
		export function fibonacci(count) {
			let [ previous, current ] = [ 0, 1 ];
			for (let ii = 0; ii < count; ++ii) {
				[ previous, current ] = [ current, previous + current ];
			}
			return previous;
		}`,
	"snapshot:capability": `
		import { call } from "test:capability";
		export const invoke = () => call();`,
};

/** Compiles from `sources` and `extra`, once per name */
function makeLinker(extra: Record<string, string> = {}): Module.Linker {
	const loader: Loader = agent => async name => {
		const source = extra[name] ?? sources[name];
		if (source !== undefined) {
			return expectComplete(await agent.compileModule(source, { origin: { name } }));
		}
	};
	return {
		resolver: specifier => specifier,
		loader: makeCachedLoader(loader),
	};
}

/** `makeLinker`, plus the runtime module of the snapshot */
function makeRuntimeLinker(extra?: Record<string, string>): Module.Linker {
	return makeCompositeLinker(
		{
			resolver: specifier => specifier === "isolated-vm:runtime" ? specifier : undefined,
			loader: creator => {
				const runtime = creator.instantiateRuntime().then(expect);
				return name => name === "isolated-vm:runtime" ? runtime : undefined;
			},
		},
		makeLinker(extra),
	);
}

const linker = makeLinker();
const runtimeLinker = makeRuntimeLinker();

async function evaluateResult(agent: Agent, realm: Realm, source: string): Promise<unknown> {
	const modules = new Map(realm.acquireModules());
	const main = expectComplete(await agent.compileModule(source));
	await main.link(realm, specifier => modules.get(specifier));
	expectComplete(await main.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	return expect(await global.get("result")).copy();
}

await test("snapshot round trip", async () => {
	let compiler: CompilerAgent | undefined;
	const linker = makeLinker({
		"snapshot:dependent": `
			import { increment, state } from "snapshot:counter";
			export const value = increment() * 10;
			state.history.push("dependent");`,
	});
	const payload = await Agent.createSnapshot({
		entrypoints: [ "snapshot:counter", "snapshot:dependent" ],
		linker: {
			...linker,
			loader: agent => {
				compiler = agent;
				return linker.loader(agent);
			},
		},
	});
	assert.ok(payload.byteLength > 0);
	// The creator is closed after the snapshot
	assert.throws(() => compiler!.compileModule("export {}"), { message: "Snapshot creator is closed" });

	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	const snapshotModules = new Map(realm.acquireModules());
	assert.deepEqual([ ...snapshotModules.keys() ].sort(), [ "snapshot:counter", "snapshot:dependent" ]);
	for (const [ name, module ] of snapshotModules) {
		assert.equal(module.specifier, name);
		assert.deepEqual(module.requests, []);
	}

	// Evaluated state survives, including the heap object shared between the two modules
	assert.deepEqual(await evaluateResult(agent, realm, `
		import { count, state } from "snapshot:counter";
		import { value } from "snapshot:dependent";
		globalThis.result = { count, value, history: state.history, evaluations: globalThis.evaluations };`), {
		count: 2,
		value: 20,
		history: [ "evaluated", "dependent" ],
		evaluations: 1,
	});
});

await test("snapshot modules in each realm", async () => {
	const payload = await Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	assert.equal(realm.acquireModules().length, 1);
	assert.equal(realm.acquireModules().length, 1);

	// Each realm is created from the snapshot and has its own
	const second = expect(await agent.createRealm());
	assert.equal(second.acquireModules().length, 1);

	await using plain = await Agent.create();
	assert.equal(expect(await plain.createRealm()).acquireModules().length, 0);
});

await test("snapshot creation errors", async () => {
	const linker = makeLinker({
		"snapshot:missing": 'import "snapshot:nowhere";',
		"snapshot:throws": 'throw new Error("snapshot error");',
		"snapshot:syntax": "export const =;",
	});
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:missing" ], linker }),
		{ message: "Cannot find module 'snapshot:nowhere' imported from snapshot:missing" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:throws" ], linker }),
		{ message: "snapshot error" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:syntax" ], linker }),
		{ message: "Unexpected token '='" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:async" ], linker }),
		{ message: "Snapshot module is async" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker: { ...linker, resolver: () => { throw new Error("linker error"); } } }),
		{ message: "linker error" });
	// Nothing above leaked the creator's thread
	await Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker });
});

await test("concurrent snapshot creation", async () => {
	const payloads = await Promise.all([ 1, 2, 3 ].map(() => Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker })));
	for (const payload of payloads) {
		await using agent = await Agent.create({ snapshot: { payload } });
		const realm = expect(await agent.createRealm());
		assert.equal(realm.acquireModules().length, 1);
	}
});

await test("runtime module in a snapshot", async () => {
	const payload = await Agent.createSnapshot({ entrypoints: [ "snapshot:runtime" ], linker: runtimeLinker });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	// A function and a class from the snapshot's runtime module, called by the restored agent
	assert.deepEqual(await evaluateResult(agent, realm, `
		import { now, started, Zone } from "snapshot:runtime";
		const zone = new Zone({ timeout: 100 });
		globalThis.result = { started: typeof started, now: typeof now(), later: now() >= started, zone: zone.timeout <= 100 };`),
	{ started: "number", now: "number", later: true, zone: true });

	// The preamble names the natives the snapshot references. One this build doesn't know is rejected
	// before v8 sees the blob.
	const foreign = payload.slice();
	foreign[8] = foreign[8]! ^ 1;
	assert.throws(() => Agent.create({ snapshot: { payload: foreign } }), { message: "Invalid snapshot" });
});

await test("unhandled rejection handler in a snapshot", async () => {
	const linker = makeRuntimeLinker({
		"snapshot:rejections": `
			import { realm } from "isolated-vm:runtime";
			globalThis.rejections = [];
			realm.unhandledPromiseRejectionHandler = reason => rejections.push(reason);`,
	});
	const payload = await Agent.createSnapshot({ entrypoints: [ "snapshot:rejections" ], linker });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	await evaluateResult(agent, realm, `
		Promise.reject(1);
		Promise.reject(2).catch(() => {});
		globalThis.result = null;`);
	assert.deepEqual(await evaluateResult(agent, realm, "globalThis.result = rejections;"), [ 1 ]);
});

await test("runtime functions which need an agent are unavailable in a snapshot", async () => {
	const linker = makeRuntimeLinker({
		"snapshot:runtime-agent": `
			import { agent } from "isolated-vm:runtime";
			agent.enqueueMicrotask(() => {});`,
	});
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:runtime-agent" ], linker }),
		{ message: "Not available during snapshot creation" });
});

await test("scripts cannot be compiled in a snapshot", async () => {
	const linker = makeRuntimeLinker({
		"snapshot:runtime-script": `
			import { agent } from "isolated-vm:runtime";
			agent.compileScript("1");`,
	});
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:runtime-script" ], linker }),
		{ message: "Not available during snapshot creation" });
});

await test("runtime objects cannot be snapshotted", async () => {
	const linker = makeRuntimeLinker({
		"snapshot:runtime-object": `
			import { StringWriter } from "isolated-vm:runtime";
			export const writer = new StringWriter();`,
	});
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:runtime-object" ], linker }),
		{ message: "Snapshot contains a host object" });
	// The creator's thread is not leaked
	await Agent.createSnapshot({ entrypoints: [ "snapshot:runtime" ], linker });
});

await test("SharedArrayBuffer in a warmup", async () => {
	const linker = makeLinker({
		"snapshot:shared": "export const shared = new SharedArrayBuffer(8);",
		"warmup:shared": `
			import { fibonacci } from "snapshot:lazy";
			const shared = new SharedArrayBuffer(16, { maxByteLength: 32 });
			const view = new Int32Array(shared);
			Atomics.add(view, 0, fibonacci(10));
			shared.grow(32);
			globalThis.shared = shared;`,
	});
	// v8 leaves `SharedArrayBuffer` out of a serializer's context, so the entrypoints can't use it
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:shared" ], linker }),
		{ message: "SharedArrayBuffer is not defined" });
	// The warmup context is discarded, so it has it
	const entrypoints = [ "snapshot:lazy" ];
	const payload = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:shared" ] });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	assert.deepEqual(await evaluateResult(agent, realm, `
		const view = new Int32Array(new SharedArrayBuffer(4));
		Atomics.store(view, 0, 1);
		globalThis.result = { warm: globalThis.shared, value: view[0] };`), { warm: undefined, value: 1 });
});

await test("warmup keeps compiled functions and discards everything else", async () => {
	const linker = makeLinker({
		"warmup:idle": 'import "snapshot:lazy";',
		"warmup:counter": `
			import { increment, state } from "snapshot:counter";
			import { fibonacci } from "snapshot:lazy";
			for (let ii = 0; ii < 100; ++ii) {
				increment();
				fibonacci(10);
			}
			state.history.push("warmup");
			globalThis.warm = true;`,
	});
	const entrypoints = [ "snapshot:counter", "snapshot:lazy" ];
	const idle = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:idle" ] });
	const warm = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:counter" ] });
	// `fibonacci` was compiled by the warmup
	assert.ok(warm.byteLength > idle.byteLength + 256);

	await using agent = await Agent.create({ snapshot: { payload: warm } });
	const realm = expect(await agent.createRealm());
	assert.deepEqual(realm.acquireModules().map(([ name ]) => name).sort(), entrypoints.toSorted());
	assert.deepEqual(await evaluateResult(agent, realm, `
		import { count, state } from "snapshot:counter";
		import { fibonacci } from "snapshot:lazy";
		globalThis.result = { count, history: state.history, warm: globalThis.warm, fibonacci: fibonacci(10) };`), {
		count: 1,
		history: [ "evaluated" ],
		warm: undefined,
		fibonacci: 55,
	});
});

await test("warmups may import any module", async () => {
	const linker = makeLinker({
		"snapshot:install": `
			import { fibonacci } from "snapshot:lazy";
			globalThis.fibonacci = fibonacci;`,
		"warmup:helper": `
			globalThis.helperEvaluations = (globalThis.helperEvaluations ?? 0) + 1;
			export const repeat = (count, fn) => { for (let ii = 0; ii < count; ++ii) fn(); };`,
		"warmup:idle": 'import "warmup:helper";',
		"warmup:lazy": `
			import { fibonacci } from "snapshot:lazy";
			import { repeat } from "warmup:helper";
			if (fibonacci !== globalThis.fibonacci) {
				throw new Error("warmup imported another instance");
			}
			repeat(100, () => fibonacci(10));`,
	});
	// `snapshot:lazy` is in the snapshot only through `snapshot:install`, and `warmup:helper` is
	// imported only by the warmups
	const entrypoints = [ "snapshot:install" ];
	const idle = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:idle" ] });
	const warm = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:lazy", "warmup:idle" ] });
	// `fibonacci` was compiled by the warmup
	assert.ok(warm.byteLength > idle.byteLength + 256);

	// Neither the warmups nor the module they alone import are in the snapshot
	await using agent = await Agent.create({ snapshot: { payload: warm } });
	const realm = expect(await agent.createRealm());
	assert.deepEqual(realm.acquireModules().map(([ name ]) => name), entrypoints);
	assert.deepEqual(await evaluateResult(agent, realm, `
		globalThis.result = { helper: globalThis.helperEvaluations, fibonacci: globalThis.fibonacci(10) };`),
	{ helper: undefined, fibonacci: 55 });
});

await test("warmup which is also an entrypoint", async () => {
	const entrypoints = [ "snapshot:counter" ];
	const payload = await Agent.createSnapshot({ entrypoints, linker, warmup: entrypoints });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	assert.deepEqual(realm.acquireModules().map(([ name ]) => name), entrypoints);
	assert.deepEqual(await evaluateResult(agent, realm, `
		import { count } from "snapshot:counter";
		globalThis.result = { count, evaluations: globalThis.evaluations };`),
	{ count: 1, evaluations: 1 });
});

await test("warmup may use runtime objects", async () => {
	const linker = makeRuntimeLinker({
		"warmup:runtime": `
			import { now } from "snapshot:runtime";
			import { StringReader, StringWriter } from "isolated-vm:runtime";
			globalThis.writer = new StringWriter();
			const { destination } = globalThis.writer.write("warm", true);
			new StringReader("utf-8", false, false).read(destination, true);
			now();`,
	});
	const entrypoints = [ "snapshot:runtime" ];
	const snapshot = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:runtime" ] });
	await using agent = await Agent.create({ snapshot: { payload: snapshot } });
	const realm = expect(await agent.createRealm());
	assert.equal(realm.acquireModules().length, 1);
});

await test("warmup errors", async () => {
	const linker = makeLinker({
		"warmup:throws": `
			import "snapshot:counter";
			throw new Error("warmup error");`,
	});
	const entrypoints = [ "snapshot:counter" ];
	await assert.rejects(
		Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:throws" ] }),
		{ message: "warmup error" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints, linker, warmup: [ "snapshot:async" ] }),
		{ message: "Snapshot module is async" });
});

await test("capabilities in a snapshot", async () => {
	// A warmup may import the capability module, like an entrypoint
	const linker = makeLinker({
		"warmup:capability": `
			import { notify } from "test:capability";
			import { invoke } from "snapshot:capability";`,
	});
	const capabilities = {
		"test:capability": new Capability({ call: Capability.sync(() => 1), notify: Capability.void(() => {}) }),
	};
	const entrypoints = [ "snapshot:capability" ];
	const payload = await Agent.createSnapshot({ capabilities, entrypoints, linker, warmup: [ "warmup:capability" ] });
	// Only the shape was read
	await Agent.createSnapshot({ capabilities, entrypoints, linker });

	// The capability module is restored with the entrypoints, and bound to the realm's capability of
	// the same name. The realm's own capabilities are slotted after the snapshot's.
	await using agent = await Agent.create({ snapshot: { payload } });
	const notified: unknown[] = [];
	const realm = expect(await agent.createRealm({
		capabilities: {
			"test:own": new Capability({ call: Capability.sync(() => 2) }),
			// Exports in another order are the same shape
			"test:capability": new Capability({ notify: Capability.void(value => { notified.push(value); }), call: Capability.sync(() => 3) }),
		},
	}));
	assert.deepEqual(realm.acquireModules().map(([ name ]) => name).sort(), [ "snapshot:capability", "test:capability", "test:own" ]);
	assert.deepEqual(await evaluateResult(agent, realm, `
		import { invoke } from "snapshot:capability";
		import { notify } from "test:capability";
		import { call } from "test:own";
		notify("notified");
		globalThis.result = { own: call(), invoked: invoke() };`),
	{ own: 2, invoked: 3 });
	assert.deepEqual(notified, [ "notified" ]);
});

await test("restored capabilities must match the snapshot", async () => {
	const capabilities = {
		"test:capability": new Capability({ call: Capability.sync(() => 1), notify: Capability.void(() => {}) }),
	};
	const payload = await Agent.createSnapshot({ capabilities, entrypoints: [ "snapshot:capability" ], linker });
	await using agent = await Agent.create({ snapshot: { payload } });
	await assert.rejects(
		agent.createRealm(),
		{ message: "Missing snapshot capability: 'test:capability'" });
	await assert.rejects(
		agent.createRealm({ capabilities: { "test:capability": new Capability({ call: Capability.sync(() => 1) }) } }),
		{ message: "Snapshot capability exports differ: 'test:capability'" });
	await assert.rejects(
		agent.createRealm({ capabilities: { "test:capability": new Capability({ call: Capability.sync(() => 1), other: Capability.void(() => {}) }) } }),
		{ message: "Snapshot capability exports differ: 'test:capability'" });
	// The shape doesn't record kinds, so a function of another kind is rejected when it's called
	const realm = expect(await agent.createRealm({
		capabilities: { "test:capability": new Capability({ call: Capability.void(() => {}), notify: Capability.void(() => {}) }) },
	}));
	assert.equal(await evaluateResult(agent, realm, `
		import { invoke } from "snapshot:capability";
		try { invoke(); } catch (error) { globalThis.result = error.message; }`),
	"Capability kind mismatch");
});

await test("capabilities cannot be called while a snapshot is created", async () => {
	const linker = makeLinker({
		"snapshot:capability-call": `
			import { call } from "test:capability";
			call();`,
		"warmup:capability-call": `
			import { invoke } from "snapshot:capability";
			invoke();`,
	});
	const capabilities = {
		"test:capability": new Capability({ call: Capability.sync(() => 1) }),
	};
	await assert.rejects(
		Agent.createSnapshot({ capabilities, entrypoints: [ "snapshot:capability-call" ], linker }),
		{ message: "Not available during snapshot creation" });
	await assert.rejects(
		Agent.createSnapshot({ capabilities, entrypoints: [ "snapshot:capability" ], linker, warmup: [ "warmup:capability-call" ] }),
		{ message: "Not available during snapshot creation" });
});

await test("invalid snapshot", () => {
	// Short blobs would abort the process in `IsValid`
	assert.throws(
		() => Agent.create({ snapshot: { payload: new Uint8Array(16) } }),
		{ message: "Invalid snapshot" });
	assert.throws(
		() => Agent.create({ snapshot: { payload: new Uint8Array(4096).fill(1) } }),
		{ message: "Invalid snapshot" });
});
