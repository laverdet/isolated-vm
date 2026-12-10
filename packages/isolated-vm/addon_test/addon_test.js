import assert from "node:assert/strict";
import { createRequire } from "node:module";
import process from "node:process";

// node addon_test.js [napi] <addon_test.node>
const require = createRequire(import.meta.url);
const library = process.argv[process.argv.length - 1];

// napi module
const testNapi = () => {
	const addon = require(library);
	assert.equal(addon.constant, "constant string");
	assert.equal(addon.test("hello"), 5);
	assert.throws(() => addon.throws("boom"), { name: "TypeError", message: "boom" });
};

if (process.argv[2] === "napi") {
	// This process never loads isolated-vm
	testNapi();
} else {
	// napi module & `NativeModule` in the same process
	const { Agent, NativeModule, expect, expectComplete } = await import("@isolated-vm/experimental");
	testNapi();
	await using agent = await Agent.create();
	const realm = expect(await agent.createRealm());
	const addon = await NativeModule.create(library.slice(0, -".node".length), { origin: "module:addon_test", suffix: ".node" });
	const native = expect(await addon.instantiate(realm));
	const module = expectComplete(await agent.compileModule(`
		import { constant, test, throws } from "module:addon_test";
		globalThis.result = (() => {
			try {
				throws("boom");
			} catch (error) {
				return [ constant, test("hello"), error instanceof TypeError, error.message ];
			}
		})();`));
	await module.link(realm, () => native);
	expectComplete(await module.evaluate(realm));
	const global = await realm.acquireGlobalObject();
	assert.deepEqual(await expect(await global.get("result")).copy(), [ "constant string", 5, true, "boom" ]);
}
