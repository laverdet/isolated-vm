// eslint-disable-next-line @typescript-eslint/triple-slash-reference -- For `@isolated/runtime` tests
/// <reference path="./rt.d.ts" preserve="true" />
import type { Compiler, Module, Realm, Reference, Script } from "@isolated-vm/experimental";
import { afterEach } from "node:test";
import { Agent, Capability, expect, expectComplete, steadyClockTime } from "@isolated-vm/experimental";
import { bindLinker, makeCompositeLinker, makeLocalFileSystemLinker, makeRealmLinker, makeStaticLinker } from "@isolated-vm/experimental/utility/linker";

export { expect, expectComplete, expectThrow } from "@isolated-vm/experimental/utility/completion";

/** Bun runs every test file in one process, can't transfer `SharedArrayBuffer`, and has no `node:zlib` for the addon */
export const isBun: boolean = "isBun" in process;

export interface TestAgentOptions extends Agent.CreateOptions {
	/** Capability modules, keyed by name. `{ name }` is imported as `"test:name"`, unless the name has a scheme already. */
	capabilities?: Record<string, Capability | Capability.Interface>;
	/** Module source evaluated once, after `rt` and `assert` are installed */
	install?: string;
	/** Compiles `@isolated-vm/*` packages from the file system, resolved as this module would resolve them */
	packages?: ImportMeta;
	/**
	 * Runs timers as soon as the host is idle, in deadline order, by skipping the realm's timer clock
	 * ahead to each deadline. An interval which is never cleared runs forever.
	 */
	immediateTimers?: boolean;
}

export interface UnsafeModuleOptions extends Compiler.CompileModuleOptions, Module.EvaluateOptions {
	/** Module source placed before the function, for its imports */
	prelude?: string;
}

/** Settles a promise in the realm, which resolves once the realm has done so */
export interface HostResolvers<Type> {
	resolve: (value: Type) => Promise<void>;
	reject: (reason: unknown) => Promise<void>;
}

type NamedPromises = Map<string, PromiseWithResolvers<unknown>>;
type Settle = (name: string, fulfilled: boolean, value: unknown) => void;

/**
 * Testing `Agent` utilities. One `Realm` is included, along with runtime and assert support.
 */
export class TestAgent implements AsyncDisposable {
	readonly agent: Agent;
	readonly realm: Realm;
	readonly linker: Module.LinkerCallback;
	readonly #global;
	readonly #promises;
	readonly #settle;
	readonly #stack;
	#nextModule = 0;

	private constructor(
		stack: AsyncDisposableStack,
		agent: Agent,
		realm: Realm,
		linker: Module.Linker,
		global: Reference,
		promises: NamedPromises,
		settle: Reference<Settle>,
	) {
		this.agent = agent;
		this.realm = realm;
		this.linker = bindLinker(linker, agent);
		this.#global = global;
		this.#promises = promises;
		this.#settle = settle;
		this.#stack = stack;
	}

	/** Creates an agent and a realm, with the modules requested in `options` ready to link */
	static async create(options: TestAgentOptions = {}): Promise<TestAgent> {
		await using stack = new AsyncDisposableStack();
		const { capabilities, immediateTimers, install, packages, ...createOptions } = options;
		const agent = stack.use(await Agent.create(createOptions));
		const timers = immediateTimers ? makeImmediateTimerCapability(stack) : makeTimerCapability(stack);
		let settle: Reference<Settle> | undefined;
		const promises: NamedPromises = new Map();
		const realm = expect(await agent.createRealm({
			capabilities: {
				"isolated-vm:capability/timers": timers,
				"isolated-vm:test/promises": new Capability({
					initialize: Capability.sync((reference: unknown) => {
						settle = reference as Reference<Settle>;
					}),
					settle: Capability.void((name: unknown, fulfilled: unknown, value: unknown) => {
						const { resolve, reject } = namedResolvers(promises, String(name));
						(fulfilled ? resolve : reject)(value);
					}),
				}),
				...Object.fromEntries(
					Object.entries(capabilities ?? {}).map(([ name, capability ]) => [
						name.includes(":") ? name : `test:${name}`,
						capability instanceof Capability ? capability : new Capability(capability),
					]),
				),
			},
		}));
		const linkers = [
			makeRealmLinker(realm),
			makeStaticLinker({ "isolated-vm:runtime": expect(await agent.instantiateRuntime()) }),
		];
		if (packages) {
			linkers.push(makeLocalFileSystemLinker(packages.url));
		}
		const linker = makeCompositeLinker(...linkers);
		const rt = expectComplete(await agent.compileModule(`
			import * as rt from "isolated-vm:runtime";
			import { initialize, settle } from "isolated-vm:test/promises";
			globalThis.rt = rt;
			globalThis.assert = (${String(makeAssert)})();
			Object.assign(globalThis, (${String(makeNamedPromises)})(initialize, settle));
			${install ?? ""}`));
		await rt.link(realm, bindLinker(linker, agent));
		expectComplete(await rt.evaluate(realm));
		return new TestAgent(stack.move(), agent, realm, linker, await realm.acquireGlobalObject(), promises, settle!);
	}

	/** Returns the promise which the realm settles through `resolversFor(name)` */
	withPromise<Type = unknown>(name: string): Promise<Type> {
		return namedResolvers(this.#promises, name).promise as Promise<Type>;
	}

	/** Returns resolvers for the promise which the realm awaits through `promiseFor(name)` */
	withResolvers<Type = void>(name: string): HostResolvers<Type> {
		const settle = async (fulfilled: boolean, value: unknown) => {
			expectComplete(await this.#settle.invoke([ name, fulfilled, value ]));
		};
		return {
			resolve: value => settle(true, value),
			reject: reason => settle(false, reason),
		};
	}

	/**
	 * Runs a host function from its source text in a script. "unsafe" because you shouldn't be
	 * stringifying functions like this. Resolves `null` if the script was terminated.
	 */
	unsafeScript<Args extends unknown[], Type>(code: (...args: Args) => Type, ...args: Args): Promise<Type>;
	unsafeScript<Args extends unknown[], Type>(options: Script.RunScriptOptions, code: (...args: Args) => Type, ...args: Args): Promise<Type | null>;
	async unsafeScript(first: Script.RunScriptOptions | ((...args: never[]) => unknown), ...rest: unknown[]): Promise<unknown> {
		const options = typeof first === "function" ? undefined : first;
		const [ code, ...args ] = typeof first === "function" ? [ first, ...rest ] : rest;
		const source = `(${String(code)})(${args.map(arg => JSON.stringify(arg)).join(",")})`;
		// Compilation reports `null` too when the agent was terminated in the meantime
		const compiled = await this.agent.compileScript(source);
		if (compiled === null) {
			return null;
		}
		const completion = await expectComplete(compiled).run(this.realm, options);
		return completion === null ? null : expectComplete(completion);
	}

	/**
	 * Runs a host function from its source text in a module. It can return a promise, which the
	 * module awaits. The result is copied out of the realm.
	 */
	unsafeModule<Args extends unknown[], Result>(code: (...args: Args) => Result, ...args: Args): Promise<Result>;
	unsafeModule<Args extends unknown[], Result>(prelude: string, code: (...args: Args) => Result, ...args: Args): Promise<Result>;
	unsafeModule<Args extends unknown[], Result>(options: UnsafeModuleOptions, code: (...args: Args) => Result, ...args: Args): Promise<Result | null>;
	async unsafeModule(first: string | UnsafeModuleOptions | ((...args: never[]) => unknown), ...rest: unknown[]): Promise<unknown> {
		const { prelude = "", origin, timeout } = typeof first === "string"
			? { prelude: first }
			: typeof first === "object" ? first : {};
		const [ code, ...args ] = typeof first === "function" ? [ first, ...rest ] : rest;
		// The result is left on the global object, under a name unique to this call
		const key = `unsafeModule${this.#nextModule++}`;
		const module = expectComplete(await this.agent.compileModule(`
			${prelude}
			globalThis[${JSON.stringify(key)}] = await (${String(code)})(${args.map(arg => JSON.stringify(arg)).join(",")});
		`, origin === undefined ? undefined : { origin }));
		await module.link(this.realm, this.linker);
		const { promise: evaluated, resolve: onEvaluated } = Promise.withResolvers<unknown>();
		const completion = await module.evaluate(this.realm, { onEvaluated, timeout });
		if (completion === null) {
			// Terminated, so `onEvaluated` will never be invoked
			return null;
		}
		expectComplete(completion);
		const error = await evaluated;
		if (error !== null) {
			throw error instanceof Error ? error : new Error("Module evaluation failed", { cause: error });
		}
		return this.unsafeScript((key: string) => {
			const global = globalThis as unknown as Record<string, unknown>;
			const result = global[key];
			delete global[key];
			return result;
		}, key);
	}

	/** Returns a reference to a host function defined in the realm from its source, so it can't close over anything */
	async defineFunction<Fn extends (...args: never[]) => unknown>(code: Fn): Promise<Reference<Fn>> {
		const script = expectComplete(await this.agent.compileScript(`new rt.Reference(${String(code)})`));
		return expectComplete(await script.run(this.realm)) as Reference<Fn>;
	}

	/** Returns a reference to `globalThis[name]` */
	async get(name: string): Promise<Reference> {
		return expect(await this.#global.get(name));
	}

	/**
	 * Allocates garbage in the realm until a full collection has run. Nothing can force one there,
	 * so this watches an object of its own through a `WeakRef` until it is gone.
	 * TODO: collect garbage for testing
	 */
	async collectGarbage(): Promise<void> {
		// A `WeakRef` holds its target for the rest of the job which made or read it, so each look is
		// its own invocation
		const makeProbe = () => {
			const weak = new WeakRef({});
			return () => {
				const garbage: unknown[] = [];
				for (let ii = 0; ii < 20; ++ii) {
					garbage.push(new Array(50_000).fill(ii));
				}
				return weak.deref() === undefined;
			};
		};
		const script = expectComplete(await this.agent.compileScript(`new rt.Reference((${String(makeProbe)})())`));
		const isCollected = expectComplete(await script.run(this.realm)) as Reference<() => boolean>;
		for (let round = 0; round < 1000; ++round) {
			if (expectComplete(await isCollected.invoke([]))) {
				return;
			}
		}
		throw new Error("Garbage was not collected");
	}

	/** Copies `globalThis[name]` */
	async copy(name: string): Promise<unknown> {
		const reference = await this.get(name);
		return reference.copy();
	}

	/** Assigns `globalThis[name]` */
	async set(name: string, value: unknown): Promise<void> {
		expect(await this.#global.set(name, value));
	}

	async [Symbol.asyncDispose](): Promise<void> {
		return this.#stack.disposeAsync();
	}
}

type Wake = Reference<(now?: number) => void>;

/**
 * Real-time `isolated-vm:capability/timers`. Same as `makeDefaultTimerCapability` in
 * `@isolated-vm/runtime`, which this package can't import.
 */
function makeTimerCapability(stack: AsyncDisposableStack): Capability {
	const handles = new Set<NodeJS.Timeout>();
	stack.defer(() => {
		for (const handle of handles) {
			clearTimeout(handle);
		}
	});
	let wake: Wake | undefined;
	return new Capability({
		initialize: Capability.void((reference: unknown) => {
			wake = reference as Wake;
		}),
		schedule: Capability.void((timeout: unknown) => {
			const handle = setTimeout(
				() => {
					handles.delete(handle);
					void wake?.invoke([]);
				},
				Math.max(0, Number(timeout) - steadyClockTime()));
			handles.add(handle);
		}),
	});
}

/** `isolated-vm:capability/timers` for `immediateTimers` */
function makeImmediateTimerCapability(stack: AsyncDisposableStack): Capability {
	let wake: Wake | undefined;
	let handle: NodeJS.Immediate | undefined;
	let deadline = Infinity;
	stack.defer(() => clearImmediate(handle));
	return new Capability({
		initialize: Capability.void((reference: unknown) => {
			wake = reference as Wake;
		}),
		schedule: Capability.void((timeout: unknown) => {
			deadline = Math.min(deadline, Number(timeout));
			handle ??= setImmediate(() => {
				const now = deadline;
				handle = undefined;
				deadline = Infinity;
				void wake?.invoke([ now ]);
			});
		}),
	});
}

/** Returns the resolvers of the promise named `name`, creating it if needed */
function namedResolvers(promises: NamedPromises, name: string): PromiseWithResolvers<unknown> {
	const resolvers = promises.get(name);
	if (resolvers === undefined) {
		const created = Promise.withResolvers();
		promises.set(name, created);
		return created;
	}
	return resolvers;
}

/**
 * Source of the realm's `promiseFor` and `resolversFor`, which pair with the host's `withResolvers`
 * and `withPromise`. This runs in the realm from its source text, so it can't close over anything.
 */
function makeNamedPromises(initialize: (reference: unknown) => void, settle: Settle) {
	const promises: NamedPromises = new Map();
	const resolversFor = (name: string) => {
		const resolvers = promises.get(name);
		if (resolvers === undefined) {
			const created = Promise.withResolvers();
			promises.set(name, created);
			return created;
		}
		return resolvers;
	};
	initialize(new rt.Reference((name: string, fulfilled: boolean, value: unknown) => {
		const { resolve, reject } = resolversFor(name);
		(fulfilled ? resolve : reject)(value);
	}));
	return {
		promiseFor: (name: string) => resolversFor(name).promise,
		resolversFor: (name: string) => ({
			resolve: (value?: unknown) => { settle(name, true, value); },
			reject: (reason?: unknown) => { settle(name, false, reason); },
		}),
	};
}

/** Source of the realm's `Assert`. This runs in the realm from its source text, so it can't close over anything. */
function makeAssert() {
	const inspect = (value: unknown) => {
		try {
			const plain = value === undefined || typeof value === "function" || typeof value === "symbol";
			return plain || value instanceof RegExp ? String(value) : JSON.stringify(value);
		} catch {
			return String(value);
		}
	};
	const fail = (actual: unknown, relation: string, expected: unknown): never => {
		throw new Error(`Expected ${inspect(actual)} ${relation} ${inspect(expected)}`);
	};
	const isDeepEqual = (actual: unknown, expected: unknown): boolean => {
		if (Object.is(actual, expected)) {
			return true;
		} else if (
			typeof actual !== "object" || typeof expected !== "object" ||
			actual === null || expected === null ||
			Object.getPrototypeOf(actual) !== Object.getPrototypeOf(expected)
		) {
			return false;
		}
		const keys = Object.keys(actual);
		return keys.length === Object.keys(expected).length && keys.every(key =>
			key in expected &&
			isDeepEqual((actual as Record<string, unknown>)[key], (expected as Record<string, unknown>)[key]));
	};
	type Expected = RegExp | Record<string, unknown> | (abstract new (...args: never[]) => unknown);
	const expectThrown = (error: unknown, expected?: Expected) => {
		if (expected instanceof RegExp) {
			if (!expected.test(String(error))) {
				fail(error, "to match", expected);
			}
		} else if (typeof expected === "function") {
			if (!(error instanceof expected)) {
				fail(error, "to be an instance of", expected.name);
			}
		} else if (expected !== undefined) {
			for (const [ key, value ] of Object.entries(expected)) {
				const actual = (error as Record<string, unknown>)[key];
				if (value instanceof RegExp ? !value.test(String(actual)) : !isDeepEqual(actual, value)) {
					fail(actual, `at "${key}" to equal`, value);
				}
			}
		}
	};
	return {
		ok(value: unknown): asserts value {
			if (!value) {
				fail(value, "to be", "truthy");
			}
		},
		equal<Type>(actual: unknown, expected: Type): asserts actual is Type {
			if (!Object.is(actual, expected)) {
				fail(actual, "to equal", expected);
			}
		},
		notEqual(actual: unknown, expected: unknown) {
			if (Object.is(actual, expected)) {
				fail(actual, "to not equal", expected);
			}
		},
		deepEqual<Type>(actual: unknown, expected: Type): asserts actual is Type {
			if (!isDeepEqual(actual, expected)) {
				fail(actual, "to deeply equal", expected);
			}
		},
		throws(fn: () => unknown, expected?: Expected): void {
			try {
				fn();
			} catch (error) {
				expectThrown(error, expected);
				return;
			}
			fail(fn, "to throw", typeof expected === "function" ? expected.name : expected);
		},
		async rejects(promise: Promise<unknown>, expected?: Expected): Promise<void> {
			try {
				await promise;
			} catch (error) {
				expectThrown(error, expected);
				return;
			}
			fail(promise, "to reject", typeof expected === "function" ? expected.name : expected);
		},
	};
}

/** @internal */
export function unsafeIIFEAsString(
	code: () => unknown,
) {
	return `(${String(code)})()`;
}

/** @internal */
export function clearUncaughtExceptionListeners(): Disposable {
	const listeners = process.rawListeners("uncaughtException") as NodeJS.UncaughtExceptionListener[];
	process.removeAllListeners("uncaughtException");
	return {
		[Symbol.dispose]() {
			process.removeAllListeners("uncaughtException");
			for (const listener of listeners) {
				process.on("uncaughtException", listener);
			}
		},
	};
}

// Run garbage collection after each test. This cleans up internal napi externals.
afterEach(() => {
	global.gc?.();
});
