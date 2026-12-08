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
}

interface SnapshotCreatorConstructor {
	readonly name: string;
	readonly prototype: SnapshotCreator;
	create: (this: void) => Promise<SnapshotCreator>;
}

const SnapshotCreator: SnapshotCreatorConstructor = backend.SnapshotCreator as never;

extend(Agent, {
	async [Symbol.asyncDispose](this: Agent) {
		await this.disposeAsync();
	},
}, {
	async createSnapshot(options) {
		const creator = await SnapshotCreator.create();
		try {
			const { resolver } = options.linker;
			const loader = options.linker.loader(creator);
			const resolved = await Promise.all(options.entrypoints.map(async specifier => {
				const name = await resolver(specifier, undefined);
				const module = name === undefined ? undefined : await loader(name);
				if (name === undefined || module === undefined) {
					throw new Error(`Cannot find module '${specifier}'`);
				}
				return { name, module };
			}));
			const entrypoints = resolved.map(entry => entry.module);
			const names = resolved.map(entry => entry.name);
			const linkRecord = await makeLinkRecord(entrypoints, async (specifier, referrer, attributes) => {
				const name = await resolver(specifier, referrer, attributes);
				return name === undefined ? undefined : loader(name, attributes);
			});
			return await creator.createSnapshot({ entrypoints, linkRecord, names });
		} finally {
			await creator.disposeAsync();
		}
	},
});
