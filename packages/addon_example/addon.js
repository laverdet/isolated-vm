import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { fileURLToPath } from "node:url";
import { Agent, NativeModule, expect, expectComplete } from "@isolated-vm/experimental";

const require = createRequire(import.meta.url);
const pathFragment = fileURLToPath(new URL("build/addon_example", import.meta.url));

// napi module
{
	const addon = require(`${pathFragment}.node`);
	assert.equal(addon.constant, "constant string");
	assert.equal(addon.test("hello napi"), 123);
}

// `@auto_js/v8` module, against nodejs headers
{
	const addon = require(fileURLToPath(new URL("build/addon_v8.node", import.meta.url)));
	assert.equal(addon.constant, "constant string");
	assert.equal(addon.test("hello v8"), 123);
}

// `@isolated-vm/experimental` module
{
	const addon = await NativeModule.create(pathFragment, { origin: "module:example", suffix: ".node" });
	const agent = await Agent.create();
	const realm = expect(await agent.createRealm());
	const native = expect(await addon.instantiate(realm));
	const module = expectComplete(await agent.compileModule(
		'import { constant, test } from "module:example"; globalThis.constant = constant; globalThis.result = test;'));
	await module.link(realm, () => native);
	expectComplete(await module.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	assert.equal(await (await global.get("constant")).copy(), "constant string");
	const result = await global.get("result");
	assert.equal(expectComplete(await result.invoke([ "hello sandbox" ])), 123);
}
console.log("ok");
