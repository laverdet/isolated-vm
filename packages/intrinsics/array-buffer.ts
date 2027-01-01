/* eslint-disable @typescript-eslint/unbound-method */
import type { GetterOf } from "./utility.js";
import { makeFreeFunction, makeFreeGetter } from "./utility.js";

export type TypedArray =
	Int8Array | Uint8Array | Uint8ClampedArray | Int16Array | Uint16Array | Int32Array | Uint32Array |
	Float16Array | Float32Array | Float64Array | BigInt64Array | BigUint64Array;

/** `%TypedArray%.prototype`, whose accessors throw for a receiver which isn't a typed array, except for the tag */
interface TypedArrayPrototype {
	readonly buffer: ArrayBufferLike;
	readonly byteLength: number;
	readonly byteOffset: number;
	readonly length: number;
	readonly [Symbol.toStringTag]: string | undefined;
	set: (this: TypedArray, source: ArrayLike<number>, offset?: number) => void;
}

export const Uint8Array: Uint8ArrayConstructor = globalThis.Uint8Array;
const ArrayBufferPrototype: ArrayBuffer = ArrayBuffer.prototype;
const DataViewPrototype: DataView = DataView.prototype;
const SharedArrayBufferPrototype: SharedArrayBuffer = SharedArrayBuffer.prototype;
const TypedArrayPrototype: TypedArrayPrototype = Object.getPrototypeOf(Uint8Array.prototype) as never;

export const ArrayBufferIsView: typeof ArrayBuffer.isView = ArrayBuffer.isView;

export const ArrayBufferByteLength: GetterOf<ArrayBuffer, "byteLength"> = makeFreeGetter(ArrayBufferPrototype, "byteLength");
export const ArrayBufferDetached: GetterOf<ArrayBuffer, "detached"> = makeFreeGetter(ArrayBufferPrototype, "detached");
export const SharedArrayBufferByteLength: GetterOf<SharedArrayBuffer, "byteLength"> = makeFreeGetter(SharedArrayBufferPrototype, "byteLength");
export const DataViewBuffer: GetterOf<DataView, "buffer"> = makeFreeGetter(DataViewPrototype, "buffer");
export const DataViewByteLength: GetterOf<DataView, "byteLength"> = makeFreeGetter(DataViewPrototype, "byteLength");
export const DataViewByteOffset: GetterOf<DataView, "byteOffset"> = makeFreeGetter(DataViewPrototype, "byteOffset");
export const TypedArrayBuffer: GetterOf<TypedArray, "buffer"> = makeFreeGetter(TypedArrayPrototype, "buffer");
export const TypedArrayByteLength: GetterOf<TypedArray, "byteLength"> = makeFreeGetter(TypedArrayPrototype, "byteLength");
export const TypedArrayByteOffset: GetterOf<TypedArray, "byteOffset"> = makeFreeGetter(TypedArrayPrototype, "byteOffset");
export const TypedArrayLength: GetterOf<TypedArray, "length"> = makeFreeGetter(TypedArrayPrototype, "length");
export const TypedArraySet: (subject: TypedArray, source: ArrayLike<number>, offset?: number) => void = makeFreeFunction(TypedArrayPrototype.set);
export const TypedArrayToStringTag: (subject: unknown) => string | undefined = makeFreeGetter(TypedArrayPrototype, Symbol.toStringTag);
