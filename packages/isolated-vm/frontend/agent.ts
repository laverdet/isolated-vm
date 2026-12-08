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
	create: (this: void, cold?: Agent.SnapshotOptions) => Promise<SnapshotCreator>;
}

const SnapshotCreator: SnapshotCreatorConstructor = backend.SnapshotCreator as never;

extend(Agent, {
	async [Symbol.asyncDispose](this: Agent) {
		await this.disposeAsync();
	},
}, {
	async createSnapshot(options) {
		const cold = await snapshotWith(options.entrypoints, options.linker);
		const warmup = options.warmup ?? [];
		return warmup.length === 0 ? cold : snapshotWith(warmup, options.linker, cold);
	},
});

/**
 * Evaluates `specifiers` in a snapshot creator and returns the snapshot. Given `cold`, the creator
 * warms it up instead: `specifiers` may only import its entrypoints, and are discarded after
 * evaluation.
 */
async function snapshotWith(specifiers: readonly string[], linker: Module.Linker, cold?: Uint8Array): Promise<Uint8Array<ArrayBuffer>> {
	const creator = await SnapshotCreator.create(cold && { payload: cold });
	try {
		const { resolver } = linker;
		const loader = linker.loader(creator);

		// Entrypoints of `cold`, by the name `resolver` gave them
		const snapshotModules = cold && new Map(await creator.snapshotModules());
		const resolved = await Promise.all(specifiers.map(async specifier => {
			const name = await resolver(specifier, undefined);
			const module = name === undefined ? undefined : await (snapshotModules?.get(name) ?? loader(name));
			if (name === undefined || module === undefined) {
				throw new Error(`Cannot find module '${specifier}'`);
			}
			return { name, module };
		}));
		const entrypoints = resolved.map(entry => entry.module);
		const names = resolved.map(entry => entry.name);
		const linkRecord = await makeLinkRecord(entrypoints, async (specifier, referrer, attributes) => {
			const name = await resolver(specifier, referrer, attributes);
			if (snapshotModules === undefined) {
				return name === undefined ? undefined : loader(name, attributes);
			}
			const module = name === undefined ? undefined : snapshotModules.get(name);
			if (module === undefined) {
				const from = referrer === undefined ? "" : ` imported from ${referrer}`;
				throw new Error(`Module '${specifier}'${from} is not a snapshot entrypoint`);
			}
			return module;
		});
		return await creator.createSnapshot({ entrypoints, linkRecord, names });
	} finally {
		await creator.disposeAsync();
	}
}
