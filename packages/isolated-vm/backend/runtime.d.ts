// Type declarations `agent.instantiateRuntime()` which can be linked in the runtime.
declare module "isolated-vm:runtime" {
	export type BufferSource = ArrayBuffer | ArrayBufferView<ArrayBuffer>;
	export type AllowSharedBufferSource = ArrayBufferLike | ArrayBufferView<ArrayBufferLike>;

	export interface CodecResult {
		/** Whatever output is ready, in order */
		output: ArrayBuffer[];
		/**
		 * Count of input bytes consumed. A count short of the input means the write stopped at an error, and writing
		 * the remaining bytes throws it.
		 */
		bytesRead: number;
	}

	/** Streaming compressor behind `CompressionStream` */
	export class Compressor {
		readonly #private;
		constructor(format: string);

		write(input: BufferSource): CodecResult;
		flush(): ArrayBuffer[];
	}

	/** Streaming decompressor behind `DecompressionStream` */
	export class Decompressor {
		readonly #private;
		constructor(format: string);

		write(input: BufferSource): CodecResult;
		flush(): ArrayBuffer[];
	}

	/**
	 * Agent-side `Reference`. It is transferrable to the host but otherwise has no methods.
	 */
	export class Reference<Type = unknown> {
		readonly #value: Type;
		constructor(value: Type);
	}

	export interface SourceLocation {
		line: number;
		column: number;
	}

	export interface SourceOrigin {
		name?: string;
		location?: SourceLocation;
	}

	export interface CompileScriptOptions {
		cachedData?: Uint8Array | undefined;
		origin?: SourceOrigin;
	}

	/**
	 * Agent-side compiled classic script, from `agent.compileScript`.
	 * @transferrable
	 */
	export class Script {
		readonly #private;
		private constructor();

		/** Whether the `cachedData` option was rejected */
		readonly cachedDataRejected: boolean | undefined;

		/** Produce `cachedData` payload */
		createCachedData(): Uint8Array<ArrayBuffer>;

		/** Runs the script in the current realm and returns the value of its last statement. */
		run(): unknown;
	}

	/**
	 * Agent-side handle to a module compiled by the host.
	 * @transferrable
	 */
	export class Module {
		readonly #private;
		private constructor();
	}

	/** Streaming decoder behind `TextDecoder` */
	export class StringReader {
		readonly #private;
		constructor(label: string, fatal: boolean, ignoreBOM: boolean);

		/** Resolved encoding name */
		get encoding(): string;

		/**
		 * Decodes `input`, holding incomplete sequences unless `flush` is set. `undefined` means invalid input in fatal
		 * mode.
		 */
		read(input: AllowSharedBufferSource, flush: boolean): string | undefined;
	}

	export interface StringWriterResult {
		/** Code points consumed */
		read: number;
		/** Bytes written */
		written: number;
		destination: Uint8Array;
	}

	/** Streaming UTF-8 encoder behind `TextEncoder` */
	export class StringWriter {
		readonly #private;
		constructor();

		/**
		 * Encodes `input` into `destination`, or a new `Uint8Array`. Without `flush`, a trailing lead surrogate is held.
		 */
		write(input: string, flush: boolean, destination?: Uint8Array): StringWriterResult;
	}

	export interface ZoneOptions {
		/**
		 * Execution time budget in milliseconds. Time counts only while the zone is current, and execution
		 * is terminated when the budget is spent. `undefined` or `Infinity` means no budget.
		 */
		timeout?: number | undefined;
	}

	/**
	 * Runtime support for promise-tracking context data and timeout budget.
	 */
	export class Zone {
		readonly #private;
		constructor(options?: ZoneOptions);

		/** The zone which is currently running. */
		static get current(): Zone | undefined;

		/** Schedules `callback` in a new unrelated zone. */
		static detach(callback: () => void, options?: ZoneOptions): void;

		/** Arbitrary data attached to this zone. */
		get data(): Map<unknown, unknown>;

		/** Remaining time budget in milliseconds, or `undefined` if the zone has no budget. */
		get timeout(): number | undefined;

		/** Adds `delta` milliseconds, which may be negative, to the remaining time budget. */
		adjustTimeout(delta: number): boolean;

		/** Replaces the remaining time budget with `timeout` milliseconds. */
		applyTimeout(timeout: number): boolean;

		/** Creates a zone with a snapshot of `data`, sharing the time budget of this zone. */
		clone(): Zone;

		/** Invokes `callback` with this zone current, and returns the result. */
		run<Result>(callback: () => Result): Result;
	}

	/** Result of `url.parse`. Contains offsets into `href` of the relevant parts. */
	export interface URLRecord {
		/** Serialized URL, or `undefined` when it is identical to the parsed input */
		href: string | undefined;
		protocolEnd: number;
		usernameEnd: number;
		hostStart: number;
		hostEnd: number;
		/** Port number, not an offset, or `undefined` when there is none */
		port: number | undefined;
		pathnameStart: number;
		/** Start of the `?`, or `hashStart` when there is no query */
		searchStart: number;
		/** Start of the `#`, or the length of `href` when there is no fragment */
		hashStart: number;
	}

	/**
	 * Parameter to `url.update`: `protocol`, `username`, `password`, `host`, `hostname`, `port`, `pathname`
	 */
	export type URLComponent = 0 | 1 | 2 | 3 | 4 | 5 | 6;

	/** Result of `agent.getHeapStatistics`. The same as the host's `Agent.HeapStatistics`. */
	export interface HeapStatistics {
		externalMemory: number;
		heapSizeLimit: number;
		mallocedMemory: number;
		numberOfDetachedContexts: number;
		numberOfNativeContexts: number;
		peakMallocedMemory: number;
		totalAvailableSize: number;
		totalGlobalHandlesSize: number;
		totalHeapSize: number;
		totalHeapSizeExecutable: number;
		totalPhysicalSize: number;
		usedGlobalHandlesSize: number;
		usedHeapSize: number;
	}

	/** Functions which concern the agent as a whole. */
	export interface Agent {
		/**
		 * CPU time, in milliseconds, consumed on v8's worker threads on behalf of this agent. The same
		 * as the host's `agent.backgroundTime`, read live.
		 */
		backgroundTime: number;

		/**
		 * CPU time, in milliseconds, consumed by the thread which runs this agent, including the
		 * current task so far. The same as the host's `agent.foregroundTime`, read live.
		 */
		foregroundTime: number;

		/** Compiles `code` as a classic script, throwing a `SyntaxError` when it doesn't parse. */
		compileScript: (code: string, options?: CompileScriptOptions) => Script;

		/** Disposes this agent immediately */
		dispose: () => never;

		/** Enqueues `callback` as a zone-respecting microtask. */
		enqueueMicrotask: (callback: () => void) => void;

		/** Heap statistics of this agent, from v8. */
		getHeapStatistics: () => HeapStatistics;

		/** Raises a fatal v8 error. */
		triggerFatalForTesting: () => never;
	}

	/** The currently running agent */
	export const agent: Agent;

	/** Per-realm handlers */
	export namespace Realm {
		type DynamicImportHandler = (
			/** The specifier as written: `import {} from "specifier"` */
			specifier: string,
			/** `specifier` of the importing module, or `undefined` if it was compiled without a name */
			referrer?: string,
			/** Import attributes, if the import has any */
			attributes?: ImportAttributes,
		) => Module | PromiseLike<Module>;
	}

	export interface Realm {
		/**
		 * Invoked for each `import()` in this realm with the specifier as written, the `origin.name`
		 * of the importing script or module, and the import attributes. It returns the `Module` to
		 * import, or a promise of one.
		 */
		dynamicImportHandler: Realm.DynamicImportHandler | undefined;

		/**
		 * Invoked with an exception which escaped an entry into this realm that no host caller
		 * observes, such as a throw from an `enqueueMicrotask` callback. Throws from the handler itself
		 * are dropped.
		 */
		uncaughtExceptionHandler: ((error: unknown) => void) | undefined;

		/**
		 * Invoked at the end of the task for each promise created in this realm which was rejected and
		 * still has no handler.
		 */
		unhandledPromiseRejectionHandler: ((reason: unknown, promise: Promise<unknown>) => void) | undefined;
	}

	/** The currently active realm */
	export const realm: Realm;

	/** Inspection of values without invoking user code. */
	export namespace types {
		/** Own enumerable string & symbol keys of `object`, except array indices. Traps run for a proxy. */
		function getOwnNonIndexProperties(object: object): (string | symbol)[];

		/** Fetch settled state and value. */
		function getPromiseInternal<Type>(promise: Promise<Type>): [ true, Type ] | [ false, unknown ] | undefined;

		/**
		 * Target and handler of a proxy, without invoking any traps. Both are `null` for a revoked proxy.
		 * `undefined` if `value` is not a proxy.
		 */
		function getProxyDetails(value: unknown): [ target: object | null, handler: object | null ] | undefined;

		/**
		 * Entries of a `Map`, `Set`, `WeakMap`, `WeakSet`, or their iterators, without invoking any user
		 * code. Key-value entries are flattened: `[ key, value, key, value, ... ]`. `undefined` if `value`
		 * is none of those.
		 */
		function previewEntries(value: unknown): [ entries: unknown[], isKeyValue: boolean ] | undefined;
	}

	/** WHATWG URL parsing, behind `URL`. */
	export namespace url {
		/** Runs the basic URL parser on `input` against `base`. `undefined` is failure. */
		function parse(input: string, base?: string): URLRecord | undefined;

		/**
		 * Applies the setter for `component` to the URL serialized as `href`. `undefined` means the setter
		 * rejected `value`, leaving the URL unchanged.
		 */
		function update(href: string, component: URLComponent, value: string): URLRecord | undefined;
	}

	/** System clock time in milliseconds. */
	export function clockTime(): number;

	/** Monotonic time in milliseconds, the same clock as the host's `steadyClockTime()`. */
	export function steadyClockTime(): number;

	/**
	 * Marks a value for transfer, along with an optional transfer list. The result can be returned by a
	 * function which was invoked by `reference.invoke()`.
	 */
	export function transfer(value: unknown, transferList?: readonly unknown[]): unknown;
}
