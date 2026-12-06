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
