import type { Compiler, CompilerAgent, Module } from "./frontend.js";
import type { MaybeCompletionOf } from "@isolated-vm/experimental/utility/completion";
import { extend } from "@isolated-vm/experimental/utility/object";
import * as backend from "#backend";
import { Agent } from "./frontend.js";
import { makeLinkRecord } from "./module.js";

export { Agent };

interface SnapshotCreator extends backend.SnapshotCreator, CompilerAgent {
	compileModule: (code: string, options?: Compiler.CompileModuleOptions) => Promise<MaybeCompletionOf<Module>>;
	instantiateRuntime: () => Promise<Module>;
	snapshotModules: () => Promise<[ name: string, module: Module ][]>;
}

interface SnapshotCreatorConstructor {
	readonly name: string;
	readonly prototype: SnapshotCreator;
	create: (this: void, options?: backend.SnapshotCreator.CreateOptions) => Promise<SnapshotCreator>;
}

const SnapshotCreator: SnapshotCreatorConstructor = backend.SnapshotCreator as never;

extend(Agent, {
	async [Symbol.asyncDispose](this: Agent) {
		await this.disposeAsync();
	},
}, {
	async createSnapshot(options) {
		const { capabilities, entrypoints, linker, nativeModules } = options;
		const cold = await snapshotWith(entrypoints, linker, { capabilities, nativeModules });
		const warmup = options.warmup ?? [];
		if (warmup.length === 0) {
			return cold;
		} else {
			return snapshotWith(warmup, linker, { snapshot: { payload: cold, nativeModules } });
		}
	},
});

/**
 * Evaluates `specifiers` in a snapshot creator and returns the snapshot. Given a snapshot, the
 * creator warms it up instead: `specifiers` may only import its entrypoints and capabilities, and
 * are discarded after evaluation.
 */
async function snapshotWith(specifiers: readonly string[], linker: Module.Linker, options: backend.SnapshotCreator.CreateOptions): Promise<Uint8Array<ArrayBuffer>> {
	const creator = await SnapshotCreator.create(options);
	try {
		const loader = linker.loader(creator);
		const warm = options.snapshot !== undefined;

		// Declared capabilities, and the entrypoints of the cold snapshot by the name `resolver` gave
		// them. A specifier which names one of these modules is resolved to it.
		const provided = new Map(await creator.snapshotModules());
		const resolver: Module.Resolver = (specifier, referrer, attributes) =>
			provided.has(specifier) ? specifier : linker.resolver(specifier, referrer, attributes);
		const resolved = await Promise.all(specifiers.map(async specifier => {
			const name = await resolver(specifier, undefined);
			const module = name === undefined ? undefined : await (provided.get(name) ?? loader(name));
			if (name === undefined || module === undefined) {
				throw new Error(`Cannot find module '${specifier}'`);
			}
			return { name, module };
		}));
		const entrypoints = resolved.map(entry => entry.module);
		const names = resolved.map(entry => entry.name);
		const linkRecord = await makeLinkRecord(entrypoints, async (specifier, referrer, attributes) => {
			const name = await resolver(specifier, referrer, attributes);
			const module = name === undefined ? undefined : provided.get(name);
			if (module !== undefined) {
				return module;
			} else if (warm) {
				const from = referrer === undefined ? "" : ` imported from ${referrer}`;
				throw new Error(`Module '${specifier}'${from} is not a snapshot entrypoint`);
			}
			return name === undefined ? undefined : loader(name, attributes);
		});
		return await creator.createSnapshot({ entrypoints, linkRecord, names });
	} finally {
		await creator.disposeAsync();
	}
}
