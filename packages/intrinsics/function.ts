/* eslint-disable @typescript-eslint/unbound-method */
import type { UnboundOf } from "./utility.js";
import { makeFreeFunction } from "./utility.js";

export const Function: FunctionConstructor = globalThis.Function;
const FunctionPrototype = Function.prototype;

export const FunctionCall:
	<This, Result, Args extends unknown[]>(fn: (this: This, ...args: Args) => Result, thisArg: This, ...args: Args) => Result =
	FunctionPrototype.call.bind(FunctionPrototype.call);
export const FunctionToString: UnboundOf<Function, "toString"> = makeFreeFunction(FunctionPrototype.toString);

export const AsyncFunctionPrototype: object = Object.getPrototypeOf(async () => {}) as never;
export const AsyncGeneratorFunctionPrototype: AsyncGeneratorFunction = Object.getPrototypeOf(async function*() {}) as never;
export const GeneratorFunctionPrototype: GeneratorFunction = Object.getPrototypeOf(function*() {}) as never;
