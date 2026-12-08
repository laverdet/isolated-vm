import type { CompilerAgent, Module } from "@isolated-vm/experimental";
import type { Loader } from "@isolated-vm/experimental/utility/linker";
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Agent, expect, expectComplete } from "@isolated-vm/experimental";
import { makeCachedLoader, makeCompositeLinker } from "@isolated-vm/experimental/utility/linker";

const sources: Record<string, string> = {
	"snapshot:counter": `
		export let count = 0;
		export const increment = () => ++count;
		export const state = { history: [ "evaluated" ] };
		globalThis.evaluations = (globalThis.evaluations ?? 0) + 1;
		increment();`,
	"snapshot:dependent": `
		import { increment, state } from "snapshot:counter";
		export const value = increment() * 10;
		state.history.push("dependent");`,
	"snapshot:missing": 'import "snapshot:nowhere";',
	"snapshot:throws": 'throw new Error("snapshot error");',
	"snapshot:syntax": "export const =;",
	"snapshot:async": 'await undefined; globalThis.asyncResult = "settled";',
	"snapshot:runtime": `
		import { clockTime, Zone } from "isolated-vm:runtime";
		export { Zone };
		export const started = clockTime();
		export const now = () => clockTime();`,
	"snapshot:runtime-agent": `
		import { enqueueMicrotask } from "isolated-vm:runtime";
		enqueueMicrotask(() => {});`,
	"snapshot:runtime-object": `
		import { StringWriter } from "isolated-vm:runtime";
		export const writer = new StringWriter();`,
	"snapshot:lazy": `
		export function fibonacci(count) {
			let [ previous, current ] = [ 0, 1 ];
			for (let ii = 0; ii < count; ++ii) {
				[ previous, current ] = [ current, previous + current ];
			}
			return previous;
		}`,
	"snapshot:install": `
		import { fibonacci } from "snapshot:lazy";
		globalThis.fibonacci = fibonacci;`,
	"warmup:idle": 'import "snapshot:lazy";',
	"warmup:lazy": `
		import { fibonacci } from "snapshot:lazy";
		fibonacci(10);`,
	"warmup:counter": `
		import { increment, state } from "snapshot:counter";
		import { fibonacci } from "snapshot:lazy";
		for (let ii = 0; ii < 100; ++ii) {
			increment();
			fibonacci(10);
		}
		state.history.push("warmup");
		globalThis.warm = true;`,
	"warmup:runtime": `
		import { now } from "snapshot:runtime";
		import { StringReader, StringWriter } from "isolated-vm:runtime";
		globalThis.writer = new StringWriter();
		const { destination } = globalThis.writer.write("warm", true);
		new StringReader("utf-8", false, false).read(destination, true);
		now();`,
	"warmup:throws": `
		import "snapshot:counter";
		throw new Error("warmup error");`,
};

/** Compiles from `sources`, once per name */
const loader: Loader = agent => async name => {
	const source = sources[name];
	if (source !== undefined) {
		return expectComplete(await agent.compileModule(source, { origin: { name } }));
	}
};
const linker: Module.Linker = {
	resolver: specifier => specifier,
	loader: makeCachedLoader(loader),
};

/** `linker`, plus the runtime module of the snapshot */
const runtimeLinker: Module.Linker = makeCompositeLinker(
	{
		resolver: specifier => specifier === "isolated-vm:runtime" ? specifier : undefined,
		loader: creator => {
			const runtime = creator.instantiateRuntime().then(expect);
			return name => name === "isolated-vm:runtime" ? runtime : undefined;
		},
	},
	linker,
);

await test("snapshot round trip", async () => {
	let compiler: CompilerAgent | undefined;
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
	const snapshotModules = new Map(expect(await realm.snapshotModules()));
	assert.deepEqual([ ...snapshotModules.keys() ], [ "snapshot:counter", "snapshot:dependent" ]);
	assert.deepEqual([ ...snapshotModules.values() ].map(module => module.specifier), [ "snapshot:counter", "snapshot:dependent" ]);
	assert.deepEqual([ ...snapshotModules.values() ].map(module => module.requests), [ [], [] ]);

	// Evaluated state survives, including the heap object shared between the two modules
	const main = expectComplete(await agent.compileModule(`
		import { count, state } from "snapshot:counter";
		import { value } from "snapshot:dependent";
		globalThis.result = { count, value, history: state.history, evaluations: globalThis.evaluations };`));
	await main.link(realm, specifier => snapshotModules.get(specifier));
	expectComplete(await main.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	assert.deepEqual(await expect(await global.get("result")).copy(), {
		count: 2,
		value: 20,
		history: [ "evaluated", "dependent" ],
		evaluations: 1,
	});
});

await test("snapshot modules are claimed once per realm", async () => {
	const payload = await Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	const modules = realm.snapshotModules();
	await assert.rejects(realm.snapshotModules(), { message: "Snapshot modules are not available" });
	assert.equal(expect(await modules).length, 1);

	// Each realm is created from the snapshot and gets its own claim
	const second = expect(await agent.createRealm());
	assert.equal(expect(await second.snapshotModules()).length, 1);

	await using plain = await Agent.create();
	await assert.rejects(expect(await plain.createRealm()).snapshotModules(), { message: "Snapshot modules are not available" });
});

await test("snapshot creation errors", async () => {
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
		assert.equal(expect(await realm.snapshotModules()).length, 1);
	}
});

await test("runtime module in a snapshot", async () => {
	const payload = await Agent.createSnapshot({ entrypoints: [ "snapshot:runtime" ], linker: runtimeLinker });
	await using agent = await Agent.create({ snapshot: { payload } });
	const realm = expect(await agent.createRealm());
	const snapshotModules = new Map(expect(await realm.snapshotModules()));
	// A function and a class from the snapshot's runtime module, called by the restored agent
	const main = expectComplete(await agent.compileModule(`
		import { now, started, Zone } from "snapshot:runtime";
		const zone = new Zone({ timeout: 100 });
		globalThis.result = { started: typeof started, now: typeof now(), later: now() >= started, zone: zone.timeout <= 100 };`));
	await main.link(realm, specifier => snapshotModules.get(specifier));
	expectComplete(await main.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	assert.deepEqual(await expect(await global.get("result")).copy(), { started: "number", now: "number", later: true, zone: true });

	// The preamble names the natives the snapshot references. One this build doesn't know is rejected
	// before v8 sees the blob.
	const foreign = payload.slice();
	foreign[8] = foreign[8]! ^ 1;
	assert.throws(() => Agent.create({ snapshot: { payload: foreign } }), { message: "Invalid snapshot" });
});

await test("runtime functions which need an agent are unavailable in a snapshot", async () => {
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:runtime-agent" ], linker: runtimeLinker }),
		{ message: "Not available during snapshot creation" });
});

await test("runtime objects cannot be snapshotted", async () => {
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:runtime-object" ], linker: runtimeLinker }),
		{ message: "Snapshot contains a host object" });
	// The creator's thread is not leaked
	await Agent.createSnapshot({ entrypoints: [ "snapshot:runtime" ], linker: runtimeLinker });
});

await test("warmup keeps compiled functions and discards everything else", async () => {
	const entrypoints = [ "snapshot:counter", "snapshot:lazy" ];
	const idle = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:idle" ] });
	const warm = await Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:counter" ] });
	// `fibonacci` was compiled by the warmup
	assert.ok(warm.byteLength > idle.byteLength + 256);

	await using agent = await Agent.create({ snapshot: { payload: warm } });
	const realm = expect(await agent.createRealm());
	const snapshotModules = new Map(expect(await realm.snapshotModules()));
	assert.deepEqual([ ...snapshotModules.keys() ], entrypoints);
	const main = expectComplete(await agent.compileModule(`
		import { count, state } from "snapshot:counter";
		import { fibonacci } from "snapshot:lazy";
		globalThis.result = { count, history: state.history, warm: globalThis.warm, fibonacci: fibonacci(10) };`));
	await main.link(realm, specifier => snapshotModules.get(specifier));
	expectComplete(await main.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	assert.deepEqual(await expect(await global.get("result")).copy(), {
		count: 1,
		history: [ "evaluated" ],
		warm: undefined,
		fibonacci: 55,
	});
});

await test("warmups may only import entrypoints", async () => {
	// `snapshot:lazy` is in the snapshot, but only through `snapshot:install`
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:install" ], linker, warmup: [ "warmup:lazy" ] }),
		{ message: "Module 'snapshot:lazy' imported from warmup:lazy is not a snapshot entrypoint" });
	await Agent.createSnapshot({ entrypoints: [ "snapshot:install", "snapshot:lazy" ], linker, warmup: [ "warmup:lazy" ] });
});

await test("warmup may use runtime objects", async () => {
	const entrypoints = [ "snapshot:runtime", "isolated-vm:runtime" ];
	const warmup = [ "warmup:runtime" ];
	const snapshot = await Agent.createSnapshot({ entrypoints, linker: runtimeLinker, warmup });
	await using agent = await Agent.create({ snapshot: { payload: snapshot } });
	const realm = expect(await agent.createRealm());
	assert.equal(expect(await realm.snapshotModules()).length, 2);
});

await test("warmup errors", async () => {
	const entrypoints = [ "snapshot:counter" ];
	await assert.rejects(
		Agent.createSnapshot({ entrypoints, linker, warmup: [ "warmup:throws" ] }),
		{ message: "warmup error" });
	await assert.rejects(
		Agent.createSnapshot({ entrypoints, linker, warmup: [ "snapshot:async" ] }),
		{ message: "Snapshot module is async" });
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
