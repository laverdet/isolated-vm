/* eslint-disable @typescript-eslint/unbound-method */
import { ArrayMap } from "./array.js";
import { makeFreeFunction } from "./utility.js";

export const Promise: PromiseConstructor = globalThis.Promise;
const PromisePrototype: Promise<any> = Promise.prototype;

export const PromiseReject: typeof Promise.reject = Promise.reject.bind(Promise);
export const PromiseResolve: typeof Promise.resolve = Promise.resolve.bind(Promise);
export const PromiseWithResolvers: typeof Promise.withResolvers = Promise.withResolvers.bind(Promise);
export const PromiseThen: <Type, Then1 = Type, Then2 = never>(
	subject: Promise<Type>,
	onFulfilled?: (value: Type) => Then1 | PromiseLike<Then1>,
	onRejected?: (reason: unknown) => Then2 | PromiseLike<Then2>,
) => Promise<Then1 | Then2> = makeFreeFunction(PromisePrototype.then);

/** `Promise.all` looks up `Promise.resolve`, the array iterator, and `then`, so it is hand-rolled. */
export function PromiseAll<Type>(promises: readonly Promise<Type>[]): Promise<Type[]> {
	return new Promise<Type[]>((resolve, reject) => {
		// Dense from the start, so each result lands on an existing index
		const results = ArrayMap(promises, (): Type | undefined => undefined);
		let remaining = promises.length;
		if (remaining === 0) {
			resolve(results as Type[]);
		}
		for (let ii = 0; ii < promises.length; ++ii) {
			void PromiseThen(promises[ii]!, result => {
				results[ii] = result;
				if (--remaining === 0) {
					resolve(results as Type[]);
				}
			}, reject);
		}
	});
}
