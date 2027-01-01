import { describe, test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// The realm has the file API and `FormData` installed
const options = {
	packages: import.meta,
	install: `
		import "@isolated-vm/runtime/fileapi/install";
		import "@isolated-vm/runtime/xhr/install";`,
};

await describe("form data", async () => {
	await test("conversion", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeScript(() => {
			const formData = new FormData();
			assert.equal(Object.prototype.toString.call(formData), "[object FormData]");
			assert.equal(Object.prototype.toString.call(formData.entries()), "[object FormData Iterator]");
			// Names, values and file names are scalar value strings
			formData.append("na\ud800me", "val\ud800ue");
			assert.equal(formData.get("na\ufffdme"), "val\ufffdue");
			formData.append("blob", new Blob(), "fi\ud800le");
			assert.equal((formData.get("blob") as File).name, "fi\ufffdle");
			// A file which is given another name keeps the rest
			const file = new File([ "abc" ], "file.txt", { type: "text/x-test", lastModified: 123 });
			formData.set("file", file, "other.txt");
			const renamed = formData.get("file") as File;
			assert.equal(renamed.type, "text/x-test");
			assert.equal(renamed.size, 3);
			formData.set("file", file, undefined);
			assert.equal(formData.get("file"), file);
			// A file name is for a blob
			assert.throws(() => formData.append("string", "value" as never, "name"), TypeError);
			assert.throws(() => formData.set("string", "value" as never, undefined), TypeError);
			// The name is converted before the value, and the value before the file name
			const order: string[] = [];
			const stringify = (name: string) => ({ toString: () => { order.push(name); return name; } }) as never;
			formData.append(stringify("name"), stringify("value"));
			formData.append(stringify("name"), new Blob(), stringify("filename"));
			assert.deepEqual(order, [ "name", "value", "name", "filename" ]);
			const receiver = {};
			formData.forEach(function(this: unknown, value, name, parent) {
				assert.equal(this, receiver);
				assert.equal(parent, formData);
				assert.ok(formData.getAll(name).includes(value));
			}, receiver);
			// There are no forms
			assert.throws(() => new FormData({} as never), TypeError);
			assert.throws(() => new FormData(undefined, {} as never), TypeError);
			assert.throws(() => (formData.append as (name: string) => void)("a"), TypeError);
			assert.throws(() => formData.get.call({}, "a"), TypeError);
		});
	});
});
