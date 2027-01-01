declare const Secret: unique symbol;
export type Secret = typeof Secret;

export type CompletionOf<Type> =
	{ complete: true; result: Type } |
	{ complete: false; error: unknown };

export type MaybeCompletionOf<Type> = CompletionOf<Type> | null | undefined;

export namespace Compiler {
	export interface Location {
		line: number;
		column: number;
	}

	export interface SourceOrigin {
		name?: string;
		location?: Location;
	}

	export interface CachedDataOptions {
		cachedData?: Uint8Array | undefined;
	}

	export interface CompileModuleOptions extends CachedDataOptions {
		origin?: SourceOrigin;
	}

	export interface CompileScriptOptions extends CachedDataOptions {
		origin?: SourceOrigin;
	}
}

export namespace Agent {
	export namespace Clock {
		export interface Deterministic {
			type: "deterministic";
			epoch: Date;
			interval: number;
		}

		export interface Microtask {
			type: "microtask";
			epoch?: Date | undefined;
		}

		export interface Realtime {
			type: "realtime";
			epoch: Date;
		}

		export interface System {
			type: "system";
		}
	}

	export namespace CreateOptions {
		export type Clock = Clock.Deterministic | Clock.Microtask | Clock.Realtime | Clock.System;
	}

	export interface CreateOptions {
		clock?: CreateOptions.Clock | undefined;
		memoryLimitBytes?: number | undefined;
		name?: string | undefined;
		onCatastrophicError?: ((message: string) => void) | undefined;
		randomSeed?: number | undefined;
		snapshot?: SnapshotOptions | undefined;
	}

	export interface CreateRealmOptions {
		capabilities?: Record<string, Capability> | undefined;
	}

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

	export interface SnapshotOptions {
		payload: Uint8Array;
		nativeModules?: readonly NativeModule[] | undefined;
	}
}

export class Agent {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	readonly backgroundTime: number;
	readonly foregroundTime: number;
	disposeAsync(): Promise<void>;
	compileModule(code: string, options?: Compiler.CompileModuleOptions): Promise<MaybeCompletionOf<Module>>;
	compileScript(code: string, options?: Compiler.CompileScriptOptions): Promise<MaybeCompletionOf<Script>>;
	createRealm(options?: Agent.CreateRealmOptions): Promise<Realm | null>;
	getHeapStatistics(): Promise<Agent.HeapStatistics | null>;
	instantiateRuntime(): Promise<Module | null>;
	static create(options?: Agent.CreateOptions): Promise<Agent>;
}

export function steadyClockTime(): number;

export namespace Capability {
	export type Interface = Record<string, CapabilityFunction>;
}

export class Capability {
	readonly #private;
	constructor(capabilities: Capability.Interface);
	static async(this: void, callback: (...args: never[]) => unknown): CapabilityFunction;
	static sync(this: void, callback: (...args: never[]) => unknown): CapabilityFunction;
	static void(this: void, callback: (...args: never[]) => void): CapabilityFunction;
}

export class CapabilityFunction {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
}

export namespace Module {
	export type ImportAttributes = Record<string, string>;

	export interface EvaluateOptions {
		onEvaluated?: ((error: unknown) => void) | undefined;
		timeout?: number | undefined;
	}

	export interface LinkRecord {
		modules: readonly Module[];
		payload: readonly number[];
	}

	export interface Request {
		specifier: string;
		attributes: ImportAttributes | undefined;
	}

	export interface SnapshotRecord {
		entrypoints: readonly Module[];
		linkRecord: LinkRecord;
		names: readonly string[];
		warmup: readonly Module[];
	}
}

export class Module {
	readonly cachedDataRejected: boolean | undefined;
	readonly requests: readonly Module.Request[];
	readonly specifier: string | undefined;
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	_link(realm: Realm | null, linker: Module.LinkRecord): Promise<void>;
	createCachedData(): Promise<Uint8Array<ArrayBuffer> | null>;
	evaluate(realm: Realm | null, options?: Module.EvaluateOptions): Promise<MaybeCompletionOf<true | undefined>>;
}

export namespace NativeModule {
	export interface CreateOptions {
		origin: string;
		suffix?: string;
	}
}

export class NativeModule {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	instantiate(realm: Realm | null): Promise<Module | null>;
	static create(filename: string, options: NativeModule.CreateOptions): Promise<NativeModule>;
}

export class Realm {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	acquireGlobalObject(): Promise<Reference>;
	acquireModules(): [ name: string, module: Module ][];
	release(): void;
}

export namespace Reference {
	export interface TransferOptions {
		transfer?: readonly unknown[];
	}

	export interface InvokeOptions extends TransferOptions {
		timeout?: number | undefined;
	}
}

export class Reference {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	copy(): Promise<unknown>;
	get(property: string): Promise<Reference | null>;
	set(property: string, value: unknown): Promise<true | null>;
	invoke(args: readonly unknown[], options?: Reference.InvokeOptions): Promise<MaybeCompletionOf<unknown>>;
}

export namespace Script {
	export interface RunScriptOptions {
		timeout?: number | undefined;
	}
}

export class Script {
	readonly cachedDataRejected: boolean | undefined;
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	createCachedData(): Promise<Uint8Array<ArrayBuffer> | null>;
	run(realm: Realm | null, options?: Script.RunScriptOptions): Promise<MaybeCompletionOf<unknown>>;
}

export class SnapshotCreator {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	acquireModules(): [ name: string, module: Module ][];
	compileModule(code: string, options?: Compiler.CompileModuleOptions): Promise<MaybeCompletionOf<Module>>;
	createSnapshot(record: Module.SnapshotRecord): Promise<Uint8Array<ArrayBuffer>>;
	disposeAsync(): Promise<void>;
	instantiateRuntime(): Promise<Module>;
	static create(options?: SnapshotCreator.CreateOptions): Promise<SnapshotCreator>;
	static warmup(snapshot: Agent.SnapshotOptions): Promise<Uint8Array<ArrayBuffer>>;
}

export namespace SnapshotCreator {
	export interface CreateOptions {
		capabilities?: Record<string, Capability> | undefined;
		nativeModules?: readonly NativeModule[] | undefined;
	}
}

declare const exports: {
	Agent: typeof Agent;
	Capability: typeof Capability;
	Module: typeof Module;
	NativeModule: typeof NativeModule;
	Realm: typeof Realm;
	Script: typeof Script;
	SnapshotCreator: typeof SnapshotCreator;
};
export default exports;
