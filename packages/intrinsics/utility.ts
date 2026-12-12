/* eslint-disable @typescript-eslint/unbound-method */
/** @internal */
export interface Constructor<Type = object> {
	readonly name: string;
	readonly prototype: Type;
}

/** @internal */
export type UnboundOf<Fn extends (...args: never[]) => unknown, This = void> =
	Fn extends (this: infer ThisArg, ...args: infer Args) => infer Result
		// eslint-disable-next-line @typescript-eslint/no-invalid-void-type
		? (subject: This extends void ? ThisArg : This, ...args: Args) => Result
		: never;

/**
 * Converts a method into a function which takes its receiver as the first argument.
 * @internal
 */
export const makeFreeFunction:
	<This, Result, Args extends unknown[]>(fn: (this: This, ...args: Args) => Result) => (subject: This, ...args: Args) => Result =
	Function.prototype.bind.bind(Function.prototype.call) as never;
