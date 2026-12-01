import type { CompilerAgent, Module } from "@isolated-vm/experimental";
import type { Loader } from "@isolated-vm/experimental/utility/linker";
import * as assert from "node:assert/strict";
import { test } from "node:test";
import { Agent, expect, expectComplete } from "@isolated-vm/experimental";
import { makeCachedLoader, makeLinker } from "@isolated-vm/experimental/utility/linker";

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
	"snapshot:async": "await 0;",
};

/** Compiles from `sources`, once per specifier */
const loader: Loader = agent => async name => {
	const source = sources[name];
	if (source !== undefined) {
		return expectComplete(await agent.compileModule(source, { origin: { name } }));
	}
};
const linker: Module.Linker = makeLinker(() => specifier => specifier, makeCachedLoader(loader));

await test("snapshot round trip", async () => {
	let compiler: CompilerAgent | undefined;
	const snapshot = await Agent.createSnapshot({
		entrypoints: [ "snapshot:counter", "snapshot:dependent" ],
		linker: agent => {
			compiler = agent;
			return linker(agent);
		},
	});
	assert.ok(snapshot.byteLength > 0);
	// The creator is closed after the snapshot
	assert.throws(() => compiler!.compileModule("export {}"), { message: "Snapshot creator is closed" });

	await using agent = await Agent.create({ snapshot });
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
	const snapshot = await Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker });
	await using agent = await Agent.create({ snapshot });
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
		TypeError);
	await assert.rejects(
		Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker: () => () => { throw new Error("linker error"); } }),
		{ message: "linker error" });
	// Nothing above leaked the creator's thread
	await Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker });
});

await test("concurrent snapshot creation", async () => {
	const snapshots = await Promise.all([ 1, 2, 3 ].map(() => Agent.createSnapshot({ entrypoints: [ "snapshot:counter" ], linker })));
	for (const snapshot of snapshots) {
		await using agent = await Agent.create({ snapshot });
		const realm = expect(await agent.createRealm());
		assert.equal(expect(await realm.snapshotModules()).length, 1);
	}
});

await test("invalid snapshot", () => {
	// Short blobs would abort the process in `IsValid`
	assert.throws(() => Agent.create({ snapshot: new Uint8Array(16) }), { message: "Invalid snapshot" });
	assert.throws(() => Agent.create({ snapshot: new Uint8Array(4096).fill(1) }), { message: "Invalid snapshot" });
});
