/* eslint-disable @typescript-eslint/unbound-method */
export const Function: FunctionConstructor = globalThis.Function;
const FunctionPrototype = Function.prototype;

export const FunctionCall:
	<This, Result, Args extends unknown[]>(fn: (this: This, ...args: Args) => Result, thisArg: This, ...args: Args) => Result =
	FunctionPrototype.call.bind(FunctionPrototype.call);

/** @internal */
export const AsyncGeneratorFunctionPrototype: AsyncGeneratorFunction = Object.getPrototypeOf(async function*() {}) as never;
