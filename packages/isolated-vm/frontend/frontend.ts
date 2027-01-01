/* eslint-disable @typescript-eslint/no-empty-object-type */
/**
 * Public types of `@isolated-vm/experimental`. The backend exports plain classes. This file narrows
 * their types; `agent.ts` and `module.ts` attach the few methods which are implemented in JavaScript.
 *
 * Two conventions apply throughout:
 *
 * - Methods which run user code resolve a *completion record* instead of throwing. `complete: true`
 *   carries the result, `complete: false` carries the thrown value. Your own mistakes still throw.
 * - `null` means the agent was gone, or execution was terminated, before the operation could finish:
 *   a timeout, the memory limit, or `disposeAsync`. Methods which accept `Realm | null` take the
 *   result of `createRealm` directly and resolve `null` in turn.
 */
import type { MaybeCompletionOf } from "../utility/completion.js";
import * as backend from "#backend";

type AbstractConstructor<Type> = abstract new (...args: never) => Type;

export namespace Compiler {
	/** Zero-based offsets. `{ line: 0, column: 0 }` is the start of the document. */
	export interface Location extends backend.Compiler.Location {
		line: number;
		column: number;
	}

	export interface SourceOrigin extends backend.Compiler.SourceOrigin {
		/**
		 * Name of this source. It is shown in stack traces, becomes `module.specifier`, and is passed
		 * to linkers as the `referrer` of the module's imports. Any string works, but devtools expect a
		 * URL.
		 */
		name?: string;

		/**
		 * Position of this source within a larger document, like a `<script>` tag inside an HTML file.
		 */
		location?: Location;
	}

	export interface CachedDataOptions extends backend.Compiler.CachedDataOptions {
		/**
		 * This option is dangerous when used without care! The code cache allows for arbitrary code
		 * execution! Do not use untrusted input!
		 *
		 * This is the result of `createCachedData()` from a previous compilation. The source texts must
		 * match exactly or the behavior is undefined. The exact same v8 version and exact same agent
		 * snapshot must be used.
		 */
		cachedData?: Uint8Array | undefined;
	}

	export interface CompileModuleOptions extends CachedDataOptions, backend.Compiler.CompileModuleOptions {
		origin?: SourceOrigin;
	}

	export interface CompileScriptOptions extends CachedDataOptions, backend.Compiler.CompileScriptOptions {
		origin?: SourceOrigin;
	}
}

export namespace Agent {
	// TODO(docs): Clocks deserve an article: why `Date.now()` is a side channel, reproducible runs,
	// and which clock to pick for tests, replays, and production.
	export namespace Clock {
		/**
		 * Starts at `epoch`. Every read of the clock advances it by `interval` milliseconds, so time
		 * depends only on the code which runs.
		 */
		export interface Deterministic extends backend.Agent.Clock.Deterministic {
			type: "deterministic";
			epoch: Date;
			interval: number;
		}

		/**
		 * Time stands still for the duration of each run started from the host, and catches up to real
		 * time before the next one. Starts at `epoch`, or at the current time.
		 * TODO: I'll probably remove this since while loops checking on `Date.now()` are probably
		 * common.
		 */
		export interface Microtask extends backend.Agent.Clock.Microtask {
			type: "microtask";
			epoch?: Date | undefined;
		}

		/** Advances in real time, starting from `epoch`. */
		export interface Realtime extends backend.Agent.Clock.Realtime {
			type: "realtime";
			epoch: Date;
		}

		/** The host's clock, unmodified. This is the default. */
		export interface System extends backend.Agent.Clock.System {
			type: "system";
		}
	}

	export namespace CreateOptions {
		export type Clock = Clock.Deterministic | Clock.Microtask | Clock.Realtime | Clock.System;
	}

	export interface CreateOptions extends backend.Agent.CreateOptions {
		/** Source of time for `Date` and friends. See `Agent.Clock`. */
		clock?: CreateOptions.Clock | undefined;

		/**
		 * Heap size the agent may reach before it is terminated. This is a guideline, not a hard wall:
		 * v8 grows the heap in steps. A terminated agent is finished for good. Default is no limit.
		 *
		 * For sizes less than 1GB try: `sizeInKb << 10` or `sizeInMb << 20` for shorthand.
		 */
		memoryLimitBytes?: number | undefined;

		/**
		 * Names the agent's thread as `v8: ${name}` for debuggers and profilers.
		 */
		name?: string | undefined;

		/**
		 * Called when v8 has lost control of the agent and nothing in it can be recovered. Log the
		 * message, stop taking requests, and exit the process.
		 */
		onCatastrophicError?: ((message: string) => void) | undefined;

		/** Seeds `Math.random`. Agents with the same seed produce the same sequence. */
		randomSeed?: number | undefined;

		/** Starts the agent from a snapshot instead of an empty heap. */
		snapshot?: SnapshotOptions | undefined;
	}

	export interface CreateRealmOptions extends backend.Agent.CreateRealmOptions {
		/**
		 * Capability modules which are instantiated in the realm, keyed by name.
		 * `realm.acquireModules()` returns the instantiated modules for linking.
		 */
		capabilities?: Record<string, Capability> | undefined;
	}

	/**
	 * Result of `agent.getHeapStatistics()`, in bytes unless noted. These are the fields of
	 * `v8::HeapStatistics`, the same as node's `v8.getHeapStatistics()` in camel case.
	 */
	export interface HeapStatistics extends backend.Agent.HeapStatistics {
		/** Memory outside the v8 heap which v8 knows about, such as `ArrayBuffer` backing stores */
		externalMemory: number;
		/** Size the heap may grow to before v8 considers it out of memory */
		heapSizeLimit: number;
		/** Memory allocated by v8 through `malloc`, outside the heap */
		mallocedMemory: number;
		/** Count of contexts which were released but not yet collected */
		numberOfDetachedContexts: number;
		/** Count of live contexts, which includes realms and v8's own scratch contexts */
		numberOfNativeContexts: number;
		/** High water mark of `mallocedMemory` */
		peakMallocedMemory: number;
		/** Space remaining before `heapSizeLimit` */
		totalAvailableSize: number;
		/** Memory reserved for global handles */
		totalGlobalHandlesSize: number;
		/** Memory reserved for the heap */
		totalHeapSize: number;
		/** Memory reserved for the heap's executable pages */
		totalHeapSizeExecutable: number;
		/** Committed memory of the heap */
		totalPhysicalSize: number;
		/** Memory used by global handles */
		usedGlobalHandlesSize: number;
		/** Memory used by objects on the heap, including garbage not yet collected */
		usedHeapSize: number;
	}

	export interface SnapshotOptions extends backend.Agent.SnapshotOptions {
		/**
		 * Heap created by `Agent.createSnapshot`. The buffer must not be modified afterwards, and it
		 * must not come from untrusted input.
		 */
		payload: Uint8Array;

		/** Native modules which `payload` was created with, in the same order. */
		nativeModules?: readonly NativeModule[] | undefined;
	}

	// TODO(docs): Snapshots need a guide: what is captured, how `realm.acquireModules` hands the
	// entrypoints back, and how capabilities are declared at build time and bound in each realm.
	export interface CreateSnapshotOptions {
		/**
		 * Capability modules which `entrypoints` and `warmup` may import, keyed by name. Only their
		 * shapes are read, so the same capabilities can be given to `createRealm`. Calling one while
		 * the snapshot is created throws.
		 */
		capabilities?: Record<string, Capability> | undefined;

		/**
		 * Specifiers to compile, link, and evaluate into the snapshot. Each is resolved without a
		 * referrer, and `realm.acquireModules` returns them by resolved name.
		 */
		entrypoints: readonly string[];

		/** Resolves and loads `entrypoints` and their imports */
		linker: Module.Linker;

		/**
		 * Native modules which `entrypoints` may import, by their `origin`. Agents made from the
		 * snapshot must be given the same ones, in the same order.
		 */
		nativeModules?: readonly NativeModule[] | undefined;

		/**
		 * Specifiers of modules which warm up the snapshot.
		 *
		 * Warmup modules run after the entrypoints, and nothing they do is kept: not their side
		 * effects, not the warmup modules themselves, and not any module which only a warmup imports.
		 * What remains is the compiled code of the snapshot's functions they called, so agents made
		 * from the snapshot don't compile those functions again.
		 */
		warmup?: readonly string[] | undefined;
	}
}

/** The part of `Agent` a `Module.Linker` needs. `Agent.createSnapshot` supplies its own. */
export interface CompilerAgent {
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
	/** Creates the `isolated-vm:runtime` module. See: `runtime.d.ts` */
	instantiateRuntime: () => Promise<AbstractModule | null>;
}

/**
 * A v8 isolate. Everything created from an agent belongs to it and is invalid once the agent is
 * disposed. Dispose agents when you are done with them; `await using` does this for you.
 */
export interface Agent extends backend.Agent, CompilerAgent, AsyncDisposable {
	/**
	 * CPU time, in milliseconds, consumed on v8's worker threads on behalf of this agent: concurrent
	 * garbage collection and optimizing compilation. It is read live, so a running agent's figure
	 * grows between reads, and it is kept after the agent is disposed.
	 */
	readonly backgroundTime: number;

	/**
	 * CPU time, in milliseconds, consumed by the thread which runs this agent: its JavaScript, and
	 * v8's own foreground tasks. Time the agent spends waiting on the host, such as in a
	 * `Capability.sync` call, is not CPU time and doesn't count. It is read live, so a running
	 * agent's figure grows between reads, and it is kept after the agent is disposed.
	 */
	readonly foregroundTime: number;

	/** Compiles a module from source text. Syntax errors arrive as a throw completion. */
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;

	/** Compiles a classic script. Syntax errors arrive as a throw completion. */
	compileScript: (code: string, options?: Compiler.CompileScriptOptions) => Promise<MaybeCompletionOf<Script>>;

	/** Creates a realm with a fresh global object and built-ins. */
	createRealm: (options?: Agent.CreateRealmOptions) => Promise<Realm | null>;

	/**
	 * Terminates running code and releases the isolate. Outstanding operations settle with `null`.
	 */
	disposeAsync: () => Promise<void>;

	/**
	 * Heap statistics from v8, captured in a task on the agent's thread. `null` if the agent is
	 * disposed.
	 */
	getHeapStatistics: () => Promise<Agent.HeapStatistics | null>;

	// TODO(docs): The runtime module is an article of its own. `backend/runtime.d.ts` has the types.
	/** Creates the `isolated-vm:runtime` module. See: `runtime.d.ts` */
	instantiateRuntime: () => Promise<AbstractModule | null>;
}

export interface AgentConstructor extends AbstractConstructor<Agent> {
	readonly name: string;
	readonly prototype: Agent;

	/** Creates an agent and starts its thread. */
	create: (this: void, options?: Agent.CreateOptions) => Promise<Agent>;

	/**
	 * Compiles, links, and evaluates `entrypoints` in a throwaway agent, then serializes its heap.
	 * Pass the result as `snapshot` to `Agent.create`. Rejects with the first compile, link, or
	 * evaluation error.
	 */
	createSnapshot: (this: void, options: Agent.CreateSnapshotOptions) => Promise<Uint8Array<ArrayBuffer>>;
}

export const Agent: AgentConstructor = backend.Agent as never;

/**
 * Monotonic time in milliseconds, which agrees with `steadyClockTime()` in the runtime.
 */
export const steadyClockTime: (this: void) => number = backend.steadyClockTime;

export namespace Capability {
	export type Interface = Record<string, CapabilityFunction>;
}

/** A module of host functions which code in a realm can import */
export interface Capability extends backend.Capability {}

// TODO(docs): Capabilities are the whole host API story and deserve a tutorial: sync vs void,
// sending references back, and the timers implementation in `test/fixtures.ts` as a worked example.
export interface CapabilityConstructor {
	readonly name: string;
	readonly prototype: Capability;

	/** Acquires each `CapabilityFunction` */
	new (capabilities: Capability.Interface): Capability;

	/** Schedules `callback` on the host and returns a promise */
	async: (this: void, callback: (...args: never[]) => unknown) => CapabilityFunction;

	/**
	 * Calls `callback` on the host and suspends the calling task until its result, or promise,
	 * settles. The value is returned, or thrown, inside the realm. Time spent waiting does not count
	 * against a `timeout`. If the host drops the promise, the call returns `null`.
	 */
	sync: (this: void, callback: (...args: never[]) => unknown) => CapabilityFunction;

	/**
	 * Schedules `callback` on the host and returns `undefined` immediately. The return value is
	 * ignored. A throw is raised as an `uncaughtException`.
	 */
	void: (this: void, callback: (...args: never[]) => void) => CapabilityFunction;
}

export const Capability: CapabilityConstructor = backend.Capability;

/**
 * A host function, made by `Capability.async`, `Capability.sync` or `Capability.void`. It can be used by one
 * `Capability`.
 */
export interface CapabilityFunction extends backend.CapabilityFunction {}

/**
 * Any module which can satisfy an import: compiled source, a capability module, the runtime, or a
 * native module. Linkers return these. Only compiled source modules are `Module`.
 */
export interface AbstractModule extends backend.Module {}

export interface AbstractModuleConstructor extends AbstractConstructor<Module> {
	readonly name: string;
	readonly prototype: Module;
}

export const AbstractModule: AbstractModuleConstructor = backend.Module as never;

export namespace Module {
	/** The `with { type: "json" }` clause of an import, as a plain object. */
	export type ImportAttributes = Record<string, string>;

	// TODO(docs): Linking needs a tutorial. Cover `utility/linker.ts`, the resolver/loader split,
	// caching so the same name yields the same module, and why the loader is a factory.
	/** Decomposed linker which implements typical two-phase resolve -> load linking. */
	export interface Linker {
		resolver: Resolver;
		loader: Loader;
	}

	/** Maps an import specifier to a fully-resolved module name, or `undefined` if there is none. */
	export type Resolver = (
		/** The specifier as written: `import {} from "specifier"` */
		specifier: string,

		/** `specifier` of the importing module, or `undefined` if it was compiled without a name */
		referrer?: string,

		/** Import attributes, if the import has any */
		attributes?: ImportAttributes,
	) => string | undefined | Promise<string | undefined>;

	/**
	 * Produces, for `agent`, a function which loads a module from its fully-resolved name, or returns
	 * `undefined` if there is none. Return the same instance for the same name, or the graph will
	 * contain duplicates.
	 */
	export type Loader = (agent: CompilerAgent) =>
		(name: string, attributes?: ImportAttributes) =>
			AbstractModule | undefined | Promise<AbstractModule | undefined>;

	/**
	 * Returns the module which satisfies an import, or `undefined` if there is none. It is called for
	 * every import of every module reached, so return the same instance for the same module or the
	 * graph will contain duplicates. The module must belong to the same agent.
	 */
	export type LinkerCallback = (
		/** The specifier as written: `import {} from "specifier"` */
		specifier: string,

		/** `specifier` of the importing module, or `undefined` if it was compiled without a name */
		referrer?: string,

		/** Import attributes, if the import has any */
		attributes?: ImportAttributes,
	) => AbstractModule | undefined | Promise<AbstractModule | undefined>;

	export interface EvaluateOptions extends backend.Module.EvaluateOptions {
		/** Invoked when, or if, the module's evaluation result settles. */
		onEvaluated?: ((error: unknown) => void) | undefined;

		/** Same as `Script.RunScriptOptions.timeout`. */
		timeout?: number | undefined;
	}

	/** One static import of a module. */
	export interface Request extends backend.Module.Request {
		specifier: string;
		attributes: ImportAttributes | undefined;
	}
}

/**
 * Compiled source text module, from `agent.compileModule`. `link` it to a realm, then `evaluate` it.
 */
export interface Module extends AbstractModule {
	/** Whether `cachedData` was rejected */
	readonly cachedDataRejected: boolean | undefined;

	/** Static imports of this module, in source order. */
	readonly requests: readonly Module.Request[];

	/** The `origin.name` this module was compiled with. Linkers see it as `referrer`. */
	readonly specifier: string | undefined;

	/**
	 * Serializes the module's code as it is now, for `cachedData` of a later compilation. Functions
	 * are compiled the first time they run and the cache holds only what has been compiled, so invoke
	 * this after the module has evaluated and done some work.
	 */
	createCachedData: () => Promise<Uint8Array<ArrayBuffer> | null>;

	/**
	 * Evaluates the module and its graph. It returns a completion record of `true` (synchronous
	 * graph), `undefined` (asynchronous graph), or throw completion. For async graphs, `onEvaluated`
	 * can wait for module's settlement.
	 */
	evaluate: (realm: Realm | null, options?: Module.EvaluateOptions) => Promise<MaybeCompletionOf<true | undefined>>;

	/**
	 * Resolves this module's imports, and theirs, through `linker` and instantiates the graph in
	 * `realm`. Rejects if a module is missing or an imported name is not exported.
	 */
	link: (realm: Realm | null, linker: Module.LinkerCallback) => Promise<void>;
}

export namespace NativeModule {
	export interface CreateOptions extends backend.NativeModule.CreateOptions {
		/** Name of the module, shown in stack traces. */
		origin: string;

		/** Appended to `filename`. Defaults to the platform's shared library extension. */
		suffix?: string;
	}
}

// TODO(docs): Writing an addon is its own tutorial. `packages/addon_example` is the starting point.
/**
 * A C++ addon loaded from a shared library. One `NativeModule` serves any number of realms.
 */
export interface NativeModule extends backend.NativeModule {
	/** Runs the addon's initializer in `realm` and returns the resulting module. */
	instantiate: (realm: Realm | null) => Promise<AbstractModule | null>;
}

export interface NativeModuleConstructor extends AbstractConstructor<NativeModule> {
	readonly name: string;
	readonly prototype: NativeModule;

	/** Loads the library at `filename` plus `suffix`. */
	create: (this: void, filename: string, options: NativeModule.CreateOptions) => Promise<NativeModule>;
}

export const NativeModule: NativeModuleConstructor = backend.NativeModule as never;

/**
 * A global object and a set of built-ins. The `Agent` is the security and resource boundary;
 * realms within one agent share its thread, heap, and limits.
 */
export interface Realm extends backend.Realm, Disposable {
	/** Reference to this realm's `globalThis`. */
	acquireGlobalObject: () => Promise<Reference<Record<string, unknown>>>;

	/**
	 * Modules the realm provides, as `[ name, module ]` pairs: the `capabilities` it was created with,
	 * and the agent's snapshot `entrypoints` by the name the snapshot's `linker` resolved. Link them
	 * by name, see `makeRealmLinker` in `utility/linker`.
	 */
	acquireModules: () => [ name: string, module: AbstractModule ][];

	/** Releases this reference to the context. */
	release: () => void;
}

export interface RealmConstructor extends AbstractConstructor<Realm> {
	readonly name: string;
	readonly prototype: Realm;
}

export const Realm: RealmConstructor = backend.Realm as never;

export namespace Reference {
	export interface TransferOptions extends backend.Reference.TransferOptions {
		/**
		 * `ArrayBuffer`s to move instead of copy. Each must be reachable from the value being sent,
		 * and is detached afterwards.
		 */
		transfer?: readonly unknown[];
	}

	export interface InvokeOptions extends backend.Reference.InvokeOptions, TransferOptions {
		/** Same as `Script.RunScriptOptions.timeout`. */
		timeout?: number | undefined;
	}

	export type InvokeArguments<Value> = Value extends (...args: infer Args) => unknown ? Args : never;
	export type InvokeResult<Value> = Value extends (...args: never[]) => infer Result ? Result : never;
}

// TODO(docs): Transfer semantics want an article: what crosses the boundary and how, `rt.Reference`
// arriving as a host `Reference`, transfer lists, `rt.transfer`, and what "illegal access" means.
/**
 * Handle to a value which lives in a realm. The host never touches the value directly; it copies it,
 * reads properties, or invokes it. References come from `acquireGlobalObject`, from `get`, and from
 * `rt.Reference` instances sent out of the realm.
 */
export interface Reference<Type = unknown> extends backend.Reference {
	/**
	 * Copies the value to the host, structured-clone style. Anything which would run realm code,
	 * like a getter or a proxy trap, rejects with "illegal access".
	 */
	copy: () => Promise<Type>;

	/**
	 * Calls the referenced function with `args` copied into the realm, and copies the result back.
	 * Rejects if the value is not a function.
	 */
	invoke: (args: Reference.InvokeArguments<Type>, options?: Reference.InvokeOptions) => Promise<MaybeCompletionOf<Reference.InvokeResult<Type>>>;

	/** Defines `property` as an own data property. Setters and proxy traps are not run. */
	set: (property: string, value: unknown) => Promise<true | null>;

	/** Reads `property` as a new reference. Proxy traps are not run. */
	// eslint-disable-next-line @typescript-eslint/method-signature-style
	get<Key extends keyof Type>(property: Key): Promise<Reference<Type[Key]> | null>;
	// eslint-disable-next-line @typescript-eslint/method-signature-style
	get(property: string): Promise<Reference | null>;
}

export namespace Script {
	export interface RunScriptOptions extends backend.Script.RunScriptOptions {
		/**
		 * Milliseconds of execution allowed before the run is terminated and resolves `null`. Time
		 * spent suspended in a sync capability does not count. Only this run is terminated, the agent
		 * is unaffected. Default is no timeout.
		 */
		timeout?: number | undefined;
	}
}

/**
 * Compiled classic script, from `agent.compileScript`. It belongs to its agent and can run in any
 * of the agent's realms, as many times as you like.
 * @transferrable
 */
export interface Script extends backend.Script {
	/** Whether `cachedData` was rejected */
	readonly cachedDataRejected: boolean | undefined;

	/**
	 * Serializes the script's code as it is now, for `cachedData` of a later compilation. Functions
	 * are compiled the first time they run and the cache holds only what has been compiled, so invoke
	 * this after the script has evaluated and done some work.
	 */
	createCachedData: () => Promise<Uint8Array<ArrayBuffer> | null>;

	/** Runs the script in `realm` and copies the value of its last statement back. */
	run: (realm: Realm | null, options?: Script.RunScriptOptions) => Promise<MaybeCompletionOf<unknown>>;
}

export interface ScriptConstructor extends AbstractConstructor<Script> {
	readonly name: string;
	readonly prototype: Script;
}

export const Script: ScriptConstructor = backend.Script as never;
