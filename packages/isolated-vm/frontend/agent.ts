import type { Module } from "./module.js";
import type { SourceOrigin } from "./script.js";
import type { MaybeCompletionOf } from "@isolated-vm/experimental/utility/completion";
import type { Constructor } from "@isolated-vm/experimental/utility/object";
import { extend } from "@isolated-vm/experimental/utility/object";
import * as backend from "#backend";
import { makeLinkRecord } from "./module.js";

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

		/**
		 * Callback to be invoked when a *very bad* error occurs. If this is invoked it means that v8
		 * has lost all control over the isolate, and all resources in use are totally unrecoverable. If
		 * you receive this error you should log the error, stop serving requests, finish outstanding
		 * work, and stop the process.
		 */
		onCatastrophicError?: ((message: string) => void) | undefined;
		randomSeed?: number | undefined;

		/**
		 * Startup snapshot created by `Agent.createSnapshot`. The buffer must not be modified after you
		 * pass it to isolated-vm. Also, obviously, untrusted input should not be supplied.
		 */
		snapshot?: Uint8Array | undefined;
	}

	export interface CreateSnapshotOptions {
		/** Modules available to the snapshot realm, by specifier */
		entrypoints: readonly string[];

		/** Linker for `entrypoints` */
		linker: Module.Linker;
	}

	export interface CompileModuleOptions {
		origin?: SourceOrigin;
	}

	export interface CompileScriptOptions {
		origin?: SourceOrigin;
	}
}

export interface CompilerAgent {
	compileModule: (code: string, options?: Agent.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
}

export interface Agent extends backend.Agent {
	[Symbol.asyncDispose]: () => Promise<void>;
}

interface AgentConstructor {
	createSnapshot: (this: void, options: Agent.CreateSnapshotOptions) => Promise<Uint8Array<ArrayBuffer>>;
}

export const Agent: typeof backend.Agent & AgentConstructor = backend.Agent as typeof backend.Agent & AgentConstructor;

extend(Agent as unknown as Constructor<Agent> & AgentConstructor, {
	async [Symbol.asyncDispose](this: Agent) {
		await this.disposeAsync();
	},
}, {
	async createSnapshot(options) {
		const creator = await backend.SnapshotCreator.create();
		try {
			const specifiers = options.entrypoints;
			const linker = options.linker(creator);
			const resolve = async (specifier: string) => {
				const module = await linker(specifier, undefined);
				if (module === undefined) {
					throw new Error(`Cannot find module '${specifier}'`);
				}
				return module;
			};
			const entrypoints = await Promise.all(specifiers.map(resolve));
			const linkRecord = await makeLinkRecord(entrypoints, linker);
			return await creator.createSnapshot({ entrypoints, linkRecord, specifiers });
		} finally {
			await creator.disposeAsync();
		}
	},
});
