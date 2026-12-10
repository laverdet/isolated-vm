import { fileURLToPath } from "node:url";
import { Agent, NativeModule, expect, expectComplete } from "@isolated-vm/experimental";

// ".so", ".dylib" or ".dll" is added automatically
const addon = await NativeModule.create(fileURLToPath(new URL("build/addon_example", import.meta.url)), { origin: "module:example" });
await using agent = await Agent.create();
const realm = expect(await agent.createRealm());
const native = expect(await addon.instantiate(realm));
const module = expectComplete(await agent.compileModule('import { test } from "module:example"; test("hello sandbox");'));
await module.link(realm, () => native);
expectComplete(await module.evaluate(realm));
