import type { Compiler, CompilerAgent, Module } from "./frontend.js";
import type { MaybeCompletionOf } from "@isolated-vm/experimental/utility/completion";
import { extend } from "@isolated-vm/experimental/utility/object";
import * as backend from "#backend";
import { Agent } from "./frontend.js";
import { makeLinkRecord } from "./module.js";

export { Agent };

interface SnapshotCreator extends backend.SnapshotCreator, CompilerAgent {
	acquireModules: () => [ name: string, module: Module ][];
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
	instantiateRuntime: () => Promise<Module>;
}

interface SnapshotCreatorConstructor {
	readonly name: string;
	readonly prototype: SnapshotCreator;
	create: (this: void, options?: backend.SnapshotCreator.CreateOptions) => Promise<SnapshotCreator>;
	warmup: (this: void, snapshot: backend.Agent.SnapshotOptions) => Promise<Uint8Array<ArrayBuffer>>;
}

const SnapshotCreator: SnapshotCreatorConstructor = backend.SnapshotCreator as never;

extend(Agent, {
	async [Symbol.asyncDispose](this: Agent) {
		await this.disposeAsync();
	},
}, {
	async createSnapshot(options) {
		const { capabilities, entrypoints, linker, nativeModules, warmup = [] } = options;
		const creator = await SnapshotCreator.create({ capabilities, nativeModules });
		// The cold snapshot evaluates `entrypoints`. `warmup` modules are linked into the same module
		// graph and recorded, but not evaluated.
		const cold = await async function() {
			try {
				const loader = linker.loader(creator);

				// Declared capabilities and native modules. A specifier which names one is resolved to it.
				const provided = new Map(creator.acquireModules());
				const resolver: Module.Resolver = (specifier, referrer, attributes) =>
					provided.has(specifier) ? specifier : linker.resolver(specifier, referrer, attributes);
				const resolve = async (specifier: string) => {
					const name = await resolver(specifier);
					const module = name === undefined ? undefined : await (provided.get(name) ?? loader(name));
					if (name === undefined || module === undefined) {
						throw new Error(`Cannot find module '${specifier}'`);
					}
					return { name, module };
				};
				const [ resolvedEntrypoints, resolvedWarmups ] = await Promise.all([
					Promise.all(entrypoints.map(resolve)),
					Promise.all(warmup.map(resolve)),
				]);
				const entrypointModules = resolvedEntrypoints.map(entry => entry.module);
				const warmupModules = resolvedWarmups.map(entry => entry.module);
				const linkRecord = await makeLinkRecord([ ...entrypointModules, ...warmupModules ], async (specifier, referrer, attributes) => {
					const name = await resolver(specifier, referrer, attributes);
					return name === undefined ? undefined : provided.get(name) ?? loader(name, attributes);
				});
				return await creator.createSnapshot({
					entrypoints: entrypointModules,
					linkRecord,
					names: resolvedEntrypoints.map(entry => entry.name),
					warmup: warmupModules,
				});
			} finally {
				await creator.disposeAsync();
			}
		}();
		if (warmup.length === 0) {
			return cold;
		} else {
			return SnapshotCreator.warmup({ payload: cold, nativeModules });
		}
	},
});
