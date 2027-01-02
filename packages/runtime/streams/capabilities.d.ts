declare module "isolated-vm:capability/streams" {
	import type { Reference } from "@isolated-vm/experimental/runtime";

	/**
	 * Hands the host references to the functions it drives sinks with. The host invokes `pull` each
	 * time it wants one more chunk of a sink, which is answered with one `write`, `close` or `abort`.
	 * It invokes `cancel` when it wants nothing more of a sink.
	 */
	export function initialize(
		pull: Reference<(sink: number) => void>,
		cancel: Reference<(sink: number) => void>,
	): void;

	/**
	 * Reads the next chunk of the host source `source`, which is `null` at its end. A source may have
	 * only one read in flight.
	 */
	export function read(source: number): Promise<Uint8Array<ArrayBuffer> | null>;

	/** Tells the host that nothing more will be read from `source`. */
	export function cancel(source: number): Promise<void>;

	/** Gives the host the chunk of `sink` which it asked for. */
	export function write(sink: number, chunk: Uint8Array): void;

	/** Ends `sink`, after everything written to it. */
	export function close(sink: number): void;

	/** Ends `sink` with an error. */
	export function abort(sink: number): void;
}
