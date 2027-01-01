/* eslint-disable @typescript-eslint/unbound-method */
declare global {
	interface ErrorConstructor {
		/** V8 extension which assigns `stack` to any object, omitting frames at and above `constructor` */
		// eslint-disable-next-line @typescript-eslint/method-signature-style
		captureStackTrace(target: object, constructor?: (...args: never[]) => unknown): void;
	}
}

export const Error: ErrorConstructor = globalThis.Error;
export const ErrorPrototype: Error = Error.prototype;
export const ErrorCaptureStackTrace: typeof Error.captureStackTrace = Error.captureStackTrace;
export const ErrorIsError: typeof Error.isError = Error.isError;
export const RangeError: RangeErrorConstructor = globalThis.RangeError;
export const RangeErrorPrototype: RangeError = RangeError.prototype;
export const TypeError: TypeErrorConstructor = globalThis.TypeError;
