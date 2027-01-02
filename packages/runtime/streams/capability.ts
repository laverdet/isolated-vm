// Host implementation of `isolated-vm:capability/streams`, for `@isolated-vm/runtime/streams/bridge`
import type { Reference } from "@isolated-vm/experimental";
import { Capability } from "@isolated-vm/experimental";

/**
 * A streams capability, which carries bytes between host streams and the streams of one realm. Other
 * capabilities hand out sources and accept sinks through it. Disposing it errors every sink which
 * is still open, and cancels every source which is, waiting for those to finish.
 */
export interface StreamCapability extends AsyncDisposable {
	readonly capability: Capability;

	/**
	 * Offers `stream` to the realm. The result is the source id which `readableFromSource` takes
	 * there. Nothing is read until the realm makes a stream of it.
	 */
	addSource: (stream: ReadableStream<Uint8Array>) => number;

	/**
	 * Accepts the sink id which the realm passed along, from `pipeToSink`. The result is a stream of
	 * the realm's stream, which asks the realm for each chunk as it is wanted. The realm holds its
	 * stream until this one is read to its end or canceled.
	 */
	acceptSink: (id: number) => ReadableStream<Uint8Array>;
}

interface Source {
	readonly reader: ReadableStreamDefaultReader<Uint8Array>;
	reading: boolean;

	disposed: boolean;
}

interface Sink {
	readonly controller: ReadableStreamDefaultController<Uint8Array>;
	/** Whether the realm was asked for a chunk which hasn't come yet */
	wanted: boolean;
}

type SinkSignal = Reference<(sink: number) => void>;

/** Cancels a source where there is nobody to tell about a failure to. */
async function cancelSource(source: Source) {
	try {
		await source.reader.cancel();
	} catch {}
}

/** Tells the realm about a sink where there is nobody to tell about a failure to, such as the realm being gone. */
async function signalSink(signal: SinkSignal | undefined, id: unknown) {
	try {
		await signal?.invoke([ id as number ]);
	} catch {}
}

export function makeStreamCapability(): StreamCapability {
	let pullSink: SinkSignal | undefined;
	let cancelSink: SinkSignal | undefined;
	let nextSource = 0;
	const sources = new Map<unknown, Source>();
	const sinks = new Map<unknown, Sink>();
	const capability = new Capability({
		read: Capability.async(async (id: unknown) => {
			const source = sources.get(id);
			if (source === undefined) {
				throw new Error("Unknown stream source");
			} else if (source.reading) {
				throw new Error("Stream source is already being read");
			}
			source.reading = true;
			try {
				const result = await source.reader.read();
				if (source.disposed) {
					throw new Error("Stream capability was disposed");
				} else if (result.done) {
					sources.delete(id);
					return null;
				} else if (!(result.value instanceof Uint8Array)) {
					throw new TypeError("Stream chunk is not a 'Uint8Array'");
				}
				// TODO: This copies the chunk into the realm.
				return result.value;
			} catch (error) {
				if (sources.delete(id)) {
					await cancelSource(source);
				}
				throw error;
			} finally {
				source.reading = false;
			}
		}),
		cancel: Capability.async(async (id: unknown) => {
			const source = sources.get(id);
			if (source !== undefined) {
				sources.delete(id);
				await source.reader.cancel();
			}
		}),
		initialize: Capability.void((pull: unknown, cancel: unknown) => {
			pullSink = pull as SinkSignal;
			cancelSink = cancel as SinkSignal;
		}),
		write: Capability.void((id: unknown, chunk: unknown) => {
			const sink = sinks.get(id);
			if (sink === undefined) {
				return;
			}
			// Only the chunk which was asked for is taken, so the realm can't fill the host's memory
			if (sink.wanted && chunk instanceof Uint8Array) {
				sink.wanted = false;
				sink.controller.enqueue(chunk);
			} else {
				sinks.delete(id);
				sink.controller.error(new TypeError("Stream sink was written out of turn"));
				void signalSink(cancelSink, id);
			}
		}),
		close: Capability.void((id: unknown) => {
			const sink = sinks.get(id);
			if (sink !== undefined) {
				sinks.delete(id);
				sink.controller.close();
			}
		}),
		abort: Capability.void((id: unknown) => {
			const sink = sinks.get(id);
			if (sink !== undefined) {
				sinks.delete(id);
				sink.controller.error(new Error("Stream sink was aborted"));
			}
		}),
	});
	return {
		capability,
		addSource(stream) {
			const id = ++nextSource;
			sources.set(id, { reader: stream.getReader(), reading: false, disposed: false });
			return id;
		},
		acceptSink(id) {
			const pull = pullSink;
			if (pull === undefined) {
				throw new Error("Unknown stream sink");
			} else if (sinks.has(id)) {
				throw new Error("Stream sink was already accepted");
			}
			let sink: Sink;
			return new ReadableStream<Uint8Array>({
				start(controller) {
					sink = { controller, wanted: false };
					sinks.set(id, sink);
				},
				// The stream asks again when something reads it while it is empty, which may be before
				// the chunk it asked for has come
				async pull() {
					if (!sink.wanted) {
						sink.wanted = true;
						let completion;
						try {
							completion = await pull.invoke([ id ]);
						} catch (error) {
							// The realm can't be asked, so this stream fails
							sinks.delete(id);
							throw error;
						}
						// Neither can a realm which is gone, or whose end of the pipe threw. The sink may have
						// ended in the meantime, which errors nothing.
						if (completion?.complete !== true && sinks.delete(id)) {
							throw completion ? completion.error : new Error("Stream sink's realm is gone");
						}
					}
				},
				async cancel() {
					if (sinks.delete(id)) {
						await signalSink(cancelSink, id);
					}
				},
			});
		},
		async [Symbol.asyncDispose]() {
			const openSinks = [ ...sinks ];
			sinks.clear();
			const openSources = [ ...sources.values() ];
			sources.clear();
			await Promise.all([
				...openSinks.map(([ id, sink ]) => {
					sink.controller.error(new Error("Stream capability was disposed"));
					return signalSink(cancelSink, id);
				}),
				...openSources.map(source => {
					source.disposed = true;
					return cancelSource(source);
				}),
			]);
		},
	};
}
