import { describe, test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// The realm has the file API and streams installed
const options = {
	packages: import.meta,
	install: `
		import "@isolated-vm/runtime/fileapi/install";
		import "@isolated-vm/runtime/streams/install";`,
};

await describe("blob", async () => {
	await test("parts", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeModule(async () => {
			const bytes = new Uint8Array([ 0x62, 0x63 ]);
			const detached = new ArrayBuffer(4);
			const detachedView = new DataView(detached);
			const detachedArray = new Uint8Array(detached);
			detached.transfer();
			const blob = new Blob([
				"a",
				bytes,
				new Blob([ "d" ]),
				new Uint16Array([ 0x6665 ]).buffer,
				new DataView(new Uint8Array([ 0x00, 0x67, 0x00 ]).buffer, 1, 1),
				detached,
				detachedView,
				detachedArray,
				{ toString: () => "h" } as never,
			], { type: "Text/Plain" });
			// The bytes were copied
			bytes[0] = 0;
			assert.equal(blob.size, 8);
			assert.equal(blob.type, "text/plain");
			assert.equal(await blob.text(), "abcdefgh");
			assert.deepEqual([ ...new Uint8Array(await blob.arrayBuffer()) ], [ 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68 ]);
			assert.deepEqual([ ...await blob.bytes() ], [ 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68 ]);
			assert.equal(Object.prototype.toString.call(blob), "[object Blob]");
			assert.equal(new Blob().size, 0);
			assert.equal(new Blob([ "\ud800" ]).size, 3);
			assert.equal(await new Blob([ "\ufeffa" ]).text(), "a");
			assert.equal(new Blob([], { type: "te\u0000xt" }).type, "");
			assert.equal(await new Blob([ "a\r\nb\rc\nd" ], { endings: "native" }).text(), "a\nb\nc\nd");
			assert.equal(await new Blob([ "a\r\nb" ]).text(), "a\r\nb");
			assert.throws(() => new Blob("string" as never), TypeError);
			assert.throws(() => new Blob({} as never), TypeError);
			assert.throws(() => new Blob([], { endings: "other" as never }), TypeError);
			// Resolving a promise with an object reads the object's `then`, and calls it if it is a
			// function, which lets whoever put one on `Object.prototype` replace the value. So a read
			// must not pass its bytes through a promise on the way to decoding or enqueuing them. This
			// `then` counts the times it is read from bytes.
			let reads = 0;
			// eslint-disable-next-line no-extend-native
			Object.defineProperty(Object.prototype, "then", {
				configurable: true,
				get() {
					reads += Number(this instanceof Uint8Array);
					return undefined;
				},
			});
			try {
				const { textStream } = Blob.prototype as unknown as { textStream: (this: Blob) => ReadableStream<string> };
				assert.equal(await new Blob([ "a" ]).text(), "a");
				assert.deepEqual(await Array.fromAsync(textStream.call(new Blob([ "a" ]))), [ "a" ]);
				assert.equal((await new Blob([ "a" ]).stream().getReader().read()).value?.length, 1);
				assert.equal(reads, 0);
			} finally {
				delete (Object.prototype as { then?: unknown }).then;
			}
		});
	});

	await test("slice", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeModule(async () => {
			const blob = new Blob([ "abc", "def", "ghi" ], { type: "text/plain" });
			const slice = async (...args: Parameters<Blob["slice"]>) => blob.slice(...args).text();
			assert.equal(await slice(), "abcdefghi");
			assert.equal(await slice(2, 7), "cdefg");
			assert.equal(await slice(3, 6), "def");
			assert.equal(await slice(-2), "hi");
			assert.equal(await slice(0, -7), "ab");
			assert.equal(await slice(4, 2), "");
			assert.equal(await slice(100), "");
			// `[Clamp]` rounds halfway to even
			assert.equal(await slice(0.5, 2.5), "ab");
			assert.equal(await slice(1.5, 3.5), "cd");
			assert.equal(await slice(NaN, Infinity), "abcdefghi");
			assert.equal(blob.slice(1, 8).slice(1, 6).size, 5);
			assert.equal(await blob.slice(1, 8).slice(1, 6).text(), "cdefg");
			assert.equal(blob.slice().type, "");
			assert.equal(blob.slice(0, 1, "A/B").type, "a/b");
		});
	});

	await test("stream", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeModule(async () => {
			const large = new Uint8Array(150_000).fill(1);
			const blob = new Blob([ "ab", large, "c" ]);
			const sizes: number[] = [];
			for await (const chunk of blob.stream() as ReadableStream<Uint8Array>) {
				sizes.push(chunk.length);
			}
			// A chunk doesn't span segments, and is at most 64KiB
			assert.deepEqual(sizes, [ 2, 65_536, 65_536, 18_928, 1 ]);
			assert.deepEqual(await Array.fromAsync(new Blob().stream()), []);
			// A character split between chunks decodes whole
			const text = new Blob([ "a", new Uint8Array([ 0xe2, 0x82 ]), new Uint8Array([ 0xac ]), "b" ]);
			const { textStream } = Blob.prototype as never as { textStream: (this: Blob) => ReadableStream<string> };
			assert.deepEqual(await Array.fromAsync(textStream.call(text)), [ "a", "€", "b" ]);
			// Reading rejects for another receiver, and doesn't throw
			await assert.rejects(Blob.prototype.text.call({}), TypeError);
		});
	});
});

await describe("file", async () => {
	await test("properties", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeModule(async () => {
			const before = Date.now();
			const file = new File([ "a", "b" ], "na\ud800me.txt", { type: "Text/Plain" });
			assert.ok(file instanceof Blob);
			assert.equal(file.name, "na\ufffdme.txt");
			assert.equal(file.type, "text/plain");
			assert.equal(await file.text(), "ab");
			assert.ok(file.lastModified >= before && file.lastModified <= Date.now());
			assert.equal(new File([], "name", { lastModified: 12.9 }).lastModified, 12);
			assert.equal(new File([], "name", { lastModified: NaN }).lastModified, 0);
			assert.equal(Object.prototype.toString.call(file), "[object File]");
			// A slice is a plain blob
			assert.equal(Object.getPrototypeOf(file.slice()), Blob.prototype);
			assert.throws(() => new (File as never as new (bits: unknown) => File)([]), TypeError);
			assert.throws(() => new File(undefined as never, "name"), TypeError);
			// Arguments are converted in order, and the members of `BlobPropertyBag` are read first
			const order: string[] = [];
			// eslint-disable-next-line no-new
			new File(
				{ [Symbol.iterator]: () => { order.push("bits"); return [][Symbol.iterator](); } } as never,
				{ toString: () => { order.push("name"); return "name"; } } as never,
				{
					get endings() { order.push("endings"); return undefined; },
					get lastModified() { order.push("lastModified"); return undefined; },
					get type() { order.push("type"); return undefined; },
				} as never);
			assert.deepEqual(order, [ "bits", "name", "endings", "type", "lastModified" ]);
			// `lastModified` is converted before the parts are copied
			const buffer = new ArrayBuffer(4);
			const detaching = new File([ buffer ], "name", {
				lastModified: { valueOf() { buffer.transfer(); return 1; } } as never,
			});
			assert.equal(detaching.size, 0);
			assert.equal(detaching.lastModified, 1);
		});
	});
});
