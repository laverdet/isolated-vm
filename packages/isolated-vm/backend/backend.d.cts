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

	export interface CompileModuleOptions {
		origin?: SourceOrigin;
	}

	export interface CompileScriptOptions {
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
		onCatastrophicError?: ((message: string) => void) | undefined;
		randomSeed?: number | undefined;
		snapshot?: SnapshotOptions | undefined;
	}

	export interface SnapshotOptions {
		payload: Uint8Array;
	}
}

export class Agent {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	disposeAsync(): Promise<void>;
	compileModule(code: string, options?: Compiler.CompileModuleOptions): Promise<MaybeCompletionOf<Module>>;
	compileScript(code: string, options?: Compiler.CompileScriptOptions): Promise<MaybeCompletionOf<Script>>;
	createRealm(): Promise<Realm | null>;
	instantiateRuntime(): Promise<Module | null>;
	static create(options?: Agent.CreateOptions): Promise<Agent>;
}

export class Capability {
	readonly #private;
	static sync(this: void, callback: (...args: never[]) => unknown): Capability;
	static void(this: void, callback: (...args: never[]) => void): Capability;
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
		attributes?: ImportAttributes;
	}

	export interface SnapshotRecord {
		entrypoints: readonly Module[];
		linkRecord: LinkRecord;
		names: readonly string[];
	}
}

export class Module {
	readonly requests: readonly Module.Request[];
	readonly specifier: string | undefined;
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	_link(realm: Realm | null, linker: Module.LinkRecord): Promise<void>;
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

export namespace Realm {
	export type CapabilityInterface = Record<string, CapabilitySignature>;
	export type CapabilitySignature = Capability | string;

	export interface CreateCapabilityOptions {
		origin: string;
	}
}

export class Realm {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	acquireGlobalObject(): Promise<Reference>;
	createCapability(capability: Realm.CapabilityInterface, options: Realm.CreateCapabilityOptions): Promise<Module | null>;
	release(): void;
	snapshotModules(): Promise<[ name: string, module: Module ][] | null>;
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
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	run(realm: Realm | null, options?: Script.RunScriptOptions): Promise<MaybeCompletionOf<unknown>>;
}

export class SnapshotCreator {
	readonly #private;
	protected constructor(secret: Secret, ...args: unknown[]);
	compileModule(code: string, options?: Compiler.CompileModuleOptions): Promise<MaybeCompletionOf<Module>>;
	createSnapshot(record: Module.SnapshotRecord): Promise<Uint8Array<ArrayBuffer>>;
	disposeAsync(): Promise<void>;
	instantiateRuntime(): Promise<Module>;
	snapshotModules(): Promise<[ name: string, module: Module ][]>;
	static create(cold?: Agent.SnapshotOptions): Promise<SnapshotCreator>;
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
