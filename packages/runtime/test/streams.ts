import type { StreamCapability } from "@isolated-vm/runtime/streams/capability";
import * as hostAssert from "node:assert/strict";
import { Readable } from "node:stream";
import { describe, test } from "node:test";
import { Capability } from "@isolated-vm/experimental";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";
import { makeStreamCapability } from "@isolated-vm/runtime/streams/capability";

// The realm has the streams runtime installed
const options = {
	packages: import.meta,
	install: `
		import "@isolated-vm/runtime/dom/install/event";
		import "@isolated-vm/runtime/dom/install/abort";
		import "@isolated-vm/runtime/streams/install";`,
};

await test("streams: readable", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeModule(async () => {
		const stream = new ReadableStream<number>({
			start(controller) { controller.enqueue(1); controller.enqueue(2); },
			pull(controller) { controller.enqueue(3); controller.close(); },
		});
		assert.deepEqual(await Array.fromAsync(stream), [ 1, 2, 3 ]);
	});
});

await test("streams: pipeline", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeModule(async () => {
		const source = new ReadableStream<string>({
			start(controller) { controller.enqueue("a"); controller.enqueue("b"); controller.close(); },
		});
		const upper = new TransformStream<string, string>({
			transform(chunk, controller) { controller.enqueue(chunk.toUpperCase()); },
		});
		const written: string[] = [];
		const sink = new WritableStream<string>({ write(chunk) { written.push(chunk); } });
		await source.pipeThrough(upper).pipeTo(sink);
		assert.deepEqual(written, [ "A", "B" ]);
	});
});

// A realm whose `openStream(name)` reads the host stream which `open` returns, and whose
// `upload(stream)` writes a realm stream to a host stream which `accept` is called with.
function hostOptions(
	streams: StreamCapability,
	open: (name: string) => ReadableStream<Uint8Array>,
	accept: (stream: ReadableStream<Uint8Array>) => void = () => {},
) {
	return {
		packages: import.meta,
		install: `${options.install}
			import { pipeToSink, readableFromSource } from "@isolated-vm/runtime/streams/bridge";
			import { accept, open } from "test:host";
			import { write } from "isolated-vm:capability/streams";
			globalThis.openStream = name => readableFromSource(open(name));
			globalThis.upload = stream => {
				const { id, done } = pipeToSink(stream);
				accept(id);
				return done;
			};
			globalThis.writeSink = write;`,
		capabilities: {
			"isolated-vm:capability/streams": streams.capability,
			host: {
				open: Capability.sync((name: unknown) => streams.addSource(open(String(name)))),
				accept: Capability.sync((id: unknown) => { accept(streams.acceptSink(Number(id))); }),
			},
		},
	};
}

declare const openStream: (name: string) => ReadableStream<Uint8Array>;
declare const upload: (stream: ReadableStream) => Promise<void>;
declare const writeSink: (sink: number, chunk: Uint8Array) => void;
declare const pendingRead: Promise<ReadableStreamReadResult<Uint8Array>>;

await describe("bridge streams", async () => {
	await test("source", async () => {
		await using streams = makeStreamCapability();
		const chunks = [ Buffer.from("he"), Buffer.from("llo"), Buffer.alloc(150_000, 1) ];
		const open = () => Readable.toWeb(Readable.from(chunks)) as ReadableStream<Uint8Array>;
		await using vm = await TestAgent.create(hostOptions(streams, open));
		const sizes = await vm.unsafeModule(async () => {
			const chunks = await Array.fromAsync(openStream("file"));
			assert.equal(String.fromCharCode(...chunks[0]!), "he");
			return chunks.map(chunk => chunk.byteLength);
		});
		hostAssert.deepEqual(sizes, [ 2, 3, 150_000 ]);
	});

	await test("source is read one chunk ahead, and canceled", async () => {
		await using streams = makeStreamCapability();
		let pulls = 0;
		const pulled = [ Promise.withResolvers<null>(), Promise.withResolvers<null>() ];
		const canceled = Promise.withResolvers<number>();
		const open = () => new ReadableStream<Uint8Array>({
			pull(controller) {
				pulled[pulls]?.resolve(null);
				controller.enqueue(new Uint8Array([ ++pulls ]));
			},
			cancel() { canceled.resolve(pulls); },
		}, { highWaterMark: 0 });
		await using vm = await TestAgent.create(hostOptions(streams, open));
		const done = vm.unsafeModule(async () => {
			const reader = openStream("file").getReader();
			await promiseFor("first pull");
			assert.deepEqual([ ...(await reader.read()).value! ], [ 1 ]);
			await promiseFor("second pull");
			await reader.cancel();
		});
		// The first chunk is requested before anything reads the stream
		await pulled[0]!.promise;
		await vm.withResolvers("first pull").resolve();
		// Reading that chunk requests one more, and no others
		await pulled[1]!.promise;
		await vm.withResolvers("second pull").resolve();
		await done;
		hostAssert.equal(await canceled.promise, 2);
	});

	await test("source error", async () => {
		await using streams = makeStreamCapability();
		const open = () => new ReadableStream<Uint8Array>({
			pull(controller) { controller.error(new Error("disk")); },
		});
		await using vm = await TestAgent.create(hostOptions(streams, open));
		await vm.unsafeModule(async () => {
			await assert.rejects(openStream("file").getReader().read(), { message: "disk" });
		});
	});

	await test("sink", async () => {
		await using streams = makeStreamCapability();
		const accepted = Promise.withResolvers<ReadableStream<Uint8Array>>();
		await using vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream(), accepted.resolve));
		const uploaded = vm.unsafeModule(async () => {
			let pulls = 0;
			let hostWantsThird = false;
			const stream = new ReadableStream<Uint8Array>({
				pull(controller) {
					if (++pulls === 5) {
						controller.close();
					} else {
						controller.enqueue(new Uint8Array([ pulls ]));
					}
					if (pulls === 2) {
						resolversFor("second chunk").resolve();
					} else if (pulls === 3) {
						// A failure here fails the upload
						assert.ok(hostWantsThird);
					}
				},
			}, { highWaterMark: 0 });
			const uploaded = upload(stream);
			await promiseFor("host wants third");
			hostWantsThird = true;
			await uploaded;
			assert.ok(stream.locked);
		});
		const reader = (await accepted.promise).getReader();
		hostAssert.deepEqual(await reader.read(), { done: false, value: new Uint8Array([ 1 ]) });
		// Taking the first chunk asks the realm for the second, and it doesn't go on to a third
		// before the host takes that one too
		await vm.withPromise("second chunk");
		await vm.withResolvers("host wants third").resolve();
		const rest = [];
		for (let result = await reader.read(); !result.done; result = await reader.read()) {
			rest.push(...result.value);
		}
		hostAssert.deepEqual(rest, [ 2, 3, 4 ]);
		await uploaded;
	});

	await test("sink is canceled by the host", async () => {
		await using streams = makeStreamCapability();
		const accept = (stream: ReadableStream<Uint8Array>) => void stream.cancel();
		await using vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream(), accept));
		await vm.unsafeModule(async () => {
			let canceled: unknown;
			const source = () => new ReadableStream<Uint8Array>({
				pull(controller) { controller.enqueue(new Uint8Array(1)); },
				cancel(reason) { canceled = reason; },
			});
			await assert.rejects(upload(source()), { message: "Stream sink was canceled" });
			assert.ok(canceled instanceof TypeError);
		});
	});

	await test("sink takes only what the host asked for", async () => {
		await using streams = makeStreamCapability();
		const accepted = Promise.withResolvers<ReadableStream<Uint8Array>>();
		await using vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream(), accepted.resolve));
		await vm.unsafeModule(async () => {
			// This stream has nothing to give, and the writes are made behind the back of the pipe
			const done = upload(new ReadableStream<Uint8Array>());
			writeSink(1, new Uint8Array(1));
			writeSink(1, new Uint8Array(1));
			await assert.rejects(done, { message: "Stream sink was canceled" });
		});
		await hostAssert.rejects(Array.fromAsync(await accepted.promise), { message: "Stream sink was written out of turn" });
	});

	await test("sink is aborted by the realm", async () => {
		await using streams = makeStreamCapability();
		const accepted = Promise.withResolvers<ReadableStream<Uint8Array>>();
		await using vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream(), accepted.resolve));
		await vm.unsafeModule(async () => {
			const failing = new ReadableStream<Uint8Array>({ start(controller) { controller.error(new Error("boom")); } });
			await assert.rejects(upload(failing), { message: "boom" });
			const text = new ReadableStream<string>({ start(controller) { controller.enqueue("text"); } });
			await assert.rejects(upload(text), TypeError);
		});
		await hostAssert.rejects((await accepted.promise).getReader().read(), { message: "Stream sink was aborted" });
	});

	await test("abandoned sources are released", async () => {
		await using streams = makeStreamCapability();
		const source = { canceled: false };
		const open = () => new ReadableStream<Uint8Array>({
			pull(controller) { controller.enqueue(new Uint8Array(1)); },
			cancel() { source.canceled = true; },
		});
		await using vm = await TestAgent.create(hostOptions(streams, open));
		await vm.unsafeModule(() => { openStream("file"); });
		// The stream is held until the chunk which it read ahead has come, and its finalizer runs
		// some time after it is collected
		for (let round = 0; round < 100 && !source.canceled; ++round) {
			await vm.collectGarbage();
		}
		hostAssert.ok(source.canceled);
	});

	await test("dispose", async () => {
		const streams = makeStreamCapability();
		const canceled = Promise.withResolvers<null>();
		const open = () => new ReadableStream<Uint8Array>({ cancel() { canceled.resolve(null); } });
		const accepted = Promise.withResolvers<ReadableStream<Uint8Array>>();
		await using vm = await TestAgent.create(hostOptions(streams, open, accepted.resolve));
		await vm.unsafeModule(() => {
			Object.assign(globalThis, { pendingRead: openStream("file").getReader().read() });
			void upload(new ReadableStream<Uint8Array>());
		});
		const reader = (await accepted.promise).getReader();
		await streams[Symbol.asyncDispose]();
		await canceled.promise;
		await hostAssert.rejects(reader.read(), { message: "Stream capability was disposed" });
		// The read which was in flight fails, instead of looking like the end of the stream
		await vm.unsafeModule(async () => {
			await assert.rejects(pendingRead, { message: "Stream capability was disposed" });
		});
	});

	await test("sink which the realm doesn't have", async () => {
		await using streams = makeStreamCapability();
		await using vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream()));
		// Nothing was piped yet, so the realm hasn't said how its sinks are driven
		hostAssert.throws(() => streams.acceptSink(1), { message: "Unknown stream sink" });
		await vm.unsafeModule(async () => {
			const empty = new ReadableStream<Uint8Array>({ start(controller) { controller.close(); } });
			await upload(empty);
		});
		// The first sink is finished, and the second never was
		await hostAssert.rejects(streams.acceptSink(1).getReader().read(), { message: "Stream sink was aborted" });
		await hostAssert.rejects(streams.acceptSink(2).getReader().read(), { message: "Stream sink was aborted" });
	});

	await test("sink of an agent which is gone", async () => {
		await using streams = makeStreamCapability();
		const accepted: ReadableStream<Uint8Array>[] = [];
		const vm = await TestAgent.create(hostOptions(streams, () => new ReadableStream(), stream => { accepted.push(stream); }));
		await vm.unsafeModule(async () => {
			const pulled = Promise.withResolvers<null>();
			const one = new ReadableStream<Uint8Array>({
				pull(controller) {
					controller.enqueue(new Uint8Array(1));
					pulled.resolve(null);
				},
			}, { highWaterMark: 0 });
			void upload(one);
			void upload(new ReadableStream<Uint8Array>());
			await pulled.promise;
		});
		await vm[Symbol.asyncDispose]();
		// The chunk which came before is read, then neither the pull nor the cancel has a realm to reach
		const reader = accepted[0]!.getReader();
		hostAssert.deepEqual(await reader.read(), { done: false, value: new Uint8Array(1) });
		await hostAssert.rejects(reader.read(), { message: "Stream sink's realm is gone" });
		await accepted[1]!.cancel();
	});
});
