// TODO: These should be in a separate TypeScript project
declare const assert: typeof import("node:assert/strict");
declare const rt: typeof import("isolated-vm:runtime");

/** The promise which the host settles through `withResolvers(name)` */
declare function promiseFor<Type = unknown>(name: string): Promise<Type>;

/** Settles the promise which the host awaits through `withPromise(name)` */
declare function resolversFor(name: string): { resolve: (value?: unknown) => void; reject: (reason?: unknown) => void };
