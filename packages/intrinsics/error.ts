/* eslint-disable @typescript-eslint/unbound-method */
export const ErrorIsError: typeof Error.isError = Error.isError;
export const RangeError: RangeErrorConstructor = globalThis.RangeError;
export const RangeErrorPrototype: RangeError = RangeError.prototype;
export const TypeError: TypeErrorConstructor = globalThis.TypeError;
