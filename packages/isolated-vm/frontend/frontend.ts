/* eslint-disable @typescript-eslint/no-empty-object-type */
import type { MaybeCompletionOf } from "../utility/completion.js";
import * as backend from "#backend";

type AbstractConstructor<Type> = abstract new (...args: never) => Type;

export namespace Compiler {
	export interface Location extends backend.Compiler.Location {
		line: number;
		column: number;
	}

	export interface SourceOrigin extends backend.Compiler.SourceOrigin {
		/**
		 * The name of this source. This is displayed in stack traces, and also guides module resolution
		 * of `import` statements and expressions. This does not *need* to be a URL, but it really
		 * should be.
		 */
		name?: string;

		/**
		 * The location of this source within its document. You would use this to reproduce a `<script
		 * />` tag in an HTML file. The script is actually located at an offset within another document.
		 */
		location?: Location;
	}

	export interface CompileModuleOptions extends backend.Compiler.CompileModuleOptions {
		origin?: SourceOrigin;
	}

	export interface CompileScriptOptions extends backend.Compiler.CompileScriptOptions {
		origin?: SourceOrigin;
	}
}

export namespace Agent {
	export namespace Clock {
		export interface Deterministic extends backend.Agent.Clock.Deterministic {
			type: "deterministic";
			epoch: Date;
			interval: number;
		}

		export interface Microtask extends backend.Agent.Clock.Microtask {
			type: "microtask";
			epoch?: Date | undefined;
		}

		export interface Realtime extends backend.Agent.Clock.Realtime {
			type: "realtime";
			epoch: Date;
		}

		export interface System extends backend.Agent.Clock.System {
			type: "system";
		}
	}

	export namespace CreateOptions {
		export type Clock = Clock.Deterministic | Clock.Microtask | Clock.Realtime | Clock.System;
	}

	export interface CreateOptions extends backend.Agent.CreateOptions {
		clock?: CreateOptions.Clock | undefined;
		memoryLimitBytes?: number | undefined;

		/**
		 * Callback to be invoked when a *very bad* error occurs. If this is invoked it means that v8
		 * has lost all control over the isolate, and all resources in use are totally unrecoverable.
		 * If you receive this error you should log the error, stop serving requests, finish
		 * outstanding work, and stop the process.
		 */
		onCatastrophicError?: ((message: string) => void) | undefined;
		randomSeed?: number | undefined;

		/**
		 * Startup snapshot created by `Agent.createSnapshot`. The buffer must not be modified after
		 * you pass it to isolated-vm. Also, obviously, untrusted input should not be supplied.
		 */
		snapshot?: Uint8Array | undefined;
	}

	export interface CreateSnapshotOptions {
		/** Modules available to the snapshot realm, by specifier */
		entrypoints: readonly string[];

		/** Linker for `entrypoints` */
		linker: Module.Linker;
	}
}

export interface CompilerAgent {
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
}

export interface Agent extends backend.Agent, CompilerAgent {
	[Symbol.asyncDispose]: () => Promise<void>;
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
	compileScript: (code: string, options?: Compiler.CompileScriptOptions) => Promise<MaybeCompletionOf<Script>>;
	createRealm: () => Promise<Realm | null>;
	disposeAsync: () => Promise<void>;
}

export interface AgentConstructor extends AbstractConstructor<Agent> {
	readonly name: string;
	readonly prototype: Agent;
	create: (this: void, options?: Agent.CreateOptions) => Promise<Agent>;
	createSnapshot: (this: void, options: Agent.CreateSnapshotOptions) => Promise<Uint8Array<ArrayBuffer>>;
}

export const Agent: AgentConstructor = backend.Agent as never;

export interface Capability extends backend.Capability {}

export interface CapabilityConstructor extends AbstractConstructor<Capability> {
	readonly name: string;
	readonly prototype: Capability;

	/**
	 * Creates a synchronous capability from the given callback. When invoked from an isolate the
	 * calling task is suspended until the value, or promise, returned by `callback` settles. The
	 * settled value is returned, or thrown, synchronously inside the isolate.
	 *
	 * Capabilities are one-shot objects. They are consumed by `realm.createCapability`.
	 */
	sync: (this: void, callback: (...args: never[]) => unknown) => Capability;

	/**
	 * Creates a fire-and-forget capability from the given callback. When invoked from an isolate
	 * the call returns `undefined` immediately and `callback` is scheduled on the nodejs thread.
	 * Its return value is ignored, and it is expected not to throw. A thrown error is raised as an
	 * `uncaughtException`.
	 *
	 * Capabilities are one-shot objects. They are consumed by `realm.createCapability`.
	 */
	void: (this: void, callback: (...args: never[]) => void) => Capability;
}

export const Capability: CapabilityConstructor = backend.Capability;

export interface AbstractModule extends backend.Module {}

export interface AbstractModuleConstructor extends AbstractConstructor<Module> {
	readonly name: string;
	readonly prototype: Module;
}

export const AbstractModule: AbstractModuleConstructor = backend.Module as never;

export namespace Module {
	export type ImportAttributes = Record<string, string>;

	export type Linker = (agent: CompilerAgent) => LinkerCallback;

	export type LinkerCallback = (
		/**
		 * The specifier of this import: `import {} from "specifier"`
		 */
		specifier: string,

		/**
		 * The fully-resolved name of the importing module
		 */
		referrer: string | undefined,

		/**
		 * Import attributes of this import: `import {} from "specifier" with { type: 'json' }`
		 */
		attributes?: ImportAttributes,
	) => AbstractModule | undefined | Promise<AbstractModule | undefined>;

	export interface EvaluateOptions extends backend.Module.EvaluateOptions {
		/**
		 * Maximum amount of time in milliseconds the module body is allowed to run before execution
		 * is canceled. Default is no timeout. See `Script.RunScriptOptions.timeout`.
		 */
		timeout?: number | undefined;
	}

	export interface Request extends backend.Module.Request {
		/**
		 * The specifier of this import: `import {} from "specifier"`
		 */
		specifier: string;

		/**
		 * Import attributes of this import: `import {} from "specifier" with { type: 'json' }`
		 */
		attributes?: ImportAttributes;
	}
}

/**
 * Compiled `SourceTextModule`. Created with `agent.compileModule`.
 */
export interface Module extends AbstractModule {
	readonly requests: readonly Module.Request[];
	readonly specifier: string | undefined;
	evaluate: (realm: Realm | null, options?: Module.EvaluateOptions) => Promise<MaybeCompletionOf<unknown>>;
	link: (realm: Realm | null, linker: Module.LinkerCallback) => Promise<void>;
}

export namespace NativeModule {
	export interface CreateOptions extends backend.NativeModule.CreateOptions {
		origin: string;
		suffix?: string;
	}
}

export interface NativeModule extends backend.NativeModule {
	instantiate: (realm: Realm | null) => Promise<AbstractModule | null>;
}

export interface NativeModuleConstructor extends AbstractConstructor<NativeModule> {
	readonly name: string;
	readonly prototype: NativeModule;
	create: (this: void, filename: string, options: NativeModule.CreateOptions) => Promise<NativeModule>;
}

export const NativeModule: NativeModuleConstructor = backend.NativeModule as never;

export namespace Realm {
	export type CapabilityInterface = Record<string, CapabilitySignature>;
	export type CapabilitySignature = Capability | string;

	export interface CreateCapabilityOptions extends backend.Realm.CreateCapabilityOptions {
		origin: string;
	}
}

export interface Realm extends backend.Realm {
	acquireGlobalObject: () => Promise<Reference<Record<string, unknown>>>;
	createCapability: (capability: Realm.CapabilityInterface, options: Realm.CreateCapabilityOptions) => Promise<AbstractModule | null>;
	instantiateRuntime: () => Promise<AbstractModule | null>;
	snapshotModules: () => Promise<[ specifier: string, module: Module ][] | null>;
}

export interface RealmConstructor extends AbstractConstructor<Realm> {
	readonly name: string;
	readonly prototype: Realm;
}

export const Realm: RealmConstructor = backend.Realm as never;

export namespace Reference {
	export interface TransferOptions extends backend.Reference.TransferOptions {
		transfer?: readonly unknown[];
	}

	export interface InvokeOptions extends backend.Reference.InvokeOptions, TransferOptions {
		/**
		 * Maximum amount of time in milliseconds the function is allowed to run before execution is
		 * canceled. Default is no timeout. See `Script.RunScriptOptions.timeout`.
		 */
		timeout?: number | undefined;
	}

	export type InvokeArguments<Value> = Value extends (...args: infer Args) => unknown ? Args : never;
	export type InvokeResult<Value> = Value extends (...args: never[]) => infer Result ? Result : never;
}

export interface Reference<Type = unknown> extends backend.Reference {
	copy: () => Promise<Type>;
	invoke: (args: Reference.InvokeArguments<Type>, options?: Reference.InvokeOptions) => Promise<MaybeCompletionOf<Reference.InvokeResult<Type>>>;
	set: (property: string, value: unknown) => Promise<true | null>;

	// eslint-disable-next-line @typescript-eslint/method-signature-style
	get<Key extends keyof Type>(property: Key): Promise<Reference<Type[Key]> | null>;
	// eslint-disable-next-line @typescript-eslint/method-signature-style
	get(property: string): Promise<Reference | null>;
}

export namespace Script {
	export interface RunScriptOptions extends backend.Script.RunScriptOptions {
		/**
		 * Maximum amount of time in milliseconds this script is allowed to run before execution is
		 * canceled. Default is no timeout.
		 */
		timeout?: number | undefined;
	}
}

export interface Script extends backend.Script {
	run: (realm: Realm | null, options?: Script.RunScriptOptions) => Promise<MaybeCompletionOf<unknown>>;
}

export interface ScriptConstructor extends AbstractConstructor<Script> {
	readonly name: string;
	readonly prototype: Script;
}

export const Script: ScriptConstructor = backend.Script as never;
