// Agent side of `isolated-vm:capability/streams`: streams whose other end is a host stream
import type { ByteReader, ReadableStream, ReadableStreamInternal } from "./readable.js";
import { FinalizationRegistry, FinalizationRegistryRegister, FinalizationRegistryUnregister, Map, MapDelete, MapGet, MapSet, PromiseWithResolvers, TypeError } from "@isolated-vm/intrinsics";
import { abort, cancel, close, initialize, read, write } from "isolated-vm:capability/streams";
import { Reference } from "isolated-vm:runtime";
import { createReadableStream, getReadableStreamInternal, makeByteReader } from "./readable.js";
import { markAsHandled } from "./utility.js";

let didInitialize = false;
let nextSink = 0;
const sinks = new Map<unknown, Sink>();

// The host holds a source open until it is told otherwise. This tells it about the streams which
// were collected before they finished.
const abandonedSources = new FinalizationRegistry((id: number) => markAsHandled(cancel(id)));

/**
 * A stream of the bytes of the host source `id`, which another capability handed out. One chunk is
 * read ahead of whatever reads the stream, starting now.
 * @internal
 */
export function readableFromSource(id: number): ReadableStream {
	const stream = createReadableStream(() => undefined, async () => {
		const chunk = await read(id);
		// The stream may have been canceled during the read
		const { controller } = getReadableStreamInternal(stream);
		if (controller.canCloseOrEnqueue) {
			if (chunk === null) {
				FinalizationRegistryUnregister(abandonedSources, stream);
				controller.close();
			} else {
				controller.enqueue(chunk);
			}
		}
	}, () => {
		FinalizationRegistryUnregister(abandonedSources, stream);
		return cancel(id);
	});
	// A source which failed stays registered. The host has dropped it by then, and ignores the cancel.
	FinalizationRegistryRegister(abandonedSources, stream, id, stream);
	return stream;
}

/** A stream which is being piped to the host */
interface Sink {
	readonly stream: ReadableStreamInternal;
	readonly next: ByteReader;
	/** Settles `done` of `pipeToSink` */
	readonly done: PromiseWithResolvers<void>;
	/** Whether a chunk is being read for the host */
	reading: boolean;
}

/** A pipe to the host, from `pipeToSink` */
interface SinkPipe {
	/** The sink id, which goes to the host through another capability for it to accept */
	readonly id: number;
	/** Resolves at the end of the stream, and rejects if either side failed */
	readonly done: Promise<void>;
}

/**
 * Locks `stream`, to give its bytes to a new host sink a chunk at a time, as the host asks for
 * them. The sink is closed at the end of the stream. If the stream fails then the sink is aborted,
 * and if the host cancels the sink then the stream is canceled.
 *
 * The stream is held until one of those happens. So the host has to accept the sink and read it to
 * its end, or cancel it.
 * @internal
 */
export function pipeToSink(stream: ReadableStream): SinkPipe {
	if (!didInitialize) {
		initialize(new Reference(pullSink), new Reference(cancelSink));
		didInitialize = true;
	}
	const internal = getReadableStreamInternal(stream);
	const id = ++nextSink;
	const done: PromiseWithResolvers<void> = PromiseWithResolvers();
	MapSet(sinks, id, { stream: internal, next: makeByteReader(internal), done, reading: false });
	return { id, done: done.promise };
}

/** The host wants one more chunk of sink `id`. */
function pullSink(id: unknown) {
	const sink = MapGet(sinks, id);
	if (sink === undefined) {
		abort(id as number);
	} else if (!sink.reading) {
		sink.reading = true;
		void readSink(id as number, sink);
	}
}

/** Ends a sink which failed on this side, unless the host ended it in the meantime. */
function failSink(id: number, sink: Sink, error: unknown) {
	if (MapDelete(sinks, id)) {
		abort(id);
		markAsHandled(sink.stream.cancel(error));
		sink.done.reject(error);
	}
}

async function readSink(id: number, sink: Sink) {
	let result;
	try {
		result = await sink.next();
	} catch (error) {
		// A failed read of a stream which the host canceled in the meantime has nobody to go to
		failSink(id, sink, error);
		return;
	}
	sink.reading = false;
	// Canceling the stream ends the read, so this checks that the host didn't do that
	if (MapGet(sinks, id) === sink) {
		try {
			if (result === null) {
				close(id);
			} else {
				// TODO: This copies the chunk to the host.
				write(id, result.chunk);
			}
		} catch (error) {
			failSink(id, sink, error);
			return;
		}
		if (result === null) {
			MapDelete(sinks, id);
			sink.done.resolve(undefined);
		}
	}
}

/** The host wants nothing more of sink `id`. */
function cancelSink(id: unknown) {
	const sink = MapGet(sinks, id);
	if (sink !== undefined) {
		MapDelete(sinks, id);
		const error = new TypeError("Stream sink was canceled");
		markAsHandled(sink.stream.cancel(error));
		sink.done.reject(error);
	}
}
