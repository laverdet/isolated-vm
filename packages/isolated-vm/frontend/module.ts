import type * as backend from "#backend";
import type { Module } from "./frontend.js";
import { extend } from "@isolated-vm/experimental/utility/object";
import { AbstractModule } from "./frontend.js";

export { AbstractModule };

/** @internal */
export async function makeLinkRecord(roots: readonly AbstractModule[], linker: Module.LinkerCallback): Promise<backend.Module.LinkRecord> {
	const modules: AbstractModule[] = [];
	const payload: number[] = [];
	const seen = new Map<AbstractModule, number>();
	const link = async (module: AbstractModule): Promise<number> => {
		const existing = seen.get(module);
		if (existing !== undefined) {
			return existing;
		}
		const moduleId = modules.length;
		seen.set(module, moduleId);
		modules.push(module);
		const { requests, specifier: referrer } = module;
		const payloadIndex = payload.length + 1;
		payload.push(requests.length, ...requests.map(() => -1));
		await Promise.all(requests.map(async ({ specifier, attributes }, ii) => {
			const result = await linker(specifier, referrer, attributes);
			if (result === undefined) {
				let message = `Cannot find module '${specifier}'`;
				if (referrer !== undefined) {
					message += ` imported from ${referrer}`;
				}
				if (attributes !== undefined && Object.keys(attributes).length > 0) {
					message += ` with attributes ${JSON.stringify(attributes)}`;
				}
				throw new Error(message);
			}
			payload[payloadIndex + ii] = await link(result);
		}));
		return moduleId;
	};
	await Promise.all(roots.map(link));
	return { modules, payload };
}

extend(AbstractModule, {
	async link(this: Module, realm, linker) {
		return this._link(realm, await makeLinkRecord([ this ], linker));
	},
});
