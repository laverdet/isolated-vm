// https://webidl.spec.whatwg.org/#js-type-mapping
import { FunctionCall, MathTrunc, NumberIsFinite, Number_MAX_SAFE_INTEGER, RegExpExec, SymbolIterator, TypeError } from "@isolated-vm/intrinsics";

const kNotByteString = /[^\x00-\xff]/;

/** @internal */
export type Dictionary = Record<string, unknown>;

/** @internal */
export type CallbackFunction = (...args: never[]) => unknown;

// https://webidl.spec.whatwg.org/#dfn-overload-resolution-algorithm (step 4)
/** @internal */
export function requireArguments(count: number, required: number): void {
	if (count < required) {
		throw new TypeError(`${required} argument(s) required, but only ${count} present`);
	}
}

// https://webidl.spec.whatwg.org/#es-dictionary
/** @internal */
export function assertDictionary(value: unknown): asserts value is Dictionary | null | undefined {
	if (value != null && typeof value !== "object" && typeof value !== "function") {
		throw new TypeError("Provided value is not of type 'dictionary'");
	}
}

// https://webidl.spec.whatwg.org/#es-object
/** @internal */
export function assertObject(value: unknown): asserts value is object {
	if (value == null || (typeof value !== "object" && typeof value !== "function")) {
		throw new TypeError("Provided value is not of type 'object'");
	}
}

// https://webidl.spec.whatwg.org/#es-callback-function
/** An optional dictionary member, so `undefined` passes. */
/** @internal */
export function assertCallbackFunction(value: unknown): asserts value is CallbackFunction | undefined {
	if (value !== undefined && typeof value !== "function") {
		throw new TypeError("Provided value is not a function");
	}
}

// https://webidl.spec.whatwg.org/#es-ByteString
/** `ByteString`: a string of code units which are all at most 0xff, or a TypeError. */
/** @internal */
export function coerceByteString(value: unknown): string {
	// eslint-disable-next-line @typescript-eslint/restrict-template-expressions
	const string = `${value}`;
	// v8 answers this without a scan for a string which is one-byte internally
	if (RegExpExec(kNotByteString, string) !== null) {
		throw new TypeError("Provided value is not a valid 'ByteString'");
	}
	return string;
}

// https://webidl.spec.whatwg.org/#create-sequence-from-iterable
/**
 * `sequence<T>`: iterates `value` through `method`, which the caller already read from it to pick
 * this member of a union. `Symbol.iterator` must not be read a second time.
 */
/** @internal */
export function iterableFromMethod(value: object, method: unknown): Iterable<unknown> {
	return { [SymbolIterator]: () => FunctionCall(method as (this: object) => Iterator<unknown>, value) };
}

// https://webidl.spec.whatwg.org/#abstract-opdef-converttoint
/** `long`: `NaN` and infinities are 0, and everything else wraps into `[-2^31, 2^31 - 1]`. */
/** @internal */
export function coerceLong(value: unknown): number {
	// `ToInt32`, after a `ToNumber` which rejects BigInt and Symbol where `Number()` would not
	return (value as number) | 0;
}

// https://webidl.spec.whatwg.org/#abstract-opdef-converttoint
/** `[EnforceRange] unsigned long long`: a finite integer in `[0, 2^53 - 1]`, or a TypeError. */
/** @internal */
export function coerceEnforceRangeUnsignedLongLong(value: unknown): number {
	// `Math.trunc` applies `ToNumber`, which rejects BigInt and Symbol where `Number()` would not
	const number = MathTrunc(value as number);
	if (!NumberIsFinite(number) || number < 0 || number > Number_MAX_SAFE_INTEGER) {
		throw new TypeError("Provided value is outside the range of 'unsigned long long'");
	}
	return number || 0;
}
