import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

const options = {
	packages: import.meta,
	install: `
		import "@isolated-vm/runtime/html/install/base64";
		import "@isolated-vm/runtime/html/install/exception";`,
};

await test("DOMException", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		const error = new DOMException("message", "AbortError");
		assert.ok(error instanceof Error);
		assert.ok(Error.isError(error));
		assert.equal(Object.getPrototypeOf(DOMException), Function.prototype);
		assert.deepEqual([ error.name, error.message, error.code ], [ "AbortError", "message", DOMException.ABORT_ERR ]);
		assert.deepEqual(Object.keys(error), []);
		assert.equal(Object.prototype.toString.call(error), "[object DOMException]");
		assert.equal(String(error), "AbortError: message");
		assert.equal(new DOMException().name, "Error");
		assert.equal(new DOMException("message", "Unknown").code, 0);
		assert.equal(new DOMException("message", "__proto__").code, 0);
		assert.throws(() => DOMException.prototype.name, TypeError);
		// The trace starts at the caller, under a header from `name` and `message`
		const stack = function where() { return new DOMException("message", "AbortError").stack!; }();
		assert.ok(/^AbortError: message\n {4}at where /.test(stack));
	});
});

await test("DOMException thrown by the runtime", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		try {
			atob("?");
			assert.fail();
		} catch (error) {
			assert.ok(error instanceof DOMException);
			assert.deepEqual([ error.name, error.code ], [ "InvalidCharacterError", 5 ]);
		}
	});
});
