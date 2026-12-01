import type { AbstractModule, CompilerAgent, Module } from "@isolated-vm/experimental";
import * as fs from "node:fs/promises";
import { fileURLToPath } from "node:url";
import { mappedComparator, selectKey, stringComparator } from "./comparator.js";

/** Produces the `module.link` callback for a given agent, or snapshot compiler. */
export type Linker = Module.Linker;

/** Maps an import specifier to a fully-resolved module name. */
export type Resolver = (agent: CompilerAgent) =>
	(specifier: string, referrer: string | undefined, attributes?: Module.ImportAttributes) => string | undefined | Promise<string | undefined>;

/** Loads a module from its fully-resolved name. */
export type Loader = (agent: CompilerAgent) =>
	(name: string, attributes?: Module.ImportAttributes) => AbstractModule | undefined | Promise<AbstractModule | undefined>;

/** Links by resolving the specifier to a name, then loading that name. */
export function makeLinker(resolver: Resolver, loader: Loader): Linker {
	return agent => {
		const resolve = resolver(agent);
		const load = loader(agent);
		return async (specifier, referrer, attributes) => {
			const name = await resolve(specifier, referrer, attributes);
			if (name !== undefined) {
				return load(name, attributes);
			}
		};
	};
}

/** Tries each linker in order, returning the first module found. */
export function makeCompositeLinker(...linkers: Linker[]): Linker {
	return agent => {
		const callbacks = linkers.map(linker => linker(agent));
		return async (specifier, referrer, attributes) => {
			for (const callback of callbacks) {
				const module = await callback(specifier, referrer, attributes);
				if (module !== undefined) {
					return module;
				}
			}
		};
	};
}

/** Compiles & links modules from the file system. */
export function makeLocalFileSystemLinker(meta: ImportMeta): Linker {
	return makeLinker(makeLocalResolver(meta), makeCachedLoader(fileSystemLoader));
}

/** Links specifiers directly from a map of modules. */
export function makeStaticLinker(specifiersToModules: Record<string, AbstractModule>): Linker {
	const modules = new Map(Object.entries(specifiersToModules));
	return () => specifier => modules.get(specifier);
}

/** Compile modules once per specifier */
export function makeCachedLoader(loader: Loader): Loader {
	return agent => {
		const load = loader(agent);
		const modules = new Map<string, Promise<AbstractModule | undefined>>();
		return (name, attributes) => {
			const cacheKey = cacheKeyFor(name, attributes);
			const cached = modules.get(cacheKey);
			if (cached !== undefined) {
				return cached;
			}
			const module = Promise.try(load, name, attributes);
			modules.set(cacheKey, module);
			return module;
		};
	};
}

/** Compiles a module from the source text at a `file:` URL. The URL is the module's origin. */
const fileSystemLoader: Loader = agent => async name => {
	const sourceText = await fs.readFile(fileURLToPath(name), "utf8");
	const result = await agent.compileModule(sourceText, { origin: { name } });
	if (result?.complete) {
		return result.result;
	} else {
		throw new SyntaxError(`Module compilation failed for '${name}'`, { cause: result?.error });
	}
};

function cacheKeyFor(name: string, attributes: Module.ImportAttributes | undefined): string {
	const sortedAttributes = Object.entries(attributes ?? {}).sort(mappedComparator(stringComparator, selectKey));
	return `${name}#${JSON.stringify(sortedAttributes)}`;
}

function makeLocalResolver(meta: ImportMeta): Resolver {
	return () => specifier => meta.resolve(specifier);
}
