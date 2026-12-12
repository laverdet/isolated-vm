/* eslint-disable @typescript-eslint/unbound-method */
import { ObjectGetOwnPropertyDescriptor } from "./object.js";

/** @internal */
export interface Constructor<Type = object> {
	readonly name: string;
	readonly prototype: Type;
}

/** @internal */
export type GetterOf<This, Key extends keyof This> = (subject: This) => This[Key];

/** @internal */
export type UnboundOf<This, Key extends keyof This> =
	This[Key] extends (...args: infer Args) => infer Result
		? (subject: This, ...args: Args) => Result
		: never;

/**
 * Converts a method into a function which takes its receiver as the first argument.
 * @internal
 */
export const makeFreeFunction:
	<This, Result, Args extends unknown[]>(fn: (this: This, ...args: Args) => Result) => (subject: This, ...args: Args) => Result =
	Function.prototype.bind.bind(Function.prototype.call) as never;

/**
 * Converts an accessor on `prototype` into a function which takes its receiver as the first
 * argument.
 * @internal
 */
export const makeFreeGetter:
	<This, Key extends keyof This, Subject = This>(prototype: This, key: Key) => (subject: Subject) => This[Key] =
	(prototype, key) => makeFreeFunction(ObjectGetOwnPropertyDescriptor(prototype, key)!.get!) as never;
