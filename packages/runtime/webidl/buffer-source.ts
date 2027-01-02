// https://webidl.spec.whatwg.org/#BufferSource
import type { TypedArray } from "@isolated-vm/intrinsics/array-buffer";
import { ArrayBufferByteLength, ArrayBufferDetached, ArrayBufferIsView, DataViewBuffer, DataViewByteLength, DataViewByteOffset, TypedArrayBuffer, TypedArrayByteLength, TypedArrayByteOffset, TypedArrayToStringTag, Uint8Array } from "@isolated-vm/intrinsics";

const kEmptyBytes = new Uint8Array(0);

/** Whether `value` is an `ArrayBuffer`, as opposed to a `SharedArrayBuffer` or anything else. */
/** @internal */
export function isArrayBuffer(value: unknown): value is ArrayBuffer {
	try {
		ArrayBufferByteLength(value as ArrayBuffer);
		return true;
	} catch {
		return false;
	}
}

// https://webidl.spec.whatwg.org/#dfn-get-buffer-source-copy
/** A copy of the bytes which `source` holds right now, which is none when its buffer is detached. */
/** @internal */
export function copyBufferSource(source: ArrayBuffer | ArrayBufferView): Uint8Array {
	let buffer: ArrayBufferLike;
	let offset = 0;
	let length: number;
	if (!ArrayBufferIsView(source)) {
		buffer = source;
		length = ArrayBufferByteLength(source);
	} else if (TypedArrayToStringTag(source) === undefined) {
		const view = source as DataView;
		buffer = DataViewBuffer(view);
		// The other accessors of a `DataView` throw when its buffer is detached
		if (isArrayBuffer(buffer) && ArrayBufferDetached(buffer)) {
			return kEmptyBytes;
		}
		offset = DataViewByteOffset(view);
		length = DataViewByteLength(view);
	} else {
		const view = source as TypedArray;
		buffer = TypedArrayBuffer(view);
		offset = TypedArrayByteOffset(view);
		length = TypedArrayByteLength(view);
	}
	// A detached buffer, and a typed array over one, are zero long, and can't be viewed
	return length === 0 ? kEmptyBytes : new Uint8Array(new Uint8Array(buffer, offset, length));
}
