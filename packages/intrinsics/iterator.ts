import { AsyncGeneratorFunctionPrototype } from "./function.js";

export const AsyncIteratorPrototype: AsyncIterator<unknown> = Object.getPrototypeOf(AsyncGeneratorFunctionPrototype.prototype) as never;
