import * as assert from "node:assert/strict";
import { test } from "node:test";
import { TestAgent, expectComplete } from "@isolated-vm/experimental/test/fixtures";

declare const modules: Map<string, unknown>;

const install = `
	globalThis.calls = [];
	globalThis.modules = new Map();
	rt.realm.dynamicImportHandler = async (...args) => {
		calls.push(args);
		return modules.get(args[0]);
	};`;

await test("dynamic import through realm handler", async () => {
	await using vm = await TestAgent.create({ install });
	const module = expectComplete(await vm.agent.compileModule("export const value = 42;"));
	await module.link(vm.realm, vm.linker);
	const register = await vm.defineFunction((name: string, module: unknown) => { modules.set(name, module); });
	expectComplete(await register.invoke([ "answer", module ]));
	const result = await vm.unsafeModule({ origin: { name: "test:importer" } }, async () => {
		// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
		const namespace = await import(`${"answer"}`, { with: { type: "answer" } }) as { value: unknown };
		return namespace.value;
	});
	assert.equal(result, 42);
	assert.deepEqual(await vm.copy("calls"), [ [ "answer", "test:importer", { type: "answer" } ] ]);
});

await test("dynamic import without handler rejects", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeModule(async () => {
		// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
		await assert.rejects(import(`${"answer"}`), TypeError);
	});
});

await test("dynamic import of an unlinked module rejects", async () => {
	await using vm = await TestAgent.create({ install });
	const module = expectComplete(await vm.agent.compileModule("export {};"));
	const register = await vm.defineFunction((name: string, module: unknown) => { modules.set(name, module); });
	expectComplete(await register.invoke([ "unlinked", module ]));
	await vm.unsafeModule(async () => {
		// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
		await assert.rejects(import(`${"unlinked"}`), { message: "Module has not been linked" });
	});
});

await test("throw from dynamically imported module is not an unhandled rejection", async () => {
	await using vm = await TestAgent.create({ install: `${install}
		globalThis.rejections = [];
		rt.realm.unhandledPromiseRejectionHandler = reason => { rejections.push(reason); };` });
	const module = expectComplete(await vm.agent.compileModule('throw new Error("boom");'));
	await module.link(vm.realm, vm.linker);
	const register = await vm.defineFunction((name: string, module: unknown) => { modules.set(name, module); });
	expectComplete(await register.invoke([ "boom", module ]));
	await vm.unsafeModule(async () => {
		// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
		await assert.rejects(import(`${"boom"}`), { message: "boom" });
	});
	assert.deepEqual(await vm.copy("rejections"), []);
});

await test("throw from dynamic import handler rejects", async () => {
	await using vm = await TestAgent.create({ install: `
		rt.realm.dynamicImportHandler = () => { throw new Error("handler"); };` });
	await vm.unsafeModule(async () => {
		// eslint-disable-next-line @typescript-eslint/no-unnecessary-template-expression
		await assert.rejects(import(`${"answer"}`), { message: "handler" });
	});
});

await test("dynamic import handler is readable and clearable", async () => {
	await using vm = await TestAgent.create();
	await vm.unsafeScript(() => {
		assert.equal(rt.realm.dynamicImportHandler, undefined);
		const handler = () => { throw new Error(); };
		rt.realm.dynamicImportHandler = handler;
		assert.equal(rt.realm.dynamicImportHandler, handler);
		rt.realm.dynamicImportHandler = undefined;
		assert.equal(rt.realm.dynamicImportHandler, undefined);
		assert.throws(() => { rt.realm.dynamicImportHandler = 1 as never; }, TypeError);
	});
});
