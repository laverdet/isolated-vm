import type { AbstractModule, CompilerAgent, Module, Realm } from "@isolated-vm/experimental";
import * as fs from "node:fs/promises";
import { fileURLToPath } from "node:url";
import { resolve } from "@loaderkit/resolve/esm";
import { defaultAsyncFileSystem } from "@loaderkit/resolve/fs";
import { mappedComparator, selectKey, stringComparator } from "./comparator.js";

export type Linker = Module.Linker;
export type Resolver = Module.Resolver;
export type Loader = Module.Loader;

/** Produces the `module.link` callback of `linker` for `agent`. */
export function bindLinker(linker: Linker, agent: CompilerAgent): Module.LinkerCallback {
	const { resolver } = linker;
	const loader = linker.loader(agent);
	return async (specifier, referrer, attributes) => {
		const name = await resolver(specifier, referrer, attributes);
		if (name !== undefined) {
			return loader(name, attributes);
		}
	};
}

/**
 * Tries each linker in order. The first resolver to return a name decides the name, and then each
 * loader is tried in order with that name.
 */
export function makeCompositeLinker(...linkers: Linker[]): Linker {
	return {
		async resolver(specifier, referrer, attributes) {
			for (const { resolver } of linkers) {
				const name = await resolver(specifier, referrer, attributes);
				if (name !== undefined) {
					return name;
				}
			}
		},
		loader(agent) {
			const loaders = linkers.map(linker => linker.loader(agent));
			return async (name, attributes) => {
				for (const loader of loaders) {
					const module = await loader(name, attributes);
					if (module !== undefined) {
						return module;
					}
				}
			};
		},
	};
}

/** Compiles & links modules from the file system. */
export function makeLocalFileSystemLinker(parentURL: string): Linker {
	const parent = new URL(parentURL);
	return {
		resolver: async (specifier, referrer) => {
			const referrerURL = referrer === undefined ? parent : new URL(referrer);
			const { url } = await resolve(defaultAsyncFileSystem, specifier, referrerURL);
			return url.href;
		},
		loader: makeCachedLoader(fileSystemLoader),
	};
}

/** Links the modules returned by `realm.acquireModules` */
export function makeRealmLinker(realm: Realm): Linker {
	return makeEntriesLinker(realm.acquireModules());
}

/** Links specifiers directly from a map of modules. The specifier is the name. */
export function makeStaticLinker(specifiersToModules: Record<string, AbstractModule>): Linker {
	return makeEntriesLinker(Object.entries(specifiersToModules));
}

/** Links specifiers directly from `[ name, module ]` entries. The specifier is the name. */
function makeEntriesLinker(entries: Iterable<readonly [ name: string, module: AbstractModule ]>): Linker {
	const modules = new Map(entries);
	return {
		resolver: specifier => modules.has(specifier) ? specifier : undefined,
		loader: () => name => modules.get(name),
	};
}

/** Compile modules once per name */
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
