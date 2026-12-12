/* eslint-disable @typescript-eslint/unbound-method */
import type { GetterOf } from "./utility.js";
import { makeFreeGetter } from "./utility.js";

export type TypedArray =
	Int8Array | Uint8Array | Uint8ClampedArray | Int16Array | Uint16Array | Int32Array | Uint32Array |
	Float16Array | Float32Array | Float64Array | BigInt64Array | BigUint64Array;

/** `%TypedArray%.prototype`, whose accessors throw for a receiver which isn't a typed array, except for the tag */
interface TypedArrayPrototype {
	readonly length: number;
	readonly [Symbol.toStringTag]: string | undefined;
}

export const Uint8Array: Uint8ArrayConstructor = globalThis.Uint8Array;
const ArrayBufferPrototype: ArrayBuffer = ArrayBuffer.prototype;
const SharedArrayBufferPrototype: SharedArrayBuffer = SharedArrayBuffer.prototype;
const TypedArrayPrototype: TypedArrayPrototype = Object.getPrototypeOf(Uint8Array.prototype) as never;

export const ArrayBufferIsView: typeof ArrayBuffer.isView = ArrayBuffer.isView;

export const ArrayBufferByteLength: GetterOf<ArrayBuffer, "byteLength"> = makeFreeGetter(ArrayBufferPrototype, "byteLength");
export const SharedArrayBufferByteLength: GetterOf<SharedArrayBuffer, "byteLength"> = makeFreeGetter(SharedArrayBufferPrototype, "byteLength");
export const TypedArrayLength: GetterOf<TypedArray, "length"> = makeFreeGetter(TypedArrayPrototype, "length");
export const TypedArrayToStringTag: (subject: unknown) => string | undefined = makeFreeGetter(TypedArrayPrototype, Symbol.toStringTag);
