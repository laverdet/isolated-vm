import { describe, test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// The realm has the fetch runtime installed
const options = {
	packages: import.meta,
	install: `import "@isolated-vm/runtime/fetch/install";`,
};

await describe("headers", async () => {
	await test("operations", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeScript(() => {
			const headers = new Headers({ "Content-Type": "text/plain", "X-B": " padded\t" });
			headers.append("x-a", "1");
			headers.append("X-A", "2");
			headers.append("Set-Cookie", "a=1");
			headers.append("Set-Cookie", "b=2");
			assert.equal(headers.get("X-a"), "1, 2");
			assert.equal(headers.get("x-b"), "padded");
			assert.equal(headers.get("missing"), null);
			assert.ok(headers.has("CONTENT-TYPE"));
			assert.deepEqual(headers.getSetCookie(), [ "a=1", "b=2" ]);
			// Sorted by lowercase name, with everything but `set-cookie` combined
			assert.deepEqual([ ...headers ], [
				[ "content-type", "text/plain" ],
				[ "set-cookie", "a=1" ],
				[ "set-cookie", "b=2" ],
				[ "x-a", "1, 2" ],
				[ "x-b", "padded" ],
			]);
			headers.set("x-a", "3");
			headers.delete("set-cookie");
			assert.deepEqual([ ...headers.keys() ], [ "content-type", "x-a", "x-b" ]);
			assert.deepEqual([ ...headers.values() ], [ "text/plain", "3", "padded" ]);
			assert.deepEqual([ ...new Headers([ [ "b", "2" ], [ "a", "1" ] ]) ], [ [ "a", "1" ], [ "b", "2" ] ]);
			assert.deepEqual([ ...new Headers(headers) ], [ ...headers ]);
			assert.equal(Object.prototype.toString.call(headers), "[object Headers]");
			assert.equal(Object.prototype.toString.call(headers.entries()), "[object Headers Iterator]");
		});
	});

	await test("validation", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeScript(() => {
			const headers = new Headers();
			assert.throws(() => headers.append("", "value"), TypeError);
			assert.throws(() => headers.append("a b", "value"), TypeError);
			assert.throws(() => headers.append("name", "line\nbreak"), TypeError);
			assert.throws(() => headers.append("name", "\u0100"), TypeError);
			assert.throws(() => headers.get("ä"), TypeError);
			assert.throws(() => new Headers([ [ "name" ] ] as never), TypeError);
			assert.throws(() => new Headers([ [ "name", "value", "extra" ] ] as never), TypeError);
			// `@@iterator` is read once
			let reads = 0;
			const init = {
				get [Symbol.iterator]() {
					++reads;
					return function*() { yield [ "name", "value" ]; };
				},
			};
			assert.equal(new Headers(init as never).get("name"), "value");
			assert.equal(reads, 1);
			assert.throws(() => new Headers(null as never), TypeError);
			assert.throws(() => new Headers("name" as never), TypeError);
			assert.throws(() => new Headers({ [Symbol("name")]: "value" }), TypeError);
			headers.append("name", "\u00ff");
			assert.equal(headers.get("name"), "\u00ff");
		});
	});

	await test("iteration observes changes", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeScript(() => {
			const headers = new Headers([ [ "b", "1" ], [ "c", "2" ] ]);
			const seen: string[] = [];
			for (const [ name ] of headers) {
				seen.push(name);
				if (name === "b") {
					headers.append("d", "3");
				}
			}
			assert.deepEqual(seen, [ "b", "c", "d" ]);
		});
	});
});
